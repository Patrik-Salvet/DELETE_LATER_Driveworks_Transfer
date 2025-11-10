#include <dw/core/context/Context.h>
#include <dw/core/base/Version.h>
#include <dw/sal/SAL.h>
#include <dw/rig/Rig.h>
#include <dw/sensors/sensormanager/SensorManager.h>
#include <dw/control/vehicleio/VehicleIO.h>
#include <dw/egomotion/Egomotion.h>
#include <dwvisualization/core/Visualization.h>
#include <dwvisualization/core/RenderEngine.h>
#include <framework/ProgramArguments.hpp>
#include <framework/SamplesDataPath.hpp>
#include <framework/WindowGLFW.hpp>
#include <framework/MathUtils.hpp>
#include <vector>

// Global handles for DriveWorks components (these store references to SDK objects)
dwContextHandle_t g_context = DW_NULL_HANDLE;          // Main SDK context
dwSALHandle_t g_sal = DW_NULL_HANDLE;                  // Sensor Abstraction Layer handle
dwRigHandle_t g_rig = DW_NULL_HANDLE;                  // Rig configuration handle
dwSensorManagerHandle_t g_sensorManager = DW_NULL_HANDLE; // Manages sensor data
dwVehicleIOHandle_t g_vehicleIO = DW_NULL_HANDLE;      // Handles vehicle data (e.g., speed, steering)
dwEgomotionHandle_t g_egomotion = DW_NULL_HANDLE;      // Egomotion module for motion estimation
dwVisualizationContextHandle_t g_viz = DW_NULL_HANDLE; // Visualization context for rendering
dwRenderEngineHandle_t g_renderEngine = DW_NULL_HANDLE; // Rendering engine for 3D graphics
const uint32_t WINDOW_WIDTH = 1280;                    // Window width in pixels
const uint32_t WINDOW_HEIGHT = 800;                    // Window height in pixels

// Structure to store vehicle pose (position and orientation)
struct Pose {
    dwTime_t timestamp = 0;                            // Timestamp of the pose in microseconds
    dwTransformation3f rig2world = {};                 // 4x4 matrix representing vehicle pose in world coordinates
};

// Global variables for tracking poses and timing
std::vector<Pose> g_poseHistory;                       // Stores history of vehicle poses
dwTime_t g_lastSampleTimestamp = 0;                    // Timestamp of the last sampled pose
dwTime_t g_firstTimestamp = 0;                         // Timestamp of the first sensor event
const dwTime_t POSE_SAMPLE_PERIOD = 100000;            // Sample poses every 100ms (100,000 microseconds)
const size_t MAX_BUFFER_POINTS = 10000;                // Maximum number of poses to store in history

// Initializes DriveWorks SDK, SAL, visualization, and rig configuration
void initDriveWorks(const char* rigFile)
{
    // Set up context parameters (configures SDK settings like GPU usage)
    dwContextParameters params = {};
    // Initialize DriveWorks SDK context (creates the core environment for all SDK operations)
    dwInitialize(&g_context, DW_VERSION, &params); // DW_VERSION ensures compatibility; params set SDK options
    // Initialize Sensor Abstraction Layer (SAL) to manage sensor communication
    dwSAL_initialize(&g_sal, g_context);          // Links SAL to the SDK context for sensor access
    // Initialize visualization context (sets up OpenGL for rendering graphics)
    dwVisualizationInitialize(&g_viz, g_context); // Prepares the visualization system linked to the SDK context
    // Load rig file (contains sensor configurations like IMU and vehicle sensor details)
    dwRig_initializeFromFile(&g_rig, g_context, rigFile); // Loads sensor layout and calibration from file
}

// Initializes sensors and VehicleIO for data acquisition
void initSensors(const char* vehicleSensorName, const char* imuSensorName)
{
    // Initialize sensor manager parameters (specifies which sensors to enable)
    dwSensorManagerParams smParams = {};
    uint32_t vehicleSensorIdx, imuSensorIdx;
    // Find vehicle sensor index in rig file (matches sensor name to its ID in the rig)
    dwRig_findSensorByName(&vehicleSensorIdx, vehicleSensorName, g_rig); // Locates vehicle sensor (e.g., CAN bus) by name
    // Find IMU sensor index in rig file (matches IMU sensor name to its ID)
    dwRig_findSensorByName(&imuSensorIdx, imuSensorName, g_rig);         // Locates IMU sensor by name
    // Enable vehicle and IMU sensors in sensor manager
    smParams.enableSensors[smParams.numEnableSensors++] = vehicleSensorIdx; // Adds vehicle sensor to active list
    smParams.enableSensors[smParams.numEnableSensors++] = imuSensorIdx;     // Adds IMU sensor to active list
    // Initialize sensor manager from rig with parameters (sets up sensor data collection)
    dwSensorManager_initializeFromRigWithParams(&g_sensorManager, g_rig, &smParams, 16, g_sal); // 16 is max sensors; links to SAL
    // Initialize VehicleIO from rig (sets up vehicle data like speed, steering)
    dwVehicleIO_initializeFromRig(&g_vehicleIO, g_rig, g_context); // Configures vehicle data processing from rig
    // Start sensor manager (begins collecting data from enabled sensors)
    dwSensorManager_start(g_sensorManager);                       // Activates sensor data streaming
}

// Initializes egomotion module for vehicle motion estimation
void initEgomotion(const char* vehicleSensorName, const char* imuSensorName)
{
    // Set up egomotion parameters (configures how motion is estimated)
    dwEgomotionParameters params = {};
    // Load egomotion parameters from rig file (sets vehicle and IMU properties like latency, calibration)
    dwEgomotion_initParamsFromRig(&params, g_rig, imuSensorName, vehicleSensorName); // Extracts settings for IMU and vehicle
    params.motionModel = DW_EGOMOTION_IMU_ODOMETRY; // Use IMU+odometry mode (combines IMU and vehicle speed data)
    params.automaticUpdate = true;                  // Automatically update motion estimates when new data arrives
    params.speedMeasurementType = DW_EGOMOTION_REAR_SPEED; // Use rear wheel speed for odometry
    // Initialize egomotion module (prepares motion estimation with specified parameters)
    dwEgomotion_initialize(&g_egomotion, &params, g_context); // Links egomotion to SDK context
}

// Initializes rendering engine for 3D trajectory visualization
void initRendering()
{
    // Set up render engine parameters (configures rendering window and buffer)
    dwRenderEngineParams params = {};
    // Initialize default parameters for render engine (sets default viewport size)
    dwRenderEngine_initDefaultParams(&params, WINDOW_WIDTH, WINDOW_HEIGHT); // Configures for 1280x800 window
    params.bufferSize = sizeof(Pose) * MAX_BUFFER_POINTS; // Allocate buffer for pose history (for trajectory rendering)
    params.bounds = {0, 0, static_cast<float32_t>(WINDOW_WIDTH), static_cast<float32_t>(WINDOW_HEIGHT)}; // Set rendering area
    // Initialize render engine (sets up OpenGL rendering system)
    dwRenderEngine_initialize(&g_renderEngine, &params, g_viz); // Links to visualization context
}

// Processes sensor data and updates vehicle pose
bool processSensors()
{
    // Acquire next sensor event (gets the next available sensor data packet)
    const dwSensorEvent* event = nullptr;
    if (dwSensorManager_acquireNextEvent(&event, 0, g_sensorManager) != DW_SUCCESS) // 0 timeout means non-blocking
        return false; // No new data available, return false to skip rendering

    // Store timestamp of the event (time when sensor data was captured)
    dwTime_t timestamp = event->timestamp_us;
    if (g_firstTimestamp == 0)
    {
        g_firstTimestamp = timestamp;      // Set first timestamp for elapsed time tracking
        g_lastSampleTimestamp = timestamp; // Initialize last sampled timestamp
    }

    // Process sensor data based on type
    switch (event->type)
    {
    case DW_SENSOR_CAN:
    case DW_SENSOR_DATA:
        if (event->sensorIndex == 0) // Assuming vehicle sensor is at index 0 (from rig)
        {
            // Consume CAN frame (processes vehicle data like speed, steering from CAN bus)
            if (event->type == DW_SENSOR_CAN)
                dwVehicleIO_consumeCANFrame(&event->canFrame, 0, g_vehicleIO); // Feeds CAN data to VehicleIO
            // Consume data packet (processes non-CAN vehicle data, if applicable)
            else
                dwVehicleIO_consumeDataPacket(event->dataFrame, event->sensorIndex, g_vehicleIO); // Feeds data to VehicleIO
            // Get vehicle safety state (e.g., brake status, emergency state)
            dwVehicleIOSafetyState safetyState = {};
            dwVehicleIO_getVehicleSafetyState(&safetyState, g_vehicleIO); // Retrieves safety-related vehicle data
            // Get vehicle non-safety state (e.g., speed, steering angle)
            dwVehicleIONonSafetyState nonSafetyState = {};
            dwVehicleIO_getVehicleNonSafetyState(&nonSafetyState, g_vehicleIO); // Retrieves general vehicle data
            // Get vehicle actuation feedback (e.g., actual steering angle applied)
            dwVehicleIOActuationFeedback feedback = {};
            dwVehicleIO_getVehicleActuationFeedback(&feedback, g_vehicleIO); // Retrieves feedback on vehicle controls
            // Add vehicle state to egomotion (feeds vehicle data to motion estimation)
            dwEgomotion_addVehicleIOState(&safetyState, &nonSafetyState, &feedback, g_egomotion); // Updates egomotion with vehicle data
        }
        break;
    case DW_SENSOR_IMU:
        if (event->sensorIndex == 1) // Assuming IMU sensor is at index 1 (from rig)
        {
            // Add IMU measurement to egomotion (feeds acceleration and rotation data for motion estimation)
            dwEgomotion_addIMUMeasurement(&event->imuFrame, g_egomotion); // Updates egomotion with IMU data
        }
        break;
    default:
        break; // Ignore other sensor types (e.g., GPS, camera)
    }

    // Release the sensor event (frees the event data after processing)
    dwSensorManager_releaseAcquiredEvent(event, g_sensorManager); // Returns event to sensor manager

    // Sample vehicle pose at regular intervals (every 100ms)
    dwEgomotionResult estimate;
    // Get current egomotion estimate (retrieves latest motion data like position, velocity)
    if (dwEgomotion_getEstimation(&estimate, g_egomotion) == DW_SUCCESS &&
        estimate.timestamp >= g_lastSampleTimestamp + POSE_SAMPLE_PERIOD)
    {
        // Compute relative transformation (motion from last pose to current pose)
        dwTransformation3f rigLast2rigNow;
        if (dwEgomotion_computeRelativeTransformation(&rigLast2rigNow, nullptr, g_lastSampleTimestamp, estimate.timestamp, g_egomotion) == DW_SUCCESS)
        {
            Pose pose;
            pose.timestamp = estimate.timestamp; // Store current timestamp
            // Get previous pose (or identity if none exists)
            dwTransformation3f rigLast2world = g_poseHistory.empty() ? DW_IDENTITY_TRANSFORMATION3F : g_poseHistory.back().rig2world;
            // Compute absolute pose (combines relative motion with previous pose)
            dwEgomotion_applyRelativeTransformation(&pose.rig2world, &rigLast2rigNow, &rigLast2world); // Calculates current pose in world coordinates
            // Manage pose history size (remove oldest if exceeding limit)
            if (g_poseHistory.size() > MAX_BUFFER_POINTS)
                g_poseHistory.erase(g_poseHistory.begin()); // Removes first pose to keep history under limit
            // Store new pose
            g_poseHistory.push_back(pose); // Adds current pose to history
            g_lastSampleTimestamp = estimate.timestamp; // Update last sampled timestamp
            return true; // New pose ready, trigger rendering
        }
    }
    return false; // No new pose, skip rendering
}

// Renders the 3D vehicle trajectory
void render()
{
    if (g_poseHistory.empty())
        return; // No poses to render, exit

    // Clear the screen (resets OpenGL color and depth buffers for new frame)
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // Set default tile (selects the main rendering area, index 0)
    dwRenderEngine_setTile(0, g_renderEngine); // Activates the default rendering tile
    // Set background color to black (sets the clear color for the rendering area)
    dwRenderEngine_setBackgroundColor({0.0f, 0.0f, 0.0f, 1.0f}, g_renderEngine); // Black background with full opacity
    // Set view to follow the vehicle (simple view centered at latest pose)
    const Pose& currentPose = g_poseHistory.back();
    float32_t center[3] = {currentPose.rig2world.array[0 + 3 * 4], currentPose.rig2world.array[1 + 3 * 4], currentPose.rig2world.array[2 + 3 * 4]};
    dwMatrix4f modelView = DW_IDENTITY_MATRIX4F; // Basic identity matrix (no rotation, simple view)
    // Set model-view matrix (defines camera position and orientation)
    dwRenderEngine_setModelView(&modelView, g_renderEngine); // Applies the view transformation
    // Set projection matrix (defines how 3D is projected to 2D, using identity for simplicity)
    dwRenderEngine_setProjection(&DW_IDENTITY_MATRIX4F, g_renderEngine); // Uses default projection
    // Render trajectory as a green line strip (connects pose positions)
    dwRenderEngine_setColor({0.0f, 1.0f, 0.0f, 1.0f}, g_renderEngine); // Sets color to green with full opacity
    dwRenderEngine_setLineWidth(2.0f, g_renderEngine); // Sets line thickness to 2 pixels
    dwRenderEngine_render(DW_RENDER_ENGINE_PRIMITIVE_TYPE_LINESTRIP_3D, // Renders a 3D line strip
                          g_poseHistory.data(),                       // Data array of poses
                          sizeof(Pose),                               // Size of each pose struct
                          offsetof(Pose, rig2world) + 3 * 4 * sizeof(float32_t), // Offset to position (last column of 4x4 matrix)
                          g_poseHistory.size(),                       // Number of points to render
                          g_renderEngine);                            // Render engine handle
    // Render a simple grid (100m x 100m with 10m squares) for reference
    dwRenderEngine_setColor({1.0f, 1.0f, 1.0f, 0.3f}, g_renderEngine); // Sets grid color to white with 30% opacity
    dwRenderEngine_setLineWidth(0.5f, g_renderEngine); // Sets grid line thickness to 0.5 pixels
    dwRenderEngine_renderPlanarGrid3D({0, 0, 100.0f, 100.0f}, // Grid centered at origin, 100m x 100m
                                      10.0f, 10.0f,          // 10m x 10m grid squares
                                      &DW_IDENTITY_MATRIX4F, // No transformation, grid in world coordinates
                                      g_renderEngine);       // Render engine handle
}

// Releases all DriveWorks resources
void release()
{
    // Release VehicleIO (frees vehicle data processing resources)
    if (g_vehicleIO)
        dwVehicleIO_release(g_vehicleIO); // Cleans up VehicleIO handle
    // Stop and release sensor manager (stops sensor data and frees resources)
    if (g_sensorManager)
    {
        dwSensorManager_stop(g_sensorManager); // Stops sensor data streaming
        dwSensorManager_release(g_sensorManager); // Frees sensor manager resources
    }
    // Release egomotion module (frees motion estimation resources)
    if (g_egomotion)
        dwEgomotion_release(g_egomotion); // Cleans up egomotion handle
    // Release rig configuration (frees sensor configuration data)
    if (g_rig)
        dwRig_release(g_rig); // Frees rig handle
    // Release render engine (frees rendering resources)
    if (g_renderEngine)
        dwRenderEngine_release(g_renderEngine); // Cleans up render engine
    // Release visualization context (frees OpenGL resources)
    if (g_viz)
        dwVisualizationRelease(g_viz); // Frees visualization context
    // Release SAL (frees sensor abstraction layer resources)
    if (g_sal)
        dwSAL_release(g_sal); // Frees SAL handle
    // Release SDK context (frees core SDK resources)
    if (g_context)
        dwRelease(g_context); // Frees SDK context
}

int main(int argc, const char* argv[])
{
    // Parse command-line arguments (handles rig file and sensor names)
    ProgramArguments args({
        ProgramArguments::Option_t("rig", (dw_samples::SamplesDataPath::get() + "/samples/recordings/cloverleaf/rig-nominal-intrinsics.json").c_str(), "Rig file path"),
        ProgramArguments::Option_t("vehicle-sensor-name", "", "Vehicle sensor name"),
        ProgramArguments::Option_t("imu-sensor-name", "", "IMU sensor name")
    });
    if (!args.parse(argc, argv))
        return -1; // Exit if argument parsing fails

    // Initialize DriveWorks and components
    initDriveWorks(args.get("rig").c_str()); // Set up SDK and load rig file
    initSensors(args.get("vehicle-sensor-name").c_str(), args.get("imu-sensor-name").c_str()); // Set up sensors
    initEgomotion(args.get("vehicle-sensor-name").c_str(), args.get("imu-sensor-name").c_str()); // Set up egomotion
    initRendering(); // Set up rendering

    // Create and run GLFW window (displays the trajectory)
    WindowGLFW window("Egomotion Sample", WINDOW_WIDTH, WINDOW_HEIGHT, false);
    while (!window.shouldClose())
    {
        // Process sensor data and update pose
        if (processSensors())
        {
            // Render trajectory
            render();
            window.swapBuffers(); // Update the window with the rendered frame
        }
        WindowGLFW::pollEvents(); // Handle window events (e.g., close button)
    }

    // Clean up resources
    release();
    return 0;
}
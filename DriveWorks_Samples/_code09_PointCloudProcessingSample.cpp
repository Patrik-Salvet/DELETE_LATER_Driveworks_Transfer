#include <dw/core/context/Context.h>
#include <dw/core/base/Version.h>
#include <dw/rig/Rig.h>
#include <dw/sensors/sensormanager/SensorManager.h>
#include <dw/sal/SAL.h>
#include <dw/pointcloudprocessing/pointcloud/PointCloud.h>
#include <dw/pointcloudprocessing/accumulator/PointCloudAccumulator.h>
#include <dw/pointcloudprocessing/stitcher/PointCloudStitcher.h>
#include <dw/pointcloudprocessing/rangeimagecreator/PointCloudRangeImageCreator.h>
#include <dwvisualization/core/RenderEngine.h>
#include <dwvisualization/core/VisualizationContext.h>
#include <dwvisualization/image/ImageStreamerGL.h>
#include <framework/ProgramArguments.hpp>
#include <framework/SamplesDataPath.hpp>
#include <framework/WindowGLFW.hpp>
#include <iostream>

// Global handles for DriveWorks components
dwContextHandle_t g_context = DW_NULL_HANDLE;
dwSALHandle_t g_sal = DW_NULL_HANDLE;
dwVisualizationContextHandle_t g_viz = DW_NULL_HANDLE;
dwRenderEngineHandle_t g_renderEngine = DW_NULL_HANDLE;
dwRigHandle_t g_rig = DW_NULL_HANDLE;
dwSensorManagerHandle_t g_sensorManager = DW_NULL_HANDLE;
dwPointCloudAccumulatorHandle_t g_accumulator = DW_NULL_HANDLE;
dwPointCloudStitcherHandle_t g_stitcher = DW_NULL_HANDLE;
dwPointCloudRangeImageCreatorHandle_t g_rangeImageCreator = DW_NULL_HANDLE;
dwImageStreamerHandle_t g_image2GL = DW_NULL_HANDLE;
dwImageHandle_t g_imageHandleRGBA = DW_NULL_HANDLE;
dwPointCloud g_accumulatedPoints = {};
dwPointCloud g_stitchedPoints = {};
dwImageHandle_t g_stitchedDepthImage = {};
uint32_t g_lidarCount = 0;
cudaStream_t g_stream = cudaStreamDefault;

// Initializes DriveWorks SDK, SAL, and visualization context
void initDriveWorks(const char* rigFile)
{
    // Set up context parameters
    dwContextParameters params = {};
    // Initialize DriveWorks SDK context
    dwInitialize(&g_context, DW_VERSION, &params);
    // Initialize Sensor Abstraction Layer (SAL)
    dwSAL_initialize(&g_sal, g_context);
    // Initialize visualization context for rendering
    dwVisualizationInitialize(&g_viz, g_context);
    // Create CUDA stream for GPU operations
    cudaStreamCreate(&g_stream);
    // Load rig file for sensor configuration
    dwRig_initializeFromFile(&g_rig, g_context, rigFile);
}

// Initializes the LIDAR sensor and sensor manager
void initSensors()
{
    // Initialize sensor manager from rig configuration
    dwSensorManager_initializeFromRig(&g_sensorManager, g_rig, DW_SENSORMANGER_MAX_NUM_SENSORS, g_sal);
    // Get number of LIDAR sensors
    dwSensorManager_getNumSensors(&g_lidarCount, DW_SENSOR_LIDAR, g_sensorManager);
    // Start sensor manager to begin data acquisition
    dwSensorManager_start(g_sensorManager);
}

// Initializes point cloud buffers for accumulation and stitching
void initBuffers(dwLidarProperties& lidarProps)
{
    // Set up accumulated point cloud buffer (CUDA memory for GPU processing)
    g_accumulatedPoints.capacity = lidarProps.pointsPerSpin;
    g_accumulatedPoints.type = DW_MEMORY_TYPE_CUDA;
    g_accumulatedPoints.format = DW_POINTCLOUD_FORMAT_XYZI;
    dwPointCloud_createBuffer(&g_accumulatedPoints);

    // Set up stitched point cloud buffer (CUDA memory)
    g_stitchedPoints.capacity = lidarProps.pointsPerSpin;
    g_stitchedPoints.type = DW_MEMORY_TYPE_CUDA;
    g_stitchedPoints.format = DW_POINTCLOUD_FORMAT_XYZI;
    dwPointCloud_createBuffer(&g_stitchedPoints);
}

// Initializes point cloud accumulator for a single LIDAR
void initAccumulation(dwLidarProperties& lidarProps)
{
    // Set up accumulator parameters
    dwPointCloudAccumulatorParams params = {};
    dwPointCloudAccumulator_getDefaultParams(&params);
    params.organized = false; // Unorganized point cloud
    params.memoryType = DW_MEMORY_TYPE_CUDA; // Use GPU memory
    // Get sensor-to-rig transformation from rig file
    dwRig_getSensorToRigTransformation(&params.sensorTransformation, 0, g_rig);
    // Initialize accumulator for LIDAR data
    dwPointCloudAccumulator_initialize(&g_accumulator, &params, &lidarProps, g_context);
    // Bind output buffer to accumulator
    dwPointCloudAccumulator_bindOutput(&g_accumulatedPoints, g_accumulator);
    // Set CUDA stream for GPU processing
    dwPointCloudAccumulator_setCUDAStream(g_stream, g_accumulator);
}

// Initializes point cloud stitcher
void initStitching()
{
    // Initialize stitcher for combining point clouds
    dwPointCloudStitcher_initialize(&g_stitcher, g_context);
    // Get sensor-to-rig transformation for LIDAR
    dwTransformation3f sensorToRig = {};
    dwRig_getSensorToRigTransformation(&sensorToRig, 0, g_rig);
    // Bind input point cloud and transformation
    dwPointCloudStitcher_bindInput(DW_BIND_SLOT_1, &g_accumulatedPoints, &sensorToRig, g_stitcher);
    // Bind output buffer for stitched points
    dwPointCloudStitcher_bindOutput(&g_stitchedPoints, g_stitcher);
    // Set CUDA stream for GPU processing
    dwPointCloudStitcher_setCUDAStream(g_stream, g_stitcher);
}

// Initializes range image creator for visualizing stitched points
void initRangeImages()
{
    // Set up range image parameters
    dwPointCloudRangeImageCreatorParams params = {};
    dwPCRangeImageCreator_getDefaultParams(&params);
    params.memoryType = DW_MEMORY_TYPE_CUDA;
    params.maxInputPoints = g_stitchedPoints.capacity;
    params.height = 96; // Fixed height for range image
    params.width = g_stitchedPoints.capacity / 96; // Width based on point count
    // Initialize range image creator
    dwPCRangeImageCreator_initialize(&g_rangeImageCreator, &params, g_context);
    // Bind input stitched point cloud
    dwPCRangeImageCreator_bindInput(&g_stitchedPoints, g_rangeImageCreator);
    // Create depth image for output
    dwImageProperties props = {};
    dwPCRangeImageCreator_getImageProperties(&props, g_rangeImageCreator);
    dwImage_create(&g_stitchedDepthImage, props, g_context);
    // Bind output depth image
    dwPCRangeImageCreator_bindOutput(g_stitchedDepthImage, g_rangeImageCreator);
    // Set CUDA stream
    dwPCRangeImageCreator_setCUDAStream(g_stream, g_rangeImageCreator);
    // Create RGBA image for rendering
    props.format = DW_IMAGE_FORMAT_RGBA_UINT8;
    props.type = DW_IMAGE_TYPE_CPU;
    dwImage_create(&g_imageHandleRGBA, props, g_context);
    // Initialize GL streamer for rendering
    dwImageStreamerGL_initialize(&g_image2GL, &props, DW_IMAGE_GL, g_context);
}

// Initializes rendering engine for displaying point clouds and range image
void initRendering()
{
    // Set up render engine parameters
    dwRenderEngineParams params = {};
    dwRenderEngine_initDefaultParams(&params, 1280, 800);
    // Initialize render engine
    dwRenderEngine_initialize(&g_renderEngine, &params, g_viz);
    // Add a tile for rendering the range image
    dwRenderEngineTileState tileParam = params.defaultTile;
    tileParam.layout.sizeLayout = DW_RENDER_ENGINE_TILE_LAYOUT_TYPE_RELATIVE;
    tileParam.layout.positionLayout = DW_RENDER_ENGINE_TILE_LAYOUT_TYPE_RELATIVE;
    tileParam.layout.viewport = {0.f, 0.f, 1.f, 1.f}; // Full window
    uint32_t tileId;
    dwRenderEngine_addTile(&tileId, &tileParam, g_renderEngine);
}

// Processes one LIDAR spin to accumulate and stitch points
bool getSpin()
{
    // Acquire next sensor event
    const dwSensorEvent* event = nullptr;
    if (dwSensorManager_acquireNextEvent(&event, 0, g_sensorManager) != DW_SUCCESS)
        return false;

    // Process LIDAR data if available
    if (event->type == DW_SENSOR_LIDAR)
    {
        // Add LIDAR packet to accumulator
        dwPointCloudAccumulator_addLidarPacket(event->lidFrame, g_accumulator);
        bool ready = false;
        dwPointCloudAccumulator_isReady(&ready, g_accumulator);
        if (ready)
        {
            // Process accumulated points
            dwPointCloudAccumulator_process(g_accumulator);
            // Stitch points into a single point cloud
            dwPointCloudStitcher_process(g_stitcher);
            // Create range image from stitched points
            dwPCRangeImageCreator_process(g_rangeImageCreator);
        }
    }

    // Release the sensor event
    dwSensorManager_releaseAcquiredEvent(event, g_sensorManager);
    return true;
}

// Converts range image to RGBA for rendering
void makeRGBAImage(dwImageCPU* imageRGBA, const dwImageCPU* rangeImage)
{
    // Get range image data
    float32_t* data = reinterpret_cast<float32_t*>(rangeImage->data[0]);
    // Find min and max values for scaling
    auto minmax = std::minmax_element(data, data + rangeImage->prop.height * rangeImage->prop.width);
    float32_t minValue = data[minmax.first - data];
    float32_t maxValue = data[minmax.second - data];
    float32_t delta = maxValue - minValue;

    // Convert to RGBA
    for (uint32_t i = 0; i < rangeImage->prop.width * rangeImage->prop.height; i++)
    {
        uint8_t scaledValue = delta > 1e-6f ? static_cast<uint8_t>(255.f * (maxValue - data[i]) / delta) : 0;
        imageRGBA->data[0][4 * i] = scaledValue;     // Red
        imageRGBA->data[0][4 * i + 1] = scaledValue; // Green
        imageRGBA->data[0][4 * i + 2] = scaledValue; // Blue
        imageRGBA->data[0][4 * i + 3] = 255;         // Alpha
    }
}

// Renders the range image
void render()
{
    // Reset render engine
    dwRenderEngine_reset(g_renderEngine);
    // Get depth image data
    dwImageCUDA* srcImage = nullptr;
    dwImageCPU* input = nullptr;
    dwImage_getCUDA(&srcImage, g_stitchedDepthImage);
    dwImage_getCPU(&input, g_stitchedDepthImage);
    // Copy CUDA data to CPU
    cudaMemcpy(input->data[0], srcImage->dptr[0], srcImage->prop.width * srcImage->prop.height * sizeof(float32_t), cudaMemcpyDeviceToHost);
    // Convert to RGBA
    dwImageCPU* imageRGBA = nullptr;
    dwImage_getCPU(&imageRGBA, g_imageHandleRGBA);
    makeRGBAImage(imageRGBA, input);
    // Stream and render image
    dwImageHandle_t imageGLHandle = DW_NULL_HANDLE;
    dwImageStreamerGL_producerSend(g_imageHandleRGBA, g_image2GL);
    dwImageStreamerGL_consumerReceive(&imageGLHandle, 30000, g_image2GL);
    if (imageGLHandle)
    {
        dwImageGL* imageGL = nullptr;
        dwImage_getGL(&imageGL, imageGLHandle);
        dwVector2f range = {static_cast<float32_t>(imageGL->prop.width), static_cast<float32_t>(imageGL->prop.height)};
        dwRenderEngine_setCoordinateRange2D(range, g_renderEngine);
        dwRenderEngine_renderImage2D(imageGL, {0.0f, 0.0f, range.x, range.y}, g_renderEngine);
        dwImageStreamerGL_consumerReturn(&imageGLHandle, g_image2GL);
        dwImageStreamerGL_producerReturn(nullptr, 30000, g_image2GL);
    }
}

// Releases all DriveWorks resources
void release()
{
    if (g_imageHandleRGBA)
        dwImage_destroy(g_imageHandleRGBA);
    if (g_image2GL)
        dwImageStreamerGL_release(g_image2GL);
    if (g_stitchedDepthImage)
        dwImage_destroy(g_stitchedDepthImage);
    if (g_accumulatedPoints.points)
        dwPointCloud_destroyBuffer(&g_accumulatedPoints);
    if (g_stitchedPoints.points)
        dwPointCloud_destroyBuffer(&g_stitchedPoints);
    if (g_accumulator)
        dwPointCloudAccumulator_release(g_accumulator);
    if (g_stitcher)
        dwPointCloudStitcher_release(g_stitcher);
    if (g_rangeImageCreator)
        dwPCRangeImageCreator_release(g_rangeImageCreator);
    if (g_sensorManager)
    {
        dwSensorManager_stop(g_sensorManager);
        dwSensorManager_release(g_sensorManager);
    }
    if (g_rig)
        dwRig_release(g_rig);
    if (g_renderEngine)
        dwRenderEngine_release(g_renderEngine);
    if (g_viz)
        dwVisualizationRelease(g_viz);
    if (g_sal)
        dwSAL_release(g_sal);
    if (g_context)
        dwRelease(g_context);
    cudaStreamDestroy(g_stream);
}

int main(int argc, const char* argv[])
{
    // Parse command-line arguments
    ProgramArguments args({
        ProgramArguments::Option_t("rigFile", (dw_samples::SamplesDataPath::get() + "/samples/sensors/lidar/rig.json").c_str())
    });
    if (!args.parse(argc, argv))
        return -1;

    // Initialize DriveWorks and load rig file
    initDriveWorks(args.get("rigFile").c_str());
    initSensors();

    // Get LIDAR properties
    dwSensorHandle_t lidarHandle;
    dwSensorManager_getSensorHandle(&lidarHandle, 0, g_sensorManager);
    dwLidarProperties lidarProps;
    dwSensorLidar_getProperties(&lidarProps, lidarHandle);

    // Initialize buffers, accumulation, stitching, range images, and rendering
    initBuffers(lidarProps);
    initAccumulation(lidarProps);
    initStitching();
    initRangeImages();
    initRendering();

    // Create and run GLFW window
    WindowGLFW window("Point Cloud Sample", 1280, 800, false);
    while (!window.shouldClose())
    {
        // Process one LIDAR spin
        if (!getSpin())
            break;
        // Render the range image
        render();
        // Swap buffers and poll events
        window.swapBuffers();
        WindowGLFW::pollEvents();
    }

    // Clean up resources
    release();
    return 0;
}
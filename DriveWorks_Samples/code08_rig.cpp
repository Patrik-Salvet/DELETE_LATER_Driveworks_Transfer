#include <dw/core/context/Context.h>
#include <dw/core/base/Version.h>
#include <dw/rig/Rig.h>
#include <framework/ProgramArguments.hpp>
#include <framework/SamplesDataPath.hpp>
#include <iostream>

// Global handles for DriveWorks context and rig configuration
dwContextHandle_t g_context = DW_NULL_HANDLE;
dwRigHandle_t g_rig = DW_NULL_HANDLE;

// Initializes the DriveWorks SDK and loads the rig configuration file
// - rigFile: Path to the rig.json file containing vehicle and sensor info
void initialize(const char* rigFile)
{
    // Set up empty context parameters for SDK initialization
    dwContextParameters params = {};
    // Initialize DriveWorks SDK, creating a context for all SDK operations
    dwInitialize(&g_context, DW_VERSION, &params);
    // Load the rig file into a rig handle for accessing vehicle and sensor data
    dwRig_initializeFromFile(&g_rig, g_context, rigFile);
}

// Prints vehicle dimensions from the rig file
void printVehicle()
{
    // Structure to hold vehicle data (e.g., width, height, length)
    dwGenericVehicle vehicle;
    // Retrieve vehicle data from the rig handle
    dwRig_getGenericVehicle(&vehicle, g_rig);
    // Print vehicle dimensions
    std::cout << "Vehicle Info:\n";
    std::cout << " Width: " << vehicle.body.width << "\n";
    std::cout << " Height: " << vehicle.body.height << "\n";
    std::cout << " Length: " << vehicle.body.length << "\n";
}

// Prints the number of sensors and their names and protocols
void printSensors()
{
    // Variable to store the number of sensors in the rig
    uint32_t sensorCount;
    // Get the total number of sensors defined in the rig
    dwRig_getSensorCount(&sensorCount, g_rig);
    // Print the sensor count
    std::cout << "Sensor Count: " << sensorCount << "\n";
    // Loop through each sensor
    for (uint32_t i = 0; i < sensorCount; ++i)
    {
        std::cout << " Sensor " << i << ":\n";
        // Pointer to store sensor name
        const char* name;
        // Get the sensor's name (e.g., "camera0")
        if (dwRig_getSensorName(&name, i, g_rig) == DW_SUCCESS)
            std::cout << "  Name: " << name << "\n";
        // Pointer to store sensor protocol
        const char* protocol;
        // Get the sensor's protocol (e.g., "camera.virtual")
        if (dwRig_getSensorProtocol(&protocol, i, g_rig) == DW_SUCCESS)
            std::cout << "  Protocol: " << protocol << "\n";
    }
}

// Releases DriveWorks resources to free memory
void release()
{
    // Free the rig handle if it was created
    if (g_rig)
        dwRig_release(g_rig);
    // Free the context handle if it was created
    if (g_context)
        dwRelease(g_context);
}

int main(int argc, const char* argv[])
{
    // Set default path to rig.json file
    ProgramArguments args({
        ProgramArguments::Option_t("rigconfig", (dw_samples::SamplesDataPath::get() + "/samples/sfm/triangulation/rig.json").c_str())
    });

    // Parse command-line arguments; exit if invalid
    if (!args.parse(argc, argv))
        return -1;

    // Initialize SDK and load rig file
    initialize(args.get("rigconfig").c_str());
    // Print vehicle and sensor information
    printVehicle();
    printSensors();
    // Clean up resources
    release();

    return 0;
}
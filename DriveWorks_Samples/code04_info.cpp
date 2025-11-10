
// info

#include <iostream>
#include <signal.h>
#include <fstream>

#include <stdio.h>
#include <stdlib.h>
#include <memory>

#ifdef LINUX
#include <execinfo.h>
#include <unistd.h>
#endif

#include <cstring>
#include <functional>
#include <list>
#include <iomanip>

#include <chrono>
#include <mutex>
#include <condition_variable>

#include <framework/Log.hpp>
#include <framework/Checks.hpp>

#include <dw/core/context/Context.h>   // main brain
#include <dw/core/logger/Logger.h>     // print things to screen
#include <dw/core/base/Version.h>      // SDK version check

#include <dw/sensors/Sensors.h>        // sensor factory (HAL = Hardware Abstraction Layer)

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    dwContextHandle_t sdk = DW_NULL_HANDLE; // Box to hold the DriveWorks brain
    dwSALHandle_t hal     = DW_NULL_HANDLE; // Box to hold the factory (SAL = makes sensors)

    // --- Logger ---
    CHECK_DW_ERROR(dwLogger_initialize(getConsoleLoggerCallback(true)));
    CHECK_DW_ERROR(dwLogger_setLogLevel(DW_LOG_VERBOSE));

    // --- Init SDK brain ---
    dwContextParameters sdkParams = {}; // Empty paper with instructions
    CHECK_DW_ERROR(dwInitialize(&sdk, DW_VERSION, &sdkParams)); // Give paper → create brain → put in sdk box

    // --- Init HAL factory ---
    CHECK_DW_ERROR(dwSAL_initialize(&hal, sdk)); // HAL = Hardware Abstraction Layer (factory that knows about sensors)

    // --- Detect current platform ---
    dwPlatformOS currentPlatform;
    dwPlatformOS platform[] = {DW_PLATFORM_OS_LINUX, DW_PLATFORM_OS_V5L, DW_PLATFORM_OS_V5Q};
    CHECK_DW_ERROR(dwSAL_getPlatform(&currentPlatform, hal)); // Ask HAL: "where am I running?"

    // --- Loop through all supported platforms and ask what sensors exist ---
    for (size_t i = 0; i < sizeof(platform) / sizeof(dwPlatformOS); i++)
    {
        const char* name = nullptr;
        CHECK_DW_ERROR(dwSAL_getPlatformInfo(&name, platform[i], hal)); // Ask: "what’s this platform called?"
        std::cout << "Platform: " << name;
        if (platform[i] == currentPlatform) // Mark the one we are actually on
            std::cout << " - CURRENT";
        std::cout << ": " << std::endl;

        // Ask HAL: "how many sensors exist here?"
        uint32_t numSensors = 0;
        CHECK_DW_ERROR(dwSAL_getNumSensors(&numSensors, platform[i], hal));

        // Loop through each sensor → ask what it is
        for (uint32_t j = 0; j < numSensors; j++)
        {
            const char* protocol = ""; // like "camera.gmsl" or "lidar.virtual"
            const char* params   = ""; // configuration string for that sensor
            CHECK_DW_ERROR(dwSAL_getSensorProtocol(&protocol, j, platform[i], hal));
            CHECK_DW_ERROR(dwSAL_getSensorParameterString(&params, j, platform[i], hal));

            std::cout << "   Sensor [" << j << "] : "
                      << protocol << " ? " << params << std::endl;
        }

        // If no sensors at all → complain
        if (numSensors == 0)
        {
            std::cout << "   NO SENSORS AVAILABLE" << std::endl;
        }
        std::cout << std::endl;
    }

    // --- Cleanup ---
    // Fire the factory first, then the brain, then the loudspeaker
    dwSAL_release(hal);
    dwRelease(sdk);
    dwLogger_release();

    return 0;
}
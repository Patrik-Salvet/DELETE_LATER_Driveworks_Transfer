#include <iostream>
#include <dw/core/context/Context.h>
#include <dw/core/base/Version.h>
#include <dw/core/logger/Logger.h>
#include <framework/Log.hpp>

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    dwContextHandle_t sdk = DW_NULL_HANDLE;

    dwLogger_initialize(getConsoleLoggerCallback(true));
    dwLogger_setLogLevel(DW_LOG_INFO);

    dwContextParameters sdkParams = {};
    dwVersion sdkVersion;
    dwGetVersion(&sdkVersion);

    dwStatus status = dwInitialize(&sdk, DW_VERSION, &sdkParams);
    if (status != DW_SUCCESS) {
        std::cerr << "Cannot initialize DriveWorks SDK" << std::endl;
        return -1;
    }

    std::cout << "DriveWorks SDK initialized." << std::endl;
    std::cout << "Version: " 
              << sdkVersion.major << "." 
              << sdkVersion.minor << "." 
              << sdkVersion.patch << std::endl;

    // Query GPUs
    int32_t gpuCount = 0;
    status = dwContext_getGPUCount(&gpuCount, sdk);
    if (status != DW_SUCCESS) {
        std::cerr << "Cannot get GPU count" << std::endl;
        dwRelease(sdk);
        return -1;
    }

    std::cout << "Detected GPUs: " << gpuCount << std::endl;

    // Print GPU names
    for (int32_t i = 0; i < gpuCount; ++i) {
        cudaDeviceProp props{};
        if (dwContext_getGPUProperties(&props, i, sdk) == DW_SUCCESS) {
            std::cout << "GPU[" << i << "]: " << props.name << std::endl;
        }
    }

    // Cleanup
    dwRelease(sdk);
    dwLogger_release();

    return 0;
}


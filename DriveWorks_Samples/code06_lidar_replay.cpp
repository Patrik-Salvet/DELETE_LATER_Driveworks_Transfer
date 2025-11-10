
// lidar_replay

#include <dw/core/base/Version.h>
#include <dw/sensors/lidar/Lidar.h>
#include <dw/sensors/Sensors.h>
#include <dw/visualization/RenderEngine.h>
#include <dw/visualization/Visualization.h>

#include <iostream>
#include <vector>
#include <csignal>
#include <cstring>
#include <chrono>

#define CHECK_DW_ERROR(x)                                                      \
    do {                                                                       \
        dwStatus s = (x);                                                      \
        if (s != DW_SUCCESS) {                                                 \
            std::cerr << "DriveWorks error: " << dwGetStatusName(s)            \
                      << " at " << __FILE__ << ":" << __LINE__ << std::endl;   \
            std::exit(-1);                                                     \
        }                                                                      \
    } while (0)

// Global flag that says "keep running" → we flip it to false when CTRL+C pressed
static bool gRun = true;
void sigHandler(int) { gRun = false; }

int main(int argc, const char** argv)
{
    // If no lidar file given → tell user how to use it
    if (argc < 2) {
        std::cout << "Usage: " << argv[0]
                  << " file=<lidar_file.bin>\n";
        return 0;
    }

    // Catch CTRL+C so we don’t hard-crash
    std::signal(SIGINT, sigHandler);

    // ---------------------------------------------------
    // Initialize DriveWorks SDK
    // ---------------------------------------------------
    dwContextHandle_t ctx = DW_NULL_HANDLE;  // SDK brain
    dwSALHandle_t sal     = DW_NULL_HANDLE;  // sensor factory

    dwContextParameters ctxParams{};         // options for SDK brain
    CHECK_DW_ERROR(dwInitialize(&ctx, DW_VERSION, &ctxParams)); // boot SDK
    CHECK_DW_ERROR(dwSAL_initialize(&sal, ctx));                // boot sensor factory

    // ---------------------------------------------------
    // Create lidar sensor from a file
    // ---------------------------------------------------
    dwSensorParams sp{};
    sp.protocol   = "lidar.virtual";  // virtual = replay from file, not real hardware
    sp.parameters = argv[1];          // e.g. "file=myLidarData.bin"

    dwSensorHandle_t lidar = DW_NULL_HANDLE;
    CHECK_DW_ERROR(dwSAL_createSensor(&lidar, sp, sal)); // make a lidar sensor

    // Ask lidar what it looks like
    dwLidarProperties props{};
    CHECK_DW_ERROR(dwSensorLidar_getProperties(&props, lidar));

    // Print some basic info about the lidar
    std::cout << "Loaded lidar: " << props.deviceString
              << " | points/scan=" << props.pointsPerSpin
              << " | freq=" << props.spinFrequency << " Hz\n";

    // Make a bucket to collect one full spin of lidar points
    std::vector<dwLidarPointXYZI> pointCloud;
    pointCloud.reserve(props.pointsPerSpin); // reserve space so it’s faster

    // ---------------------------------------------------
    // Start lidar
    // ---------------------------------------------------
    CHECK_DW_ERROR(dwSensor_start(lidar));

    // ---------------------------------------------------
    // Main loop: keep reading lidar packets
    // ---------------------------------------------------
    while (gRun) {
        const dwLidarDecodedPacket* packet = nullptr;
        // Wait up to 1 second for a packet
        dwStatus s = dwSensorLidar_readPacket(&packet, 1000000, lidar);

        if (s == DW_SUCCESS) {
            // Got a packet! copy all its points into our bucket
            for (uint32_t i = 0; i < packet->nPoints; i++) {
                pointCloud.push_back(packet->pointsXYZI[i]);
            }

            // If packet says the spin is finished (360° done)
            if (packet->scanComplete) {
                // Print how many points we collected
                std::cout << "[Spin complete] "
                          << pointCloud.size() << " points | "
                          << "host ts=" << packet->hostTimestamp
                          << " | sensor ts=" << packet->sensorTimestamp
                          << std::endl;

                // (Optional) Example: dump points to file
                // std::ofstream fout("lidar_frame.bin", std::ios::binary);
                // fout.write(reinterpret_cast<char*>(pointCloud.data()),
                //            pointCloud.size() * sizeof(dwLidarPointXYZI));

                // Empty bucket for next spin
                pointCloud.clear();
            }

            // Tell DriveWorks we’re done with this packet
            CHECK_DW_ERROR(dwSensorLidar_returnPacket(packet, lidar));
        }
        else if (s == DW_END_OF_STREAM) {
            // No more data in the file, so reset and start over
            std::cout << "End of stream. Resetting...\n";
            dwSensor_reset(lidar);
            pointCloud.clear();
        }
        else if (s == DW_TIME_OUT) {
            // Didn’t get a packet in 1 second, just complain
            std::cout << "Timeout waiting for lidar packet\n";
        }
        else {
            // Any other weird thing → quit
            CHECK_DW_ERROR(s);
        }
    }

    // ---------------------------------------------------
    // Cleanup: kill everything nicely
    // ---------------------------------------------------
    dwSAL_releaseSensor(lidar); // destroy lidar
    dwSAL_release(sal);         // destroy sensor factory
    dwRelease(ctx);             // destroy SDK brain

    return 0;
}
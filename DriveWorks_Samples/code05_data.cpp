
// data

#include <iostream>
#include <string>
#include <csignal>

#include <dw/core/base/Version.h>
#include <dw/sensors/Sensors.h>
#include <dw/sensors/sensormanager/SensorManager.h>

#define CHECK_DW_ERROR(x)                                                      \
    do {                                                                       \
        dwStatus _status = (x);                                                \
        if (_status != DW_SUCCESS) {                                           \
            std::cerr << "DriveWorks error " << dwGetStatusName(_status)       \
                      << " at " << __FILE__ << ":" << __LINE__ << std::endl;   \
            std::exit(-1);                                                     \
        }                                                                      \
    } while (0)


static bool gRun = true;    // Global flag to keep main loop running
void sigHandler(int) { gRun = false; }  // If user hits CTRL+C, stop the loop

int main(int argc, const char** argv)
{
    if (argc < 3) {
        std::cout << "Usage: " << argv[0]
                  << " <driver> <params.bin>\n"
                  << "Example:\n  " << argv[0]
                  << " data.virtual file=data_socket.bin\n";
        return 0;
    }

    std::signal(SIGINT, sigHandler);        // Hook up CTRL+C so we can stop

    // -------------------- Init section --------------------
    dwContextHandle_t ctx = DW_NULL_HANDLE;         // DriveWorks brain
    dwSALHandle_t sal     = DW_NULL_HANDLE;         // Factory for sensors
    dwSensorManagerHandle_t sm = DW_NULL_HANDLE;    // Manages many sensors

    dwContextParameters sdkParams{};                // SDK setup options
    CHECK_DW_ERROR(dwInitialize(&ctx, DW_VERSION, &sdkParams)); // start SDK brain
    CHECK_DW_ERROR(dwSAL_initialize(&sal, ctx));                // start sensor factory
    CHECK_DW_ERROR(dwSensorManager_initialize(&sm, 16, sal));   // can handle up to 16 sensors

    // -------------------- Sensor setup --------------------
    dwSensorParams params{};
    params.protocol   = argv[1];   // first arg = what kind of sensor
    params.parameters = argv[2];   // second arg = sensor config file

    // -------------------- Start sensors --------------------
    CHECK_DW_ERROR(dwSensorManager_addSensor(params, 0, sm)); // add sensor at slot 0
    CHECK_DW_ERROR(dwSensorManager_start(sm));                // start all sensors

    // -------------------- Main read loop --------------------
    while (gRun) {
        const dwSensorEvent* ev{}; // will hold one event (like new data)
        // wait up to 1 second for something to happen
        dwStatus status = dwSensorManager_acquireNextEvent(&ev, 1000000, sm);

        if (status == DW_SUCCESS && ev->type == DW_SENSOR_DATA) {
            // Got new data from sensor
            const dwDataPacket* frame = ev->dataFrame;
            std::cout << "[" << frame->hostTimestamp    // print when it arrived
                      << "] received frame, size=" << frame->size // and size
                      << std::endl;
            // Tell manager we’re done with this event
            dwSensorManager_releaseAcquiredEvent(ev, sm);
        }
        else if (status == DW_END_OF_STREAM) {
            // No more data ever, stop loop
            std::cout << "End of stream\n";
            break;
        }
        else if (status == DW_TIME_OUT || status == DW_NOT_READY) {
            // Just no new data right now, keep waiting
            continue;
        }
        else {
            // Any other weird status = scream and quit
            CHECK_DW_ERROR(status);
        }
    }

    // -------------------- Cleanup --------------------
    // Close everything in reverse order
    dwSensorManager_release(sm); // kill manager
    dwSAL_release(sal);          // kill factory
    dwRelease(ctx);              // kill brain

    return 0;
}
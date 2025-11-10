
// camera

#include <dw/core/context/Context.h>
#include <dw/core/logger/Logger.h>
#include <dw/sensors/Sensors.h>
#include <dw/sensors/camera/Camera.h>
#include <dw/interop/streamer/ImageStreamer.h>
#include <dw/visualization/Renderer.h>
#include <dw/visualization/RenderEngine.h>
#include <dw/visualization/Visualization.h>

#include <iostream>

int main(int argc, const char** argv)
{
    (void)argc;
    (void)argv;

// --- Initialize DriveWorks ---
    dwContextHandle_t context = DW_NULL_HANDLE;     // Make an empty box, later driveworks will put the main brain inside this box
    dwContextParameters params = {};                // Create a paper to write down what brain I want - (like CPU or GPU, etc.)
    dwLogger_initializeDefault();
    dwLogger_setLogLevel(DW_LOG_VERBOSE);
    if (dwInitialize(&context, DW_VERSION, &params) != DW_SUCCESS) {    // Give the paper to driveworks and ask it to create the brain and put it in the box
        std::cerr << "Failed to init DW" << std::endl;
        return -1;
    }

// --- Initialize Sensor Abstraction Layer (SAL) ---
    dwSALHandle_t sal = DW_NULL_HANDLE;
    dwSAL_initialize(&sal, context);        // Create factory that can create sensors

// --- Create camera sensor ---
    dwSensorHandle_t camera = DW_NULL_HANDLE;   // Make a empty box to hold the camera
    dwSensorParams camParams {};                 // Create a paper to write down what camera I want
    camParams.protocol   = "camera.gmsl";       // Write on the paper that I want a GMSL camera
    camParams.parameters = "output-format=processed";
    if (dwSAL_createSensor(&camera, camParams, sal) != DW_SUCCESS) {     // Ask the factory to create the camera and put it in the box
        std::cerr << "Failed to create camera" << std::endl;
        return -1;
    }

// --- Start camera ---
    dwSensor_start(camera);     // Starts producing frames so I can grab them later

// --- Init Visualization ---
    dwVisualizationContextHandle_t viz = DW_NULL_HANDLE;    // Make an empty box to hold a studio
    dwVisualizationInitialize(&viz, context);               // Ask driveworks to open an art studio - empty room where we will create our drawings later

    dwRenderEngineHandle_t renderEngine = DW_NULL_HANDLE;   // Make an empty box to hold the tools I'll be drawing with
    dwRenderEngineParams renderParams{};                    // Create a blueprint paper to write down what tools I want

    dwRenderEngine_initDefaultParams(&renderParams, 1280, 720);     // Write on the paper that I want a 1280x720 canvas
    dwRenderEngine_initialize(&renderEngine, &renderParams, viz);   //  Hand the blueprint paper to the studio and ask it to create the tools

// --- Init streamer from CUDA to GL ---
    dwImageProperties props{};                                  // Create a paper to write down what kind of image I want (size, format, etc)
    dwSensorCamera_getImageProperties(&props, DW_CAMERA_OUTPUT_CUDA_RGBA_UINT8, camera);    // Ask the camera what image properties it produces and write it down on the paper
    dwImageStreamerHandle_t streamer = DW_NULL_HANDLE;          // Make an empty box, which later holds the tools that moves images around
    dwImageStreamerGL_initialize(&streamer, &props, DW_IMAGE_GL, context);          // Ask driveworks to buil a delivery guy (the streamer) that takes pictures from CUDA memory
                                                                                    // and delivers them to OpenGL memory, so we can display them

// --- Main loop (grab, stream, display) ---
    for (int frameCount = 0; frameCount < 500; ++frameCount) {      // Show me 500 pictures from the camera, then stop
        dwCameraFrameHandle_t frame = DW_NULL_HANDLE;               // Make an empty box to hold the picture
        if (dwSensorCamera_readFrame(&frame, 33333, camera) != DW_SUCCESS) {    // if the camera doesn't provide it in time (33ms = 30fps) just skip this frame and continue
            continue;
        }

        // get CUDA image
        dwImageHandle_t img = DW_NULL_HANDLE;
        dwSensorCamera_getImage(&img, DW_CAMERA_OUTPUT_CUDA_RGBA_UINT8, frame); // Grab the actual picture from the box in CUDA format (GPU memory)

        // send to GL
        dwImageStreamerGL_producerSend(img, streamer);                  // Give the picture to the delivery guy (the streamer) and ask him to deliver it to OpenGL memory
        dwImageHandle_t frameGL = DW_NULL_HANDLE;
        dwImageStreamerGL_consumerReceive(&frameGL, 33000, streamer);   // Delivery guy walks over to OpenGL land and gives you the converted picture so you can later show it

        // render
        dwImageGL* imageGL = nullptr;
        dwImage_getGL(&imageGL, frameGL);                               // Take the picture out of the box
        dwRenderEngine_renderImage2D(imageGL, {0, 0, (float)imageGL->prop.width, (float)imageGL->prop.height}, renderEngine);  // Tell the engine to draw the picture on the canvas - frame drawn on screen.

        // cleanup and give everything back
        dwImageStreamerGL_consumerReturn(&frameGL, streamer);   // Tell the delivery guy to take your GL picture back
        dwImageStreamerGL_producerReturn(nullptr, 0, streamer); // also tell him to take back the CUDA picture too
        dwSensorCamera_returnFrame(&frame);                  // Tell the camera that you are done with the picture and it can reuse the memory for future pictures
    }

// --- Cleanup ---
    dwImageStreamerGL_release(streamer);
    dwRenderEngine_release(renderEngine);
    dwVisualizationRelease(viz);
    dwSAL_releaseSensor(camera);
    dwSAL_release(sal);
    dwRelease(context);
    dwLogger_release();

    return 0;
}

// Summary: 
// “Hey, I just grabbed a picture, gave it to the pizza delivery dude, and now I’m painting it on the wall — but don’t forget to give it all back, or the memory gods will be angry.”

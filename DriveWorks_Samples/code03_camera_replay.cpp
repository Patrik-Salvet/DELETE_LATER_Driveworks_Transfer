
// camera_replay

#include <iostream>
#include <string>
#include <GLFW/glfw3.h>

#include <dw/core/base/Version.h>
#include <dw/core/context/Context.h>
#include <dw/sensors/Sensors.h>
#include <dw/sensors/camera/Camera.h>
#include <dw/image/Image.h>
#include <dw/interop/streamer/ImageStreamer.h>
#include <dwvisualization/core/RenderEngine.h>
#include <dwvisualization/core/Renderer.h>
#include <dwvisualization/interop/ImageStreamer.h>

struct DWHandles {
    dwContextHandle_t context = DW_NULL_HANDLE;         // Box for the DriveWorks brain
    dwSALHandle_t sal = DW_NULL_HANDLE;                 // Box for the sensor factory
    dwSensorHandle_t camera = DW_NULL_HANDLE;           // Box for the camera
    dwCameraFrameHandle_t frame = DW_NULL_HANDLE;       // Box for the current frame
    dwImageHandle_t imageRGBA = DW_NULL_HANDLE;         // Box for the CUDA image
    dwImageStreamerHandle_t image2GL = DW_NULL_HANDLE;  // Delivery guy box (CUDA → GL)
    dwRendererHandle_t renderer = DW_NULL_HANDLE;       // Box for the paintbrush
};

bool initDriveWorks(DWHandles& h, const char* videoFile)
{
    // --- Logger and context ---
    dwLogger_initialize(DW_LOG_VERBOSE);
    dwContextParameters sdkParams = {};    // Paper describing the brain settings
    if (dwInitialize(&h.context, DW_VERSION, &sdkParams) != DW_SUCCESS) return false; // Create the brain and put it in the box
    if (dwSAL_initialize(&h.sal, h.context) != DW_SUCCESS) return false;              // Create the factory for making sensors

    // --- Camera ---
    dwSensorParams sensorParams{};                         // Paper describing the camera
    std::string camParams = "video=" + std::string(videoFile); // Write on the paper: I want a video file as a virtual camera
    sensorParams.protocol = "camera.virtual";              // Protocol = fake camera that replays video
    sensorParams.parameters = camParams.c_str();
    if (dwSAL_createSensor(&h.camera, sensorParams, h.sal) != DW_SUCCESS) return false; // Ask factory for this camera

    dwCameraProperties camProps{};                         // Box to hold camera properties
    dwSensorCamera_getSensorProperties(&camProps, h.camera); // Ask camera what it looks like
    std::cout << "Camera: " << camProps.resolution.x << "x"
              << camProps.resolution.y << " @" << camProps.framerate << " FPS\n"; // Print resolution and FPS

    // --- Streamer to GL ---
    dwImageProperties from {};                              // Paper for image properties
    dwSensorCamera_getImageProperties(&from, DW_CAMERA_OUTPUT_CUDA_RGBA_UINT8, h.camera); // Ask camera what kind of pictures it makes
    dwImageStreamerGL_initialize(&h.image2GL, &from, DW_IMAGE_GL, h.context); // Hire delivery guy to carry CUDA → GL

    // --- Renderer ---
    dwVisualizationContextHandle_t viz;                    // Box for the art studio
    dwVisualizationInitialize(&viz, h.context);            // Open the art studio
    dwRenderer_initialize(&h.renderer, viz);               // Get the paintbrush inside the studio

    // --- Start camera ---
    dwSensor_start(h.camera);                              // Turn camera ON so it spits out frames
    return true;
}

void shutdownDriveWorks(DWHandles& h)
{
    if (h.frame) dwSensorCamera_returnFrame(&h.frame);     // Give last frame back
    dwSensor_stop(h.camera);                               // Turn camera OFF
    dwSAL_releaseSensor(h.camera);                         // Throw camera away
    dwImageStreamerGL_release(h.image2GL);                 // Fire the delivery guy
    dwRenderer_release(h.renderer);                        // Drop the paintbrush
    dwSAL_release(h.sal);                                  // Close the factory
    dwRelease(h.context);                                  // Kill the brain
    dwLogger_release();                                    // Turn off the loudspeaker
}

void renderFrame(DWHandles& h)
{
    if (h.frame) dwSensorCamera_returnFrame(&h.frame);     // Return old frame before grabbing a new one

    // --- Grab frame from camera ---
    if (dwSensorCamera_readFrame(&h.frame, 33000, h.camera) != DW_SUCCESS) return; // Wait 33ms for a new frame
    dwSensorCamera_getImage(&h.imageRGBA, DW_CAMERA_OUTPUT_CUDA_RGBA_UINT8, h.frame); // Get the image in CUDA format

    // --- Push to GL (deliver) ---
    dwImageStreamerGL_producerSend(h.imageRGBA, h.image2GL);   // Give CUDA image to delivery guy
    dwImageHandle_t frameGL;
    if (dwImageStreamerGL_consumerReceive(&frameGL, 33000, h.image2GL) == DW_SUCCESS) // Delivery guy brings it back as GL image
    {
        dwImageGL* imageGL;
        dwImage_getGL(&imageGL, frameGL);                      // Open the GL package
        dwRenderer_renderTexture(imageGL->tex, imageGL->target, h.renderer); // Paint it onto the canvas

        dwImageStreamerGL_consumerReturn(&frameGL, h.image2GL); // Return GL image package
        dwImageStreamerGL_producerReturn(nullptr, 33000, h.image2GL); // Return CUDA image package
    }
}

int main(int argc, const char** argv)
{
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " <video.h264>\n"; // Yell at user if no video file
        return 0;
    }

    // --- Init GLFW (open room window) ---
    if (!glfwInit()) return -1;                             // Start window system
    GLFWwindow* window = glfwCreateWindow(1280, 800, "Camera Replay", nullptr, nullptr); // Make a room window
    glfwMakeContextCurrent(window);                         // Focus on this window

    // --- Init DriveWorks (brain, camera, delivery guy, art studio) ---
    DWHandles h;
    if (!initDriveWorks(h, argv[1])) {                      // Try to set everything up
        std::cerr << "Failed to initialize DriveWorks.\n";  // Cry if it fails
        return -1;
    }

    // --- Main loop (keep painting until window closes) ---
    while (!glfwWindowShouldClose(window))                  // While the user doesn’t slam the window shut
    {
        glClear(GL_COLOR_BUFFER_BIT);                       // Erase old painting
        renderFrame(h);                                     // Grab + deliver + paint new frame
        glfwSwapBuffers(window);                            // Show new painting on the wall
        glfwPollEvents();                                   // Listen for user actions
    }

    // --- Cleanup ---
    shutdownDriveWorks(h);                                  // Fire everyone, destroy everything
    glfwDestroyWindow(window);                              // Close the room window
    glfwTerminate();                                        // Shut down window system
    return 0;                                               // Done
}

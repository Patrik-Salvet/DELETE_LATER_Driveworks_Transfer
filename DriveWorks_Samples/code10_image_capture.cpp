#define _CRT_SECURE_NO_WARNINGS

#include <dw/core/context/Context.h>
#include <dw/core/base/Version.h>
#include <dw/sal/SAL.h>
#include <dwvisualization/core/VisualizationContext.h>
#include <dwvisualization/core/Renderer.h>
#include <dwvisualization/core/RenderEngine.h>
#include <dwvisualization/image/FrameCapture.h>
#include <framework/ProgramArguments.hpp>
#include <framework/WindowGLFW.hpp>
#include <framework/SimpleStreamer.hpp>
#include <image_common/utils.hpp>
#include <memory>
#include <string>

// Global handles for DriveWorks components
dwContextHandle_t g_context = DW_NULL_HANDLE;
dwSALHandle_t g_sal = DW_NULL_HANDLE;
dwVisualizationContextHandle_t g_viz = DW_NULL_HANDLE;
dwRendererHandle_t g_renderer = DW_NULL_HANDLE;
dwRenderEngineHandle_t g_renderEngine = DW_NULL_HANDLE;
dwFrameCaptureHandle_t g_frameCapture = DW_NULL_HANDLE;
dwImageHandle_t g_rgbaCUDA = DW_NULL_HANDLE;
std::unique_ptr<SimpleImageStreamerGL<>> g_streamer;
uint32_t g_frameCount = 0;
const uint32_t WINDOW_WIDTH = 1280;
const uint32_t WINDOW_HEIGHT = 800;

// Initializes DriveWorks SDK, SAL, visualization, and renderer
void initDriveWorks()
{
    // Set up context parameters
    dwContextParameters params = {};
    // Initialize DriveWorks SDK context
    dwInitialize(&g_context, DW_VERSION, &params);
    // Initialize Sensor Abstraction Layer (SAL)
    dwSAL_initialize(&g_sal, g_context);
    // Initialize visualization context
    dwVisualizationInitialize(&g_viz, g_context);
    // Initialize renderer
    dwRenderer_initialize(&g_renderer, g_viz);
    // Set renderer rectangle to window size
    dwRect rect = {0, 0, WINDOW_WIDTH, WINDOW_HEIGHT};
    dwRenderer_setRect(rect, g_renderer);
    // Initialize render engine
    dwRenderEngineParams reParams = {};
    dwRenderEngine_initDefaultParams(&reParams, WINDOW_WIDTH, WINDOW_HEIGHT);
    dwRenderEngine_initialize(&g_renderEngine, &reParams, g_viz);
}

// Initializes frame capture and image buffers
void initCapture(const char* captureFile, const char* framerate)
{
    // Set up frame capture parameters
    dwFrameCaptureParams params = {};
    std::string fileParams = "type=disk,format=h264,bitrate=10000000,framerate=" + std::string(framerate) + ",file=" + std::string(captureFile);
    params.params.parameters = fileParams.c_str();
    params.width = WINDOW_WIDTH;
    params.height = WINDOW_HEIGHT;
    params.mode = DW_FRAMECAPTURE_MODE_SERIALIZE;
    // Initialize frame capture
    dwFrameCapture_initialize(&g_frameCapture, &params, g_sal, g_context);
    // Create CUDA image for synthetic data
    dwImageProperties cudaProp = {DW_IMAGE_CUDA, WINDOW_WIDTH, WINDOW_HEIGHT, DW_IMAGE_FORMAT_RGBA_UINT8};
    dwImage_create(&g_rgbaCUDA, cudaProp, g_context);
    // Initialize streamer for rendering
    g_streamer.reset(new SimpleImageStreamerGL<>(cudaProp, 10000, g_context));
}

// Renders a synthetic image with text overlay
void render()
{
    // Generate synthetic CUDA image
    generateImage(g_rgbaCUDA, g_frameCount);
    // Stream image to OpenGL
    dwImageHandle_t frameGL = g_streamer->post(g_rgbaCUDA);
    dwImageGL* glImage;
    dwImage_getGL(&glImage, frameGL);
    // Render the image
    dwRenderer_renderTexture(glImage->tex, glImage->target, g_renderer);
    // Render text overlay
    dwRenderer_setColor(DW_RENDERER_COLOR_WHITE, g_renderer);
    dwRenderer_setFont(DW_RENDER_FONT_VERDANA_64, g_renderer);
    dwRenderer_renderText(g_frameCount % WINDOW_WIDTH, g_frameCount % WINDOW_HEIGHT, "DriveWorks", g_renderer);
    // Append frame to video capture
    dwFrameCapture_appendFrame(g_rgbaCUDA, g_frameCapture);
    // Increment frame counter
    g_frameCount++;
    // Render FPS
    renderutils::renderFPS(g_renderEngine, WindowGLFW::getCurrentFPS());
}

// Releases all DriveWorks resources
void release()
{
    if (g_rgbaCUDA)
        dwImage_destroy(g_rgbaCUDA);
    if (g_frameCapture)
        dwFrameCapture_release(g_frameCapture);
    if (g_streamer)
        g_streamer.reset();
    if (g_renderer)
        dwRenderer_release(g_renderer);
    if (g_renderEngine)
        dwRenderEngine_release(g_renderEngine);
    if (g_viz)
        dwVisualizationRelease(g_viz);
    if (g_sal)
        dwSAL_release(g_sal);
    if (g_context)
        dwRelease(g_context);
}

int main(int argc, const char** argv)
{
    // Parse command-line arguments
    ProgramArguments args({
        ProgramArguments::Option_t("capture-file", "capture.h264", "Output video file name"),
        ProgramArguments::Option_t("capture-framerate", "30", "Capture framerate")
    });
    if (!args.parse(argc, argv))
        return -1;

    // Initialize DriveWorks and renderer
    initDriveWorks();
    // Initialize frame capture
    initCapture(args.get("capture-file").c_str(), args.get("capture-framerate").c_str());

    // Create and run GLFW window
    WindowGLFW window("Image Capture Sample", WINDOW_WIDTH, WINDOW_HEIGHT, false);
    while (!window.shouldClose())
    {
        // Render frame
        render();
        // Swap buffers and poll events
        window.swapBuffers();
        WindowGLFW::pollEvents();
    }

    // Clean up resources
    release();
    return 0;
}
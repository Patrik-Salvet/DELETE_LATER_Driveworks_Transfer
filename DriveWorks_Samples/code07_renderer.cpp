#include <dw/core/base/Version.h>
#include <dw/visualization/base/Renderer.h>
#include <dw/visualization/base/VisualizationContext.h>
#include <framework/DriveWorksSample.hpp>

using namespace dw_samples::common;

class RendererSample : public DriveWorksSample
{
private:
    dwContextHandle_t m_context = DW_NULL_HANDLE;
    dwVisualizationContextHandle_t m_visualizationContext = DW_NULL_HANDLE;
    dwRendererHandle_t m_renderer = DW_NULL_HANDLE;
    dwRenderBufferHandle_t m_renderBuffer = DW_NULL_HANDLE;

public:
    RendererSample(const ProgramArguments& args) : DriveWorksSample(args) {}

    bool onInitialize() override
    {
        // Initialize DriveWorks context
        dwContextParameters sdkParams = {};
        dwInitialize(&m_context, DW_VERSION, &sdkParams);

        // Initialize visualization and renderer
        dwVisualizationInitialize(&m_visualizationContext, m_context);
        dwRenderer_initialize(&m_renderer, m_visualizationContext);

        // Set up render buffer for 4 points
        dwRenderBufferVertexLayout layout;
        layout.posSemantic = DW_RENDER_SEMANTIC_POS_XY;
        layout.posFormat = DW_RENDER_FORMAT_R32G32_FLOAT;
        layout.colSemantic = DW_RENDER_SEMANTIC_COL_NULL;
        layout.colFormat = DW_RENDER_FORMAT_NULL;
        layout.texSemantic = DW_RENDER_SEMANTIC_TEX_NULL;
        layout.texFormat = DW_RENDER_FORMAT_NULL;

        dwRenderBuffer_initialize(&m_renderBuffer, layout, DW_RENDER_PRIM_POINTLIST, 4, m_visualizationContext);

        // Set initial point positions
        float32_t* map;
        uint32_t maxVerts, stride;
        dwRenderBuffer_map(&map, &maxVerts, &stride, m_renderBuffer);
        map[0] = 0.60f; map[1] = 0.25f;
        map[2] = 0.60f; map[3] = 0.75f;
        map[4] = 0.90f; map[5] = 0.25f;
        map[6] = 0.90f; map[7] = 0.75f;
        dwRenderBuffer_unmap(maxVerts, m_renderBuffer);

        // Set renderer properties
        dwRect rect;
        rect.width = getWindowWidth();
        rect.height = getWindowHeight();
        rect.x = 0;
        rect.y = 0;
        dwRenderer_setRect(rect, m_renderer);
        dwRenderer_setPointSize(10.0f, m_renderer);
        dwRenderer_setColor(DW_RENDERER_COLOR_RED, m_renderer);

        return true;
    }

    void onProcess() override
    {
        // Update point positions with slight movement
        static float angle = 0.0f;
        float xOffset = 0.01f * cosf(angle);
        float yOffset = 0.01f * sinf(angle);

        float32_t* map;
        uint32_t maxVerts, stride;
        dwRenderBuffer_map(&map, &maxVerts, &stride, m_renderBuffer);
        map[0] = 0.60f + xOffset; map[1] = 0.25f + yOffset;
        map[2] = 0.60f + xOffset; map[3] = 0.75f + yOffset;
        map[4] = 0.90f + xOffset; map[5] = 0.25f + yOffset;
        map[6] = 0.90f + xOffset; map[7] = 0.75f + yOffset;
        dwRenderBuffer_unmap(maxVerts, m_renderBuffer);

        angle += 0.001f;
    }

    void onRender() override
    {
        // Clear the screen
        glClearColor(0.0, 0.0, 0.0, 0.0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Render points
        dwRenderer_setColor(DW_RENDERER_COLOR_GREEN, m_renderer);
        dwRenderer_renderBuffer(m_renderBuffer, m_renderer);

        // Render simple text
        dwRenderer_setFont(DW_RENDER_FONT_VERDANA_16, m_renderer);
        dwRenderer_setColor(DW_RENDERER_COLOR_RED, m_renderer);
        dwRenderer_renderText(10, getWindowHeight() - 20, "Renderer Sample", m_renderer);
    }

    void onRelease() override
    {
        dwRenderBuffer_release(m_renderBuffer);
        dwRenderer_release(m_renderer);
        dwVisualizationRelease(m_visualizationContext);
        dwRelease(m_context);
    }
};

int main(int argc, const char** argv)
{
    ProgramArguments args(argc, argv, {}, "Simplified Renderer Sample");
    RendererSample app(args);
    app.initializeWindow("Renderer Sample", 1280, 800, args.enabled("offscreen"));
    return app.run();
}
#include "scene/SceneRenderer.h"

#include "core/Logger.h"
#include "scene/Scene.h"

namespace scene
{
    void SceneRenderer::Render(Scene& scene, renderer::IRenderContext& context, renderer::IRenderer& renderer) const
    {
        LOG_METHOD("SceneRenderer", "Render");
        scene.Update();
        renderer.RenderFrame(context, scene.BuildRenderList());
    }
}

#pragma once

#include "renderer/IRenderContext.h"
#include "renderer/IRenderer.h"

namespace scene
{
    class Scene;

    class SceneRenderer
    {
    public:
        void Render(Scene& scene, renderer::IRenderContext& context, renderer::IRenderer& renderer) const;
    };
}

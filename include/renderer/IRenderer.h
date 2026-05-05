#pragma once

#include <cstdint>
#include <vector>

#include "assets/AssetManager.h"
#include "assets/MaterialLibrary.h"
#include "math/mat4.h"
#include "renderer/IRenderContext.h"

namespace scene
{
    struct RenderEntity;
}

namespace renderer
{
    class IRenderer
    {
    public:
        virtual ~IRenderer() = default;

        virtual bool Initialize(
            IRenderContext& context,
            assets::AssetManager& assetManager,
            const assets::MaterialLibrary& materials) = 0;
        virtual void OnResize(uint32_t width, uint32_t height) = 0;
        virtual void SetCameraMatrices(const math::Mat4& view, const math::Mat4& projection) = 0;
        virtual void RenderFrame(IRenderContext& context, const std::vector<scene::RenderEntity>& renderList) = 0;
    };
}

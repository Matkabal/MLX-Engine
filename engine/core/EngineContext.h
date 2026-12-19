#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <windows.h>

#include "assets/AssetManager.h"
#include "assets/MaterialLibrary.h"

namespace renderer
{
    class IRenderContext;
    class IRenderer;
}

namespace core
{
    class EngineContext
    {
    public:
        bool LoadMaterialLibrary(const std::string& materialsPath, std::string* outError = nullptr);
        bool InitializeRenderer(HWND hwnd, uint32_t width, uint32_t height, std::string* outError = nullptr);
        // T8-11: returns true when the render context accepted the new size;
        // false means the request was rejected or the resize failed — callers
        // should keep the previous configuration.
        bool ResizeRenderer(uint32_t width, uint32_t height);
        void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height);
        bool BeginFrame(const float clearColor[4]);
        void EndFrame();

        assets::AssetManager& Assets() { return assetManager_; }
        const assets::AssetManager& Assets() const { return assetManager_; }
        assets::MaterialLibrary& Materials() { return materialLibrary_; }
        const assets::MaterialLibrary& Materials() const { return materialLibrary_; }
        renderer::IRenderContext& RenderContext();
        const renderer::IRenderContext& RenderContext() const;
        renderer::IRenderer& Renderer();
        const renderer::IRenderer& Renderer() const;

    private:
        assets::AssetManager assetManager_{};
        assets::MaterialLibrary materialLibrary_{};
        std::unique_ptr<renderer::IRenderContext> renderContext_{};
        std::unique_ptr<renderer::IRenderer> renderer_{};
    };
}

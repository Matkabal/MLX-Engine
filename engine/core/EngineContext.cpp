#include "engine/core/EngineContext.h"

#include <memory>

#include "core/Logger.h"
#include "renderer/Dx11Context.h"
#include "renderer/Dx11Renderer.h"
#include "renderer/IRenderContext.h"
#include "renderer/IRenderer.h"

namespace core
{
    bool EngineContext::LoadMaterialLibrary(const std::string& materialsPath, std::string* outError)
    {
        return materialLibrary_.LoadFromFile(materialsPath, outError);
    }

    bool EngineContext::InitializeRenderer(HWND hwnd, uint32_t width, uint32_t height, std::string* outError)
    {
        renderContext_ = std::make_unique<renderer::Dx11Context>();
        renderer_ = std::make_unique<renderer::Dx11Renderer>();

        if (!renderContext_->Initialize(hwnd, width, height))
        {
            if (outError)
            {
                *outError = "Failed to initialize render context.";
            }
            renderContext_.reset();
            renderer_.reset();
            return false;
        }

        if (!renderer_->Initialize(*renderContext_, assetManager_, materialLibrary_))
        {
            if (outError)
            {
                *outError = "Failed to initialize renderer.";
            }
            renderContext_.reset();
            renderer_.reset();
            return false;
        }

        return true;
    }

    bool EngineContext::ResizeRenderer(uint32_t width, uint32_t height)
    {
        if (!renderContext_ || !renderer_)
        {
            return false;
        }

        const bool resized = renderContext_->Resize(width, height);
        if (resized)
        {
            renderer_->OnResize(width, height);
            return true;
        }

        LOG_WARN("EngineContext", "ResizeRenderer",
            std::string("Resize failed; renderer state preserved") +
            " (requested " + std::to_string(width) + "x" + std::to_string(height) + ")");
        return false;
    }

    void EngineContext::SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
    {
        if (renderContext_)
        {
            renderContext_->SetViewport(x, y, width, height);
        }
    }

    bool EngineContext::BeginFrame(const float clearColor[4])
    {
        return renderContext_ && renderContext_->BeginFrame(clearColor);
    }

    void EngineContext::EndFrame()
    {
        if (renderContext_)
        {
            renderContext_->EndFrame();
        }
    }

    renderer::IRenderContext& EngineContext::RenderContext()
    {
        return *renderContext_;
    }

    const renderer::IRenderContext& EngineContext::RenderContext() const
    {
        return *renderContext_;
    }

    renderer::IRenderer& EngineContext::Renderer()
    {
        return *renderer_;
    }

    const renderer::IRenderer& EngineContext::Renderer() const
    {
        return *renderer_;
    }
}

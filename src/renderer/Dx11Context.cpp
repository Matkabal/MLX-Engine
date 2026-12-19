#include "renderer/Dx11Context.h"
#include "core/Logger.h"

namespace
{
    std::string FormatViewport(const D3D11_VIEWPORT& vp)
    {
        return "(" + std::to_string(static_cast<int>(vp.TopLeftX)) + "," +
               std::to_string(static_cast<int>(vp.TopLeftY)) + "," +
               std::to_string(static_cast<int>(vp.Width)) + "x" +
               std::to_string(static_cast<int>(vp.Height)) + ")";
    }
}

namespace renderer
{
    bool Dx11Context::Initialize(HWND hwnd, uint32_t width, uint32_t height)
    {
        LOG_METHOD("Dx11Context", "Initialize");
        hwnd_ = hwnd;
        width_ = width;
        height_ = height;
        viewportX_ = 0;
        viewportY_ = 0;
        viewportWidth_ = width_;
        viewportHeight_ = height_;

        DXGI_SWAP_CHAIN_DESC scd{};
        scd.BufferDesc.Width = width_;
        scd.BufferDesc.Height = height_;
        scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        scd.BufferDesc.RefreshRate.Numerator = 60;
        scd.BufferDesc.RefreshRate.Denominator = 1;
        scd.SampleDesc.Count = 1;
        scd.SampleDesc.Quality = 0;
        scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scd.BufferCount = 2;
        scd.OutputWindow = hwnd;
        scd.Windowed = TRUE;
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        UINT createFlags = 0;
#if defined(_DEBUG)
        createFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

        D3D_FEATURE_LEVEL featureLevels[] = {D3D_FEATURE_LEVEL_11_0};
        D3D_FEATURE_LEVEL chosenLevel{};

        const HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            createFlags,
            featureLevels,
            ARRAYSIZE(featureLevels),
            D3D11_SDK_VERSION,
            &scd,
            swapChain_.GetAddressOf(),
            device_.GetAddressOf(),
            &chosenLevel,
            deviceContext_.GetAddressOf());
        if (FAILED(hr))
        {
            const std::string msg = std::string("Failed to create D3D11 device and swap chain (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")";
            LOG_ERROR("Dx11Context", "Initialize", msg);
            MessageBoxA(nullptr, msg.c_str(), "DX11 Context Error", MB_ICONERROR | MB_OK);
            return false;
        }

        if (!CreateBackBufferView())
        {
            LOG_ERROR("Dx11Context", "Initialize", "Failed to create back buffer view");
            return false;
        }

        if (!CreateDepthStencilResources())
        {
            LOG_ERROR("Dx11Context", "Initialize", "Failed to create depth stencil resources");
            return false;
        }

        UpdateViewport();
        return true;
    }

    bool Dx11Context::Resize(uint32_t width, uint32_t height)
    {
        LOG_METHOD("Dx11Context", "Resize");
        if (width == 0 || height == 0)
        {
            LOG_WARN("Dx11Context", "Resize", "Zero width/height rejected; preserving existing state");
            return false;
        }

        if (!swapChain_)
        {
            LOG_ERROR("Dx11Context", "Resize", "Swap chain not initialized");
            return false;
        }

        // Store requested size; will rollback on failure
        const uint32_t prevWidth = width_;
        const uint32_t prevHeight = height_;
        width_ = width;
        height_ = height;
        viewportWidth_ = width_;
        viewportHeight_ = height_;

        deviceContext_->OMSetRenderTargets(0, nullptr, nullptr);
        rtv_.Reset();
        dsv_.Reset();
        depthTexture_.Reset();

        const HRESULT hr = swapChain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "Resize", 
                std::string("Failed to resize swap chain buffers (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            // Rollback to previous size
            width_ = prevWidth;
            height_ = prevHeight;
            viewportWidth_ = width_;
            viewportHeight_ = height_;
            return false;
        }

        CreateBackBufferView();
        CreateDepthStencilResources();
        UpdateViewport();
        return true;
    }

    void Dx11Context::SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
    {
        viewportX_ = x;
        viewportY_ = y;
        viewportWidth_ = width;
        viewportHeight_ = height;
        UpdateViewport();

        // One-shot diagnostic: the scalar getters are always fresh and hid the
        // stale viewport_ struct bug; pin the struct actually applied on the
        // first editor call so log forensics can verify it per build.
        static bool firstApplyLogged = false;
        if (!firstApplyLogged)
        {
            firstApplyLogged = true;
            LOG_INFO("Dx11Context", "SetViewport",
                "diagnostic: first applied viewport struct=" + FormatViewport(viewport_));
        }

        // Apply immediately: the render target is already bound by BeginFrame,
        // so callers mid-frame get the new viewport in the current frame
        // instead of waiting for the next BeginFrame. Cheap: RSSetViewports is
        // a constant-time state set.
        if (deviceContext_)
        {
            deviceContext_->RSSetViewports(1, &viewport_);
        }
    }

    bool Dx11Context::BeginFrame(const float clearColor[4])
    {
        if (!rtv_ || !deviceContext_)
        {
            LOG_ERROR("Dx11Context", "BeginFrame", "Render context not initialized");
            return false;
        }

        deviceContext_->OMSetRenderTargets(1, rtv_.GetAddressOf(), dsv_.Get());
        deviceContext_->ClearRenderTargetView(rtv_.Get(), clearColor);
        if (dsv_)
        {
            deviceContext_->ClearDepthStencilView(dsv_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        }
        deviceContext_->RSSetViewports(1, &viewport_);
        return true;
    }

    void Dx11Context::EndFrame()
    {
        if (swapChain_)
        {
            const HRESULT hr = swapChain_->Present(1, 0);
            if (FAILED(hr))
            {
                // Present failures (e.g., device lost) are logged but don't crash the loop
                // Caller can detect via subsequent BeginFrame failures and shut down gracefully
                LOG_ERROR("Dx11Context", "EndFrame",
                    std::string("Present failed (HRESULT 0x") +
                    ([](HRESULT code) {
                        char buf[16];
                        snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                        return std::string(buf);
                    })(hr) + ") - device may be lost");
            }
        }
    }

    bool Dx11Context::CreateBackBufferView()
    {
        LOG_METHOD("Dx11Context", "CreateBackBufferView");
        Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT hr = swapChain_->GetBuffer(
            0,
            __uuidof(ID3D11Texture2D),
            reinterpret_cast<void**>(backBuffer.GetAddressOf()));
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateBackBufferView",
                std::string("Failed to get back buffer (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }

        hr = device_->CreateRenderTargetView(backBuffer.Get(), nullptr, rtv_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateBackBufferView",
                std::string("Failed to create render target view (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }
        return true;
    }

    bool Dx11Context::CreateDepthStencilResources()
    {
        LOG_METHOD("Dx11Context", "CreateDepthStencilResources");
        if (!device_ || width_ == 0 || height_ == 0)
        {
            return false;
        }

        D3D11_TEXTURE2D_DESC depthDesc{};
        depthDesc.Width = width_;
        depthDesc.Height = height_;
        depthDesc.MipLevels = 1;
        depthDesc.ArraySize = 1;
        depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

        HRESULT hr = device_->CreateTexture2D(&depthDesc, nullptr, depthTexture_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateDepthStencilResources",
                std::string("Failed to create depth texture (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }

        hr = device_->CreateDepthStencilView(depthTexture_.Get(), nullptr, dsv_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateDepthStencilResources",
                std::string("Failed to create depth stencil view (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }
        return true;
    }

    void Dx11Context::UpdateViewport()
    {
        // Always refresh the struct from the scalar members. The throttle below
        // gates ONLY the log line: it previously sat before this update, leaving
        // viewport_ at its zero-initialised value for the first ~100 calls, so
        // RSSetViewports received a zero-sized viewport and nothing rasterised
        // into the Scene view (ImGui panels stayed visible because the DX11
        // backend sets its own full-window viewport for UI drawing).
        viewport_.TopLeftX = static_cast<float>(viewportX_);
        viewport_.TopLeftY = static_cast<float>(viewportY_);
        viewport_.Width = static_cast<float>(viewportWidth_);
        viewport_.Height = static_cast<float>(viewportHeight_);
        viewport_.MinDepth = 0.0f;
        viewport_.MaxDepth = 1.0f;

        // Throttle log: only log every 100th call to reduce spam
        static int updateCount = 0;
        if (++updateCount % 100 != 0) return;

        LOG_INFO("Dx11Context", "UpdateViewport",
            "called #" + std::to_string(updateCount) +
            " viewport=" + FormatViewport(viewport_));
    }

    void Dx11Context::ThrowIfFailed(HRESULT hr, const char* message)
    {
        LOG_METHOD("Dx11Context", "ThrowIfFailed");
        if (FAILED(hr))
        {
            const std::string msg = std::string(message) + " (HRESULT 0x" +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")";
            LOG_ERROR("Dx11Context", "ThrowIfFailed", msg);
            MessageBoxA(nullptr, msg.c_str(), "DX11 Context Error", MB_ICONERROR | MB_OK);
        }
    }

    bool Dx11Context::CreateSceneRenderTarget(uint32_t width, uint32_t height)
    {
        if (!device_ || width == 0 || height == 0)
        {
            return false;
        }

        LOG_METHOD("Dx11Context", "CreateSceneRenderTarget");
        LOG_INFO("Dx11Context", "CreateSceneRenderTarget",
            "Creating offscreen render target: " + std::to_string(width) + "x" + std::to_string(height));

        DestroySceneResources();
        if (!CreateSceneResources(width, height))
        {
            LOG_ERROR("Dx11Context", "CreateSceneRenderTarget", "Failed to create scene resources");
            return false;
        }
        return true;
    }

    void Dx11Context::ResizeSceneRenderTarget(uint32_t width, uint32_t height)
    {
        if (!device_ || width == 0 || height == 0)
        {
            return;
        }

        if (width == sceneTextureWidth_ && height == sceneTextureHeight_)
        {
            return;  // No change needed
        }

        LOG_METHOD("Dx11Context", "ResizeSceneRenderTarget");
        LOG_INFO("Dx11Context", "ResizeSceneRenderTarget",
            "Resizing from " + std::to_string(sceneTextureWidth_) + "x" + std::to_string(sceneTextureHeight_) +
            " to " + std::to_string(width) + "x" + std::to_string(height));

        // Unbind any current usage
        deviceContext_->OMSetRenderTargets(0, nullptr, nullptr);
        DestroySceneResources();
        if (!CreateSceneResources(width, height))
        {
            LOG_ERROR("Dx11Context", "ResizeSceneRenderTarget", "Failed to recreate scene resources after resize");
            // Keep current dimensions (destroyed); caller can retry or use fallback
        }
    }

    void Dx11Context::BeginSceneRender(const float clearColor[4])
    {
        if (!sceneRenderTargetView_ || !sceneDepthStencilView_)
        {
            LOG_ERROR("Dx11Context", "BeginSceneRender", "Scene render target not created");
            return;
        }

        // Bind the offscreen render target and depth stencil
        deviceContext_->OMSetRenderTargets(1, sceneRenderTargetView_.GetAddressOf(), sceneDepthStencilView_.Get());
        
        // Clear to the specified color
        deviceContext_->ClearRenderTargetView(sceneRenderTargetView_.Get(), clearColor);
        deviceContext_->ClearDepthStencilView(sceneDepthStencilView_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

        // Set viewport to full scene texture size
        D3D11_VIEWPORT vp{};
        vp.TopLeftX = 0.0f;
        vp.TopLeftY = 0.0f;
        vp.Width = static_cast<float>(sceneTextureWidth_);
        vp.Height = static_cast<float>(sceneTextureHeight_);
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        deviceContext_->RSSetViewports(1, &vp);
    }

    void Dx11Context::EndSceneRender()
    {
        // Rebind the backbuffer RTV so ImGui can draw to it.
        // The ImGui DX11 backend does not rebind the RTV itself; it expects
        // the render target to already be bound when RenderDrawData is called.
        if (rtv_)
        {
            deviceContext_->OMSetRenderTargets(1, rtv_.GetAddressOf(), dsv_.Get());
        }
        else
        {
            // Fallback: unbind if backbuffer RTV is not available
            deviceContext_->OMSetRenderTargets(0, nullptr, nullptr);
        }
    }

    bool Dx11Context::CreateSceneResources(uint32_t width, uint32_t height)
    {
        if (!device_ || width == 0 || height == 0)
        {
            return false;
        }

        // Create color texture (SRV for ImGui sampling)
        D3D11_TEXTURE2D_DESC colorDesc{};
        colorDesc.Width = width;
        colorDesc.Height = height;
        colorDesc.MipLevels = 1;
        colorDesc.ArraySize = 1;
        colorDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        colorDesc.SampleDesc.Count = 1;
        colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

        HRESULT hr = device_->CreateTexture2D(&colorDesc, nullptr, sceneTexture_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateSceneResources",
                std::string("Failed to create scene color texture (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }

        hr = device_->CreateRenderTargetView(sceneTexture_.Get(), nullptr, sceneRenderTargetView_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateSceneResources",
                std::string("Failed to create scene render target view (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }

        hr = device_->CreateShaderResourceView(sceneTexture_.Get(), nullptr, sceneTextureSRV_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateSceneResources",
                std::string("Failed to create scene texture SRV (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }

        // Create depth stencil texture and view
        D3D11_TEXTURE2D_DESC depthDesc{};
        depthDesc.Width = width;
        depthDesc.Height = height;
        depthDesc.MipLevels = 1;
        depthDesc.ArraySize = 1;
        depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

        hr = device_->CreateTexture2D(&depthDesc, nullptr, sceneDepthStencil_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateSceneResources",
                std::string("Failed to create scene depth stencil texture (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }

        hr = device_->CreateDepthStencilView(sceneDepthStencil_.Get(), nullptr, sceneDepthStencilView_.GetAddressOf());
        if (FAILED(hr))
        {
            LOG_ERROR("Dx11Context", "CreateSceneResources",
                std::string("Failed to create scene depth stencil view (HRESULT 0x") +
                ([](HRESULT code) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned long>(code));
                    return std::string(buf);
                })(hr) + ")");
            return false;
        }

        sceneTextureWidth_ = width;
        sceneTextureHeight_ = height;

        LOG_INFO("Dx11Context", "CreateSceneResources",
            "Created scene render target: " + std::to_string(width) + "x" + std::to_string(height));
        return true;
    }

    void Dx11Context::DestroySceneResources()
    {
        sceneTexture_.Reset();
        sceneRenderTargetView_.Reset();
        sceneTextureSRV_.Reset();
        sceneDepthStencil_.Reset();
        sceneDepthStencilView_.Reset();
        sceneTextureWidth_ = 0;
        sceneTextureHeight_ = 0;
    }
}

#pragma once

#include <cstdint>

#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>
#include <wrl/client.h>

#include "renderer/IRenderContext.h"

namespace renderer
{
    class Dx11Context final : public IRenderContext
    {
    public:
        bool Initialize(HWND hwnd, uint32_t width, uint32_t height) override;
        void Resize(uint32_t width, uint32_t height) override;
        void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override;
        bool BeginFrame(const float clearColor[4]) override;
        void EndFrame() override;
        RenderBackendType GetBackendType() const override { return RenderBackendType::DirectX11; }
        void* GetNativeDevice() const override { return device_.Get(); }
        void* GetNativeImmediateContext() const override { return deviceContext_.Get(); }
        HWND GetWindowHandle() const override { return hwnd_; }

        ID3D11Device* GetDevice() const { return device_.Get(); }
        ID3D11DeviceContext* GetDeviceContext() const { return deviceContext_.Get(); }

    private:
        void CreateBackBufferView();
        void CreateDepthStencilResources();
        void UpdateViewport();
        static void ThrowIfFailed(HRESULT hr, const char* message);

    private:
        HWND hwnd_ = nullptr;
        uint32_t width_ = 0;
        uint32_t height_ = 0;
        uint32_t viewportX_ = 0;
        uint32_t viewportY_ = 0;
        uint32_t viewportWidth_ = 0;
        uint32_t viewportHeight_ = 0;
        Microsoft::WRL::ComPtr<ID3D11Device> device_;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> deviceContext_;
        Microsoft::WRL::ComPtr<IDXGISwapChain> swapChain_;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv_;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> depthTexture_;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv_;
        D3D11_VIEWPORT viewport_{};
    };
}

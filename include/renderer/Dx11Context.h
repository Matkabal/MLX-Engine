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
        bool Resize(uint32_t width, uint32_t height) override;
        void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override;
        bool BeginFrame(const float clearColor[4]) override;
        void EndFrame() override;
        RenderBackendType GetBackendType() const override { return RenderBackendType::DirectX11; }
        void* GetNativeDevice() const override { return device_.Get(); }
        void* GetNativeImmediateContext() const override { return deviceContext_.Get(); }
        HWND GetWindowHandle() const override { return hwnd_; }

        ID3D11Device* GetDevice() const { return device_.Get(); }
        ID3D11DeviceContext* GetDeviceContext() const { return deviceContext_.Get(); }
        ID3D11RenderTargetView* GetRenderTargetView() const { return sceneRenderTargetView_.Get(); }
        ID3D11ShaderResourceView* GetSceneTextureSRV() const { return sceneTextureSRV_.Get(); }
        uint32_t GetSceneTextureWidth() const { return sceneTextureWidth_; }
        uint32_t GetSceneTextureHeight() const { return sceneTextureHeight_; }
        uint32_t GetViewportX() const { return viewportX_; }
        uint32_t GetViewportY() const { return viewportY_; }
        uint32_t GetViewportWidth() const { return viewportWidth_; }
        uint32_t GetViewportHeight() const { return viewportHeight_; }

        // Scene render target management for ImGui::Image display
        bool CreateSceneRenderTarget(uint32_t width, uint32_t height);
        bool ResizeSceneRenderTarget(uint32_t width, uint32_t height);
        void BeginSceneRender(const float clearColor[4]);
        void EndSceneRender();

    private:
        bool CreateBackBufferView();
        bool CreateDepthStencilResources();
        void UpdateViewport();
        bool CreateSceneResources(uint32_t width, uint32_t height);
        void DestroySceneResources();
        // T8-11: logs the HRESULT with operation context; additionally queries
        // GetDeviceRemovedReason() when the device itself may be lost, so
        // device-removal failures are distinguished from ordinary HRESULTs
        // (REQ-005). No automatic recovery is attempted.
        void ReportDeviceFailure(HRESULT hr, const char* operation);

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

        // Offscreen scene render target
        Microsoft::WRL::ComPtr<ID3D11Texture2D> sceneTexture_;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> sceneRenderTargetView_;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> sceneTextureSRV_;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> sceneDepthStencil_;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> sceneDepthStencilView_;
        uint32_t sceneTextureWidth_ = 0;
        uint32_t sceneTextureHeight_ = 0;
    };
}

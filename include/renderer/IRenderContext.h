#pragma once

#include <cstdint>

#include <windows.h>

namespace renderer
{
    enum class RenderBackendType
    {
        DirectX11,
    };

    class IRenderContext
    {
    public:
        virtual ~IRenderContext() = default;

        virtual bool Initialize(HWND hwnd, uint32_t width, uint32_t height) = 0;
        virtual bool Resize(uint32_t width, uint32_t height) = 0;
        virtual void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) = 0;
        virtual bool BeginFrame(const float clearColor[4]) = 0;
        virtual void EndFrame() = 0;

        virtual RenderBackendType GetBackendType() const = 0;
        virtual void* GetNativeDevice() const = 0;
        virtual void* GetNativeImmediateContext() const = 0;
        virtual HWND GetWindowHandle() const = 0;
    };
}

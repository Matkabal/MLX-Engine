#include "engine/core/Application.h"

#include <windows.h>

namespace core
{
    bool Application::Initialize(HINSTANCE instance)
    {
        instance_ = instance;
        return OnInitialize();
    }

    int Application::Run()
    {
        lastTickMs_ = GetTickCount64();
        while (window_.PumpMessages())
        {
            const uint64_t nowMs = GetTickCount64();
            float dtSeconds = static_cast<float>(nowMs - lastTickMs_) * 0.001f;
            if (dtSeconds <= 0.0f || dtSeconds > 0.2f)
            {
                dtSeconds = 1.0f / 60.0f;
            }
            lastTickMs_ = nowMs;
            OnFrame(dtSeconds);
        }

        OnShutdown();
        return 0;
    }

    void Application::OnResize(uint32_t width, uint32_t height)
    {
        width_ = width;
        height_ = height;
        OnWindowResized(width, height);
    }

    void Application::OnCloseRequested()
    {
    }

    void Application::OnMouseMove(int32_t x, int32_t y)
    {
        OnMouseMoved(x, y);
    }

    void Application::OnMouseButton(bool leftDown)
    {
        OnMouseButtonChanged(leftDown);
    }

    void Application::OnMouseWheel(float delta)
    {
        OnMouseWheelDelta(delta);
    }

    void Application::OnBackToStartRequested()
    {
        OnReturnToProjectBrowser();
    }

    void Application::OnCommand(int id, int code)
    {
        OnWindowCommand(id, code);
    }

    void Application::OnNotify(const NMHDR* hdr)
    {
        OnWindowNotify(hdr);
    }

    bool Application::CreateMainWindow(const WindowConfig& config)
    {
        if (!window_.Create(instance_, config, this))
        {
            return false;
        }

        window_.Show(SW_SHOW);
        width_ = window_.GetWidth();
        height_ = window_.GetHeight();
        return true;
    }

    void Application::OnWindowResized(uint32_t width, uint32_t height)
    {
        (void)width;
        (void)height;
    }

    void Application::OnMouseMoved(int32_t x, int32_t y)
    {
        (void)x;
        (void)y;
    }

    void Application::OnMouseButtonChanged(bool leftDown)
    {
        (void)leftDown;
    }

    void Application::OnMouseWheelDelta(float delta)
    {
        (void)delta;
    }

    void Application::OnReturnToProjectBrowser()
    {
    }

    void Application::OnWindowCommand(int id, int code)
    {
        (void)id;
        (void)code;
    }

    void Application::OnWindowNotify(const NMHDR* hdr)
    {
        (void)hdr;
    }
}

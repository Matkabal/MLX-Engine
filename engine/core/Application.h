#pragma once

#include <windows.h>

#include <cstdint>

#include "core/Window.h"

namespace core
{
    class Application : public WindowEvents
    {
    public:
        virtual ~Application() = default;

        bool Initialize(HINSTANCE instance);
        int Run();

        void OnResize(uint32_t width, uint32_t height) override;
        void OnCloseRequested() override;
        void OnMouseMove(int32_t x, int32_t y) override;
        void OnMouseButton(bool leftDown) override;
        void OnMouseWheel(float delta) override;
        void OnBackToStartRequested() override;
        void OnCommand(int id, int code) override;
        void OnNotify(const NMHDR* hdr) override;

    protected:
        bool CreateMainWindow(const WindowConfig& config);

        virtual bool OnInitialize() = 0;
        virtual void OnFrame(float dtSeconds) = 0;
        virtual void OnShutdown() {}

        virtual void OnWindowResized(uint32_t width, uint32_t height);
        virtual void OnMouseMoved(int32_t x, int32_t y);
        virtual void OnMouseButtonChanged(bool leftDown);
        virtual void OnMouseWheelDelta(float delta);
        virtual void OnReturnToProjectBrowser();
        virtual void OnWindowCommand(int id, int code);
        virtual void OnWindowNotify(const NMHDR* hdr);

        core::Window& MainWindow() { return window_; }
        const core::Window& MainWindow() const { return window_; }
        HINSTANCE Instance() const { return instance_; }
        uint32_t Width() const { return width_; }
        uint32_t Height() const { return height_; }

    private:
        HINSTANCE instance_ = nullptr;
        core::Window window_{};
        uint32_t width_ = 0;
        uint32_t height_ = 0;
        uint64_t lastTickMs_ = 0;
    };
}

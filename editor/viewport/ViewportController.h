#pragma once

#include <cstdint>

namespace editor
{
    class ViewportController
    {
    public:
        void ResizeWindow(uint32_t width, uint32_t height);
        void SetReservedPanelHeight(uint32_t height) { reservedPanelHeight_ = height; }

        uint32_t WindowWidth() const { return windowWidth_; }
        uint32_t WindowHeight() const { return windowHeight_; }
        uint32_t ViewportHeight() const;

    private:
        uint32_t windowWidth_ = 1280;
        uint32_t windowHeight_ = 720;
        uint32_t reservedPanelHeight_ = 260;
    };
}

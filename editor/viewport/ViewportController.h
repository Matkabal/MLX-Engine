#pragma once

#include <cstdint>

namespace editor
{
    class ViewportController
    {
    public:
        void ResizeWindow(uint32_t width, uint32_t height);

        uint32_t WindowWidth() const { return windowWidth_; }
        uint32_t WindowHeight() const { return windowHeight_; }

    private:
        uint32_t windowWidth_ = 1280;
        uint32_t windowHeight_ = 720;
    };
}

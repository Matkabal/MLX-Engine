#include "editor/viewport/ViewportController.h"

namespace editor
{
    void ViewportController::ResizeWindow(uint32_t width, uint32_t height)
    {
        windowWidth_ = width;
        windowHeight_ = height;
    }
}

#include "editor/viewport/ViewportController.h"

namespace editor
{
    void ViewportController::ResizeWindow(uint32_t width, uint32_t height)
    {
        windowWidth_ = width;
        windowHeight_ = height;
    }

    uint32_t ViewportController::ViewportHeight() const
    {
        if (windowHeight_ <= reservedPanelHeight_ + 8)
        {
            return windowHeight_ > 40 ? windowHeight_ - 40 : windowHeight_;
        }

        return windowHeight_ - reservedPanelHeight_;
    }
}

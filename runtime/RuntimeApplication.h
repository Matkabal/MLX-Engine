#pragma once

#include "engine/core/Application.h"
#include "engine/core/EngineContext.h"
#include "engine/scene/SceneManager.h"
#include "scene/SceneRenderer.h"
#include "math/camera.h"

namespace runtime
{
    class RuntimeApplication final : public core::Application
    {
    protected:
        bool OnInitialize() override;
        void OnFrame(float dtSeconds) override;
        void OnWindowResized(uint32_t width, uint32_t height) override;

    private:
        void UpdateCamera();

    private:
        core::EngineContext engineContext_{};
        scene::SceneManager sceneManager_{};
        scene::SceneRenderer sceneRenderer_{};
        math::Camera camera_{};
    };
}

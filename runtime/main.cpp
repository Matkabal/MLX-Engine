#include <windows.h>

#include <string>

#include "assets/AssetManager.h"
#include "assets/MaterialLibrary.h"
#include "core/Window.h"
#include "math/camera.h"
#include "renderer/Dx11Context.h"
#include "renderer/Dx11Renderer.h"
#include "scene/Scene.h"
#include "scene/SceneRenderer.h"

namespace
{
    class RuntimeApp final : public core::WindowEvents
    {
    public:
        bool Initialize(HINSTANCE instance)
        {
            core::WindowConfig config{};
            config.title = L"Runtime App";
            config.width = width_;
            config.height = height_;

            if (!window_.Create(instance, config, this))
            {
                return false;
            }

            window_.Show(SW_SHOW);
            width_ = window_.GetWidth();
            height_ = window_.GetHeight();

            if (!context_.Initialize(window_.GetHandle(), width_, height_))
            {
                return false;
            }

            std::string materialWarn;
            materialLibrary_.LoadFromFile("assets/materials/materials.json", &materialWarn);
            if (!renderer_.Initialize(context_, assetManager_, materialLibrary_))
            {
                return false;
            }

            scene_.CreateMeshObject("triangle.gltf", -1, -1, math::Transform{}, "triangle");
            UpdateCamera();
            return true;
        }

        int Run()
        {
            while (window_.PumpMessages())
            {
                Render();
            }
            return 0;
        }

        void OnResize(uint32_t width, uint32_t height) override
        {
            width_ = width;
            height_ = height;
            context_.Resize(width_, height_);
            context_.SetViewport(0, 0, width_, height_);
            renderer_.OnResize(width_, height_);
            UpdateCamera();
        }

        void OnCloseRequested() override {}
        void OnMouseMove(int32_t, int32_t) override {}
        void OnMouseButton(bool) override {}
        void OnBackToStartRequested() override {}

    private:
        void UpdateCamera()
        {
            camera_.SetPosition(math::Vec3{0.0f, 0.0f, -3.0f});
            camera_.SetTarget(math::Vec3{0.0f, 0.0f, 0.0f});
            camera_.SetAspect((height_ > 0) ? (static_cast<float>(width_) / static_cast<float>(height_)) : (16.0f / 9.0f));
            renderer_.SetCameraMatrices(camera_.GetView(), camera_.GetProjection());
        }

        void Render()
        {
            const float clearColor[4] = {0.02f, 0.02f, 0.03f, 1.0f};
            if (!context_.BeginFrame(clearColor))
            {
                return;
            }

            sceneRenderer_.Render(scene_, context_, renderer_);
            context_.EndFrame();
        }

    private:
        uint32_t width_ = 1280;
        uint32_t height_ = 720;
        core::Window window_{};
        renderer::Dx11Context context_{};
        renderer::Dx11Renderer renderer_{};
        assets::AssetManager assetManager_{};
        assets::MaterialLibrary materialLibrary_{};
        scene::Scene scene_{};
        scene::SceneRenderer sceneRenderer_{};
        math::Camera camera_{};
    };
}

int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int)
{
    RuntimeApp app{};
    if (!app.Initialize(hInstance))
    {
        return -1;
    }
    return app.Run();
}

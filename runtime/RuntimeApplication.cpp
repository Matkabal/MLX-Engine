#include "runtime/RuntimeApplication.h"

namespace runtime
{
    bool RuntimeApplication::OnInitialize()
    {
        core::WindowConfig config{};
        config.title = L"MLX Runtime";
        config.width = 1280;
        config.height = 720;

        if (!CreateMainWindow(config))
        {
            return false;
        }

        std::string materialWarn;
        engineContext_.LoadMaterialLibrary("assets/materials/materials.json", &materialWarn);

        std::string rendererError;
        if (!engineContext_.InitializeRenderer(MainWindow().GetHandle(), Width(), Height(), &rendererError))
        {
            return false;
        }

        sceneManager_.EnsureFallbackScene();
        UpdateCamera();
        return true;
    }

    void RuntimeApplication::OnFrame(float dtSeconds)
    {
        (void)dtSeconds;
        const float clearColor[4] = {0.02f, 0.02f, 0.03f, 1.0f};
        if (!engineContext_.BeginFrame(clearColor))
        {
            return;
        }

        sceneRenderer_.Render(sceneManager_.MutableScene(), engineContext_.RenderContext(), engineContext_.Renderer());
        engineContext_.EndFrame();
    }

    void RuntimeApplication::OnWindowResized(uint32_t width, uint32_t height)
    {
        // T8-11: only update viewport if resize succeeded; otherwise keep
        // the last valid configuration.
        if (engineContext_.ResizeRenderer(width, height))
        {
            engineContext_.SetViewport(0, 0, width, height);
            UpdateCamera();
        }
    }

    void RuntimeApplication::UpdateCamera()
    {
        camera_.SetPosition(math::Vec3{0.0f, 0.0f, -3.0f});
        camera_.SetTarget(math::Vec3{0.0f, 0.0f, 0.0f});
        camera_.SetAspect((Height() > 0) ? (static_cast<float>(Width()) / static_cast<float>(Height())) : (16.0f / 9.0f));
        engineContext_.Renderer().SetCameraMatrices(camera_.GetView(), camera_.GetProjection());
    }
}

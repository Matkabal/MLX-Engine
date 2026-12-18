#include "editor/core/EditorApplication.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <limits>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/AssetRegistry.h"
#include "assets/SceneRepository.h"
#include "camera/CameraComponent.h"
#include "core/Logger.h"
#include "core/Paths.h"
#include "core/Window.h"
#include "editor/ImGuiSupport.h"
#include "editor/ProjectBrowserWindow.h"
#include "renderer/Dx11Context.h"
#include "scene/components/CameraComponent.h"
#include "scene/components/LightComponent.h"
#include "scene/components/MeshRendererComponent.h"
#include "scene/components/NameComponent.h"
#include "scene/components/TransformComponent.h"

#if DX11_WITH_IMGUI
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
// The backend header intentionally does not export this declaration (it is
// wrapped in '#if 0' to avoid dragging <windows.h> into it); forward-declare
// here as documented by imgui_impl_win32.h.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

namespace
{
    constexpr float kSceneSaveIntervalSeconds = 1.0f;

    std::wstring ToWide(const std::string& text)
    {
        if (text.empty())
        {
            return L"";
        }
        const int count = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
        std::wstring out(static_cast<size_t>(count), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), count);
        if (!out.empty() && out.back() == L'\0')
        {
            out.pop_back();
        }
        return out;
    }
}

namespace editor
{
    bool EditorApplication::Initialize(HINSTANCE hInstance, const std::string* projectPath)
    {
        if (projectPath)
        {
            initialProjectPath_ = *projectPath;
        }
        return core::Application::Initialize(hInstance);
    }

    bool EditorApplication::OnInitialize()
    {
        instance_ = Instance();
        // Build marker: grep "build marker" in log/engine.log to identify which
        // exe is actually running. Stale desktop exes produced mixed, confusing
        // logs; an absent marker means an older build is running.
        LOG_INFO("EditorApplication", "OnInitialize", "build marker: 2026-12-18.v11 T7-verification-complete");
        LOG_DEBUG("EditorApplication", "OnInitialize", "start");

        if (!SelectProjectAndLoadScene())
        {
            LOG_DEBUG("EditorApplication", "OnInitialize", "project selection aborted");
            return false;
        }

        core::WindowConfig config{};
        config.title = L"MLX Editor";
        config.width = viewport_.WindowWidth();
        config.height = viewport_.WindowHeight();

        if (!CreateMainWindow(config))
        {
            MessageBoxA(nullptr, "Failed to create Win32 window.", "MLX Editor Error", MB_ICONERROR | MB_OK);
            return false;
        }

        viewport_.ResizeWindow(Width(), Height());

        std::string rendererError;
        LOG_DEBUG("EditorApplication", "OnInitialize", "creating renderer");
        if (!engineContext_.InitializeRenderer(MainWindow().GetHandle(), Width(), Height(), &rendererError))
        {
            MessageBoxA(nullptr, rendererError.c_str(), "Renderer Error", MB_ICONERROR | MB_OK);
            return false;
        }

        LOG_DEBUG("EditorApplication", "OnInitialize", "initializing editor UI");
        if (!editorUi_.Initialize(MainWindow(), engineContext_.RenderContext()))
        {
            MessageBoxA(nullptr, "Failed to initialize editor UI.", "Editor Error", MB_ICONERROR | MB_OK);
            return false;
        }

        // Scene hub — the project browser is reachable in-editor via File →
        // Switch Project (ImGui modal); the modal is opened on demand below.
        editorUi_.SetCommandHandler([this](EditorCommand command) { HandleEditorCommand(command); });

        // T8-07: Wire Inspector dirty callback to mark scene as dirty when
        // any component is modified via Inspector UI (position, rotation,
        // scale, camera, light, mesh, material, name, or component add/remove).
        editorUi_.GetInspectorPanel().SetDirtyCallback([this]() {
            sceneDirty_ = true;
        });

        // Project panel callbacks.
        {
            ProjectPanelCallbacks callbacks;
            callbacks.scanAssets = [this]() -> std::vector<std::string> {
                assetFileNames_.clear();
                assets::AssetRegistry registry;
                std::string err;
                registry.ScanGltf(core::Paths::ResolveDataPath("assets/models"), &err);
                for (const std::string& p : registry.GetAssetPaths())
                {
                    assetFileNames_.push_back(std::filesystem::path(p).filename().string());
                }
                if (!assetFileNames_.empty() && placementAsset_.empty())
                {
                    placementAsset_ = assetFileNames_[0];
                }
                return assetFileNames_;
            };

            callbacks.onAssetSelected = [this](const std::string& assetPath) {
                placementAsset_ = assetPath;
            };

            callbacks.onOpenProject = [this]() {
                editorUi_.SetSwitchProjectModalOpen(true);
                RefreshProjectList();
            };

            editorUi_.SetProjectPanelCallbacks(callbacks);
        }

        // Create offscreen scene render target for ImGui::Image display
        if (engineContext_.RenderContext().GetBackendType() == renderer::RenderBackendType::DirectX11)
        {
            auto* dx11Context = static_cast<renderer::Dx11Context*>(&engineContext_.RenderContext());
            dx11Context->CreateSceneRenderTarget(1280, 720);  // Initial size, will be resized in first frame
            LOG_INFO("EditorApplication", "OnInitialize", "Scene render target created");
        }

        InstallImGuiInputHook();

        uiReady_ = true;
        ApplyViewportLayout();
        LOG_DEBUG("EditorApplication", "OnInitialize", "initialization complete");
        return true;
    }

    void EditorApplication::OnFrame(float dtSeconds)
    {
        if (frameCount_ < 5)
        {
            ++frameCount_;
            LOG_DEBUG("EditorApplication", "OnFrame", "frame " + std::to_string(frameCount_));
        }

        // One-shot diagnostic: prove what the loop feeds to the renderer.
        static bool sceneDiagLogged = false;
        if (!sceneDiagLogged)
        {
            sceneDiagLogged = true;
            const size_t renderCount = sceneManager_.MutableScene().BuildRenderList().size();
            LOG_INFO(
                "EditorApplication",
                "OnFrame",
                "diagnostic: renderList=" + std::to_string(renderCount));
        }

        // TEMPORARY T3 diagnostic: camera state and a sampled frame.
        static bool cameraDiagLogged = false;
        if (!cameraDiagLogged)
        {
            cameraDiagLogged = true;
            const math::Vec3& camPos = editorUi_.Camera().GetPosition();
            LOG_INFO(
                "EditorApplication",
                "OnFrame",
                "diagnostic: camera pos=(" + std::to_string(camPos.x) + "," +
                std::to_string(camPos.y) + "," + std::to_string(camPos.z) + ")");
        }
        if (frameCount_ == 2)
        {
            LOG_INFO(
                "EditorApplication",
                "OnFrame",
                "diagnostic: frame2 cameraPos=(" + std::to_string(editorUi_.Camera().GetPosition().x) + "," +
                std::to_string(editorUi_.Camera().GetPosition().y) + "," +
                std::to_string(editorUi_.Camera().GetPosition().z) + ")");
        }

        const float clearColor[4] = {0.08f, 0.09f, 0.12f, 1.0f};
        if (!engineContext_.BeginFrame(clearColor))
        {
            return;
        }

        editorUi_.BeginFrame();

        // The central dock node rect is extracted during BeginFrame; apply it
        // every frame so the DX11 viewport always matches the Scene node.
        ApplyViewportLayout();

        // Resize scene render target to match central node size
        float nodeWidth = 0.0f;
        float nodeHeight = 0.0f;
        if (editorUi_.GetCentralNodeRect(nullptr, nullptr, &nodeWidth, &nodeHeight)
            && nodeWidth > 1.0f && nodeHeight > 1.0f)
        {
            if (engineContext_.RenderContext().GetBackendType() == renderer::RenderBackendType::DirectX11)
            {
                auto* dx11Context = static_cast<renderer::Dx11Context*>(&engineContext_.RenderContext());
                dx11Context->ResizeSceneRenderTarget(static_cast<uint32_t>(nodeWidth), static_cast<uint32_t>(nodeHeight));
            }
        }

        // T4: Sync selection service from UI first (capture user clicks from Hierarchy).
        selection_.SetSelectedEntity(sceneManager_.GetScene(), editorUi_.SelectedEntity());

        // T4: Compute status bar context with fresh selection BEFORE drawing.
        // This ensures DrawStatusBar() inside editorUi_.Update() uses current state.
        {
            EditorCommandContext ctx;
            ctx.projectPath = projectManager_.ActiveProjectPath();
            ctx.scenePath = projectManager_.ActiveScenePath();
            const std::filesystem::path scenePath(ctx.scenePath);
            ctx.sceneName = scenePath.stem().string();
            ctx.sceneDirty = sceneDirty_;

            const ecs::Entity selectedEntity = selection_.SelectedEntity();
            if (selectedEntity != ecs::kInvalidEntity)
            {
                const auto* nameComponent =
                    sceneManager_.GetScene().Components().Get<scene::NameComponent>(selectedEntity);
                ctx.selectedName = nameComponent ? nameComponent->value : std::string{};
            }
            editorUi_.SetStatusBarState(ctx);
        }

        // T4: Sync UI from selection service (service may have rejected invalid entity).
        editorUi_.SetSelectedEntity(selection_.SelectedEntity());
        editorUi_.Update(sceneManager_.MutableScene(), engineContext_.Assets(), dtSeconds);

        // The Switch Project modal queues an action instead of executing it
        // (mutating state mid-frame would race the scene/renderer). Consume it
        // after the frame is drawn.
        ProcessSwitchProjectModalAction();

        // Derive camera aspect from the Scene View dock node when available.
        float aspect = 16.0f / 9.0f;
        if (nodeHeight > 1.0f)
        {
            aspect = nodeWidth / nodeHeight;
        }

        engineContext_.Renderer().SetCameraMatrices(
            editorUi_.Camera().GetView(),
            editorUi_.Camera().GetProjection(aspect));
        
        // Render scene to offscreen render target, then let ImGui display it
        if (engineContext_.RenderContext().GetBackendType() == renderer::RenderBackendType::DirectX11)
        {
            auto* dx11Context = static_cast<renderer::Dx11Context*>(&engineContext_.RenderContext());
            dx11Context->BeginSceneRender(clearColor);
        }
        
        sceneRenderer_.Render(sceneManager_.MutableScene(), engineContext_.RenderContext(), engineContext_.Renderer());
        
        if (engineContext_.RenderContext().GetBackendType() == renderer::RenderBackendType::DirectX11)
        {
            auto* dx11Context = static_cast<renderer::Dx11Context*>(&engineContext_.RenderContext());
            dx11Context->EndSceneRender();
        }
        
        editorUi_.EndFrame();
        engineContext_.EndFrame();

        sceneSaveElapsed_ += dtSeconds;
        if (sceneSaveElapsed_ >= kSceneSaveIntervalSeconds)
        {
            sceneSaveElapsed_ = 0.0f;
            SaveSceneIfChanged();
        }
    }

    void EditorApplication::HandleEditorCommand(EditorCommand command)
    {
        switch (command)
        {
            case EditorCommand::SaveScene:
            {
                // An explicit save always writes; the toast only on success.
                if (SaveSceneIfChanged(true))
                {
                    editorUi_.QueueNotification("Scene saved.", NotificationSeverity::Info);
                }
                break;
            }
            case EditorCommand::Exit:
            {
                // Destroying the window triggers WM_CLOSE -> WM_DESTROY ->
                // PostQuitMessage(0), which ends the Application::Run() loop
                // and lets OnShutdown() flush the scene.
                DestroyWindow(MainWindow().GetHandle());
                break;
            }
            case EditorCommand::DeleteSelected:
            {
                DeleteSelectedEntity();
                break;
            }
            case EditorCommand::DuplicateSelected:
            {
                const ecs::Entity source = selection_.SelectedEntity();
                if (source == ecs::kInvalidEntity)
                {
                    editorUi_.QueueNotification("Nothing selected to duplicate.", NotificationSeverity::Warning);
                    break;
                }

                scene::Scene& scene = sceneManager_.MutableScene();
                const scene::SceneObjectId duplicatedId = scene.DuplicateObject(scene.GetObjectId(source));
                const ecs::Entity duplicated = scene.FindEntity(duplicatedId);
                if (duplicated == ecs::kInvalidEntity)
                {
                    editorUi_.QueueNotification("Duplicate failed.", NotificationSeverity::Error);
                    break;
                }

                selection_.SetSelectedEntity(scene, duplicated);
                editorUi_.SetSelectedEntity(duplicated);
                sceneDirty_ = true;
                SaveSceneIfChanged();
                editorUi_.QueueNotification("Object duplicated.", NotificationSeverity::Info);
                break;
            }
            case EditorCommand::CreateEmpty:
            case EditorCommand::CreateCamera:
            case EditorCommand::CreateLight:
            {
                scene::SceneObjectType type = scene::SceneObjectType::Empty;
                std::string label;
                switch (command)
                {
                    case EditorCommand::CreateEmpty:
                        type = scene::SceneObjectType::Empty;
                        label = "Empty Object";
                        break;
                    case EditorCommand::CreateCamera:
                        type = scene::SceneObjectType::Camera;
                        label = "Camera";
                        break;
                    case EditorCommand::CreateLight:
                        type = scene::SceneObjectType::Light;
                        label = "Light";
                        break;
                    default:
                        break;
                }

                scene::Scene& scene = sceneManager_.MutableScene();
                const scene::SceneObjectId createdId = scene.CreateObject(type, label);
                const ecs::Entity created = scene.FindEntity(createdId);
                if (created == ecs::kInvalidEntity)
                {
                    editorUi_.QueueNotification(label + " creation failed.", NotificationSeverity::Error);
                    break;
                }

                selection_.SetSelectedEntity(scene, created);
                editorUi_.SetSelectedEntity(created);
                sceneDirty_ = true;
                SaveSceneIfChanged();
                editorUi_.QueueNotification(label + " created.", NotificationSeverity::Info);
                break;
            }
            case EditorCommand::CreateMeshObject:
            {
                if (placementAsset_.empty())
                {
                    editorUi_.QueueNotification("No mesh asset selected; cannot create a mesh object.", NotificationSeverity::Warning);
                    break;
                }

                scene::Scene& scene = sceneManager_.MutableScene();
                const scene::SceneObjectId createdId = sceneManager_.InstantiateMeshObject(placementAsset_, math::Transform{});
                const ecs::Entity created = scene.FindEntity(createdId);
                if (created == ecs::kInvalidEntity)
                {
                    editorUi_.QueueNotification("Mesh object creation failed.", NotificationSeverity::Error);
                    break;
                }

                selection_.SetSelectedEntity(scene, created);
                editorUi_.SetSelectedEntity(created);
                sceneDirty_ = true;
                SaveSceneIfChanged();
                editorUi_.QueueNotification("Mesh object created.", NotificationSeverity::Info);
                break;
            }
            case EditorCommand::ResetTransform:
            {
                const ecs::Entity selected = selection_.SelectedEntity();
                if (selected == ecs::kInvalidEntity)
                {
                    editorUi_.QueueNotification("Nothing selected to reset.", NotificationSeverity::Warning);
                    break;
                }

                auto* transform = sceneManager_.MutableScene().Components().Get<scene::TransformComponent>(selected);
                if (transform == nullptr)
                {
                    editorUi_.QueueNotification("Selection has no transform.", NotificationSeverity::Warning);
                    break;
                }

                // Reset only position/rotation/scale; the parent link is kept.
                transform->local = math::Transform{};
                sceneDirty_ = true;
                SaveSceneIfChanged();
                editorUi_.QueueNotification("Transform reset.", NotificationSeverity::Info);
                break;
            }
            case EditorCommand::FocusSelected:
            {
                const ecs::Entity selected = selection_.SelectedEntity();
                if (selected == ecs::kInvalidEntity)
                {
                    editorUi_.QueueNotification("Nothing selected to focus.", NotificationSeverity::Warning);
                    break;
                }

                const auto* transform =
                    sceneManager_.GetScene().Components().Get<scene::TransformComponent>(selected);
                const math::Vec3 center = transform ? transform->local.position : math::Vec3{};
                editorUi_.Camera().FocusOn(center);
                break;
            }
            case EditorCommand::ResetLayout:
            {
                // Rebuild the dock layout: drop the layout state so the next
                // frame re-creates the default dockspace arrangement.
                editorUi_.RebuildDockLayout();
                break;
            }
            case EditorCommand::About:
            {
                editorUi_.QueueNotification(
                    "MLX Editor — DirectX 11 engine study project.", NotificationSeverity::Info);
                break;
            }
            case EditorCommand::SwitchProject:
            {
                // Project management via the ImGui modal (Scene hub).
                editorUi_.SetSwitchProjectModalOpen(true);
                RefreshProjectList();
                break;
            }
            case EditorCommand::Undo:
            case EditorCommand::Redo:
            case EditorCommand::ImportAsset:
            case EditorCommand::AddComponent:
            case EditorCommand::RemoveComponent:
            default:
                // Disabled in the UI; no implementation exists for these yet.
                break;
        }
    }

    void EditorApplication::OnShutdown()
    {
        LOG_DEBUG("EditorApplication", "OnShutdown", "shutdown requested");
        SaveSceneIfChanged();
        editorUi_.Shutdown();
    }

    void EditorApplication::OnWindowResized(uint32_t width, uint32_t height)
    {
        // A minimized or otherwise zero-sized window produces degenerate
        // dock rects and an invalid swap chain. Keep the last valid layout.
        if (width == 0 || height == 0)
        {
            return;
        }

        viewport_.ResizeWindow(width, height);
        engineContext_.ResizeRenderer(width, height);
        // WM_SIZE may arrive during window creation/show, before the renderer
        // and editor UI exist (ApplyViewportLayout would dereference a null
        // renderer). Skip the layout until initialization is complete.
        if (uiReady_)
        {
            ApplyViewportLayout();
        }
    }

    void EditorApplication::OnMouseMoved(int32_t x, int32_t y)
    {
        (void)x;
        (void)y;
    }

    void EditorApplication::OnMouseButtonChanged(bool leftDown)
    {
        (void)leftDown;
    }

    void EditorApplication::OnMouseWheelDelta(float delta)
    {
        (void)delta;
    }

    void EditorApplication::OnReturnToProjectBrowser()
    {
        // T8-08: REQ-002 — Abort if save fails; preserve current project.
        if (sceneDirty_ && !SaveSceneIfChanged(true))
        {
            // Save failed; user can retry via menu or cancel.
            return;
        }

        if (!SelectProjectAndLoadScene())
        {
            return;
        }

        std::string rendererError;
        if (!engineContext_.InitializeRenderer(MainWindow().GetHandle(), Width(), Height(), &rendererError))
        {
            MessageBoxA(nullptr, rendererError.c_str(), "Renderer Error", MB_ICONERROR | MB_OK);
            return;
        }

        editorUi_.Shutdown();
        if (!editorUi_.Initialize(MainWindow(), engineContext_.RenderContext()))
        {
            MessageBoxA(nullptr, "Failed to reinitialize editor UI.", "Editor Error", MB_ICONERROR | MB_OK);
            return;
        }

        // The UI was re-initialized, so the command handler must be reinstalled.
        editorUi_.SetCommandHandler([this](EditorCommand command) { HandleEditorCommand(command); });

        {
            ProjectPanelCallbacks callbacks;
            callbacks.scanAssets = [this]() -> std::vector<std::string> {
                assetFileNames_.clear();
                assets::AssetRegistry registry;
                std::string err;
                registry.ScanGltf(core::Paths::ResolveDataPath("assets/models"), &err);
                for (const std::string& p : registry.GetAssetPaths())
                {
                    assetFileNames_.push_back(std::filesystem::path(p).filename().string());
                }
                if (!assetFileNames_.empty() && placementAsset_.empty())
                {
                    placementAsset_ = assetFileNames_[0];
                }
                return assetFileNames_;
            };

            callbacks.onAssetSelected = [this](const std::string& assetPath) {
                placementAsset_ = assetPath;
            };

            callbacks.onOpenProject = [this]() {
                editorUi_.SetSwitchProjectModalOpen(true);
                RefreshProjectList();
            };

            editorUi_.SetProjectPanelCallbacks(callbacks);
        }

        InstallImGuiInputHook();

        ApplyViewportLayout();
    }

    bool EditorApplication::SelectProjectAndLoadScene()
    {
        std::string selectedProjectPath;
        
        // Use initial project path if provided (skip project browser)
        if (!initialProjectPath_.empty())
        {
            selectedProjectPath = initialProjectPath_;
            LOG_INFO("EditorApplication", "SelectProjectAndLoadScene", "Using project from command line: " + selectedProjectPath);
        }
        else
        {
            // Show project browser modal
            if (!editor::ProjectBrowserWindow::ShowModal(instance_, core::Paths::ResolveDataPath("projects"), selectedProjectPath))
            {
                return false;
            }
        }

        std::string projectError;
        if (!projectManager_.OpenProject(selectedProjectPath, &projectError))
        {
            MessageBoxA(nullptr, projectError.c_str(), "Project Error", MB_ICONERROR | MB_OK);
            return false;
        }

        std::string materialError;
        if (!engineContext_.LoadMaterialLibrary(core::Paths::ResolveDataPath("assets/materials/materials.json"), &materialError))
        {
            MessageBoxA(nullptr, materialError.c_str(), "Material Error", MB_ICONERROR | MB_OK);
            return false;
        }

        std::string sceneError;
        if (!sceneManager_.LoadScene(projectManager_.ActiveScenePath(), &sceneError))
        {
            MessageBoxA(nullptr, sceneError.c_str(), "Scene Load Error", MB_ICONERROR | MB_OK);
            return false;
        }

        lastSavedSceneJson_.clear();
        // T8-07: Scene is clean after successful load (contract field 23:
        // "Cena recém-carregada limpa"). Dirty flag will be set by mutations.
        sceneDirty_ = false;
        sceneSaveElapsed_ = 0.0f;
        selection_.Clear();
        editorUi_.SetSelectedEntity(ecs::kInvalidEntity);
        return true;
    }

    void EditorApplication::InstallImGuiInputHook()
    {
#if DX11_WITH_IMGUI
        core::Window& window = MainWindow();
        const HWND hwnd = window.GetHandle();
        window.SetMessagePreHandler([this, hwnd](UINT msg, WPARAM wParam, LPARAM lParam) {
            // ImGui::GetIO() requires a current context; between UI shutdown
            // and re-initialization no context exists yet.
            if (ImGui::GetCurrentContext() == nullptr)
            {
                return false;
            }

            // Feed every message to ImGui first so io state stays current.
            ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam);
            ImGuiIO& io = ImGui::GetIO();

            // Consumption is derived from capture flags: the Win32 backend
            // always returns 0 (its return value is not a consumed signal).
            switch (msg)
            {
            case WM_MOUSEMOVE:
            case WM_MOUSELEAVE:
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
            case WM_RBUTTONDBLCLK:
            case WM_MBUTTONDOWN:
            case WM_MBUTTONUP:
            case WM_MBUTTONDBLCLK:
            case WM_XBUTTONDOWN:
            case WM_XBUTTONUP:
            case WM_XBUTTONDBLCLK:
            case WM_MOUSEWHEEL:
            case WM_MOUSEHWHEEL:
                return io.WantCaptureMouse;
            case WM_KEYDOWN:
            case WM_KEYUP:
            case WM_SYSKEYDOWN:
            case WM_SYSKEYUP:
            case WM_CHAR:
            case WM_SYSCHAR:
            case WM_DEADCHAR:
            case WM_SYSDEADCHAR:
            case WM_IME_STARTCOMPOSITION:
            case WM_IME_ENDCOMPOSITION:
            case WM_IME_COMPOSITION:
                return io.WantTextInput;
            default:
                return false;
            }
        });
#else
        (void)this;
#endif
    }

    void EditorApplication::RefreshProjectList()
    {
        // Scan the data/projects directory for project folders (mirrors the
        // legacy native browser: directories only, filesystem order).
        namespace fs = std::filesystem;
        auto& modal = editorUi_.ProjectModal();
        modal.projectNames.clear();
        modal.selectedProjectIndex = -1;

        const std::string root = core::Paths::ResolveDataPath("projects");
        std::error_code ec;
        fs::create_directories(root, ec);
        for (const auto& entry : fs::directory_iterator(root, ec))
        {
            if (entry.is_directory())
            {
                modal.projectNames.push_back(entry.path().string());
            }
        }
    }

    void EditorApplication::ProcessSwitchProjectModalAction()
    {
        using Action = editor::SwitchProjectModalAction;
        const Action action = editorUi_.TakePendingAction();
        if (action == Action::None)
        {
            return;
        }

        auto& modal = editorUi_.ProjectModal();

        switch (action)
        {
            case Action::CreateProject:
            {
                const std::string name = editorUi_.ProjectName();
                if (name.empty())
                {
                    editorUi_.SetSwitchProjectError("Project name is required.");
                    break;
                }

                std::error_code ec;
                const std::filesystem::path projectPath =
                    std::filesystem::path(core::Paths::ResolveDataPath("projects")) / name;
                std::filesystem::create_directories(projectPath, ec);
                if (ec)
                {
                    editorUi_.SetSwitchProjectError("Failed to create project: " + ec.message());
                    break;
                }
                editorUi_.SetSwitchProjectError("");
                RefreshProjectList();
                break;
            }
            case Action::DeleteProject:
            {
                if (modal.selectedProjectIndex < 0 ||
                    modal.selectedProjectIndex >= static_cast<int>(modal.projectNames.size()))
                {
                    editorUi_.SetSwitchProjectError("Select a project to delete.");
                    break;
                }

                const std::string projectPath =
                    modal.projectNames[static_cast<size_t>(modal.selectedProjectIndex)];

                // Destructive operation: confirm before wiping the project.
                char message[512];
                std::snprintf(
                    message, sizeof(message),
                    "Delete project '%s' and all of its contents?\n\nThis cannot be undone.",
                    std::filesystem::path(projectPath).filename().string().c_str());
                const int confirm = MessageBoxA(
                    MainWindow().GetHandle(), message, "Delete Project", MB_OKCANCEL | MB_ICONWARNING);
                if (confirm != IDOK)
                {
                    break;
                }

                std::error_code ec;
                std::filesystem::remove_all(projectPath, ec);
                if (ec)
                {
                    editorUi_.SetSwitchProjectError("Failed to delete project: " + ec.message());
                    break;
                }
                editorUi_.SetSwitchProjectError("");
                RefreshProjectList();
                break;
            }
            case Action::OpenProject:
            {
                if (modal.selectedProjectIndex < 0 ||
                    modal.selectedProjectIndex >= static_cast<int>(modal.projectNames.size()))
                {
                    editorUi_.SetSwitchProjectError("Select a project to open.");
                    break;
                }

                const std::string projectPath = modal.projectNames[static_cast<size_t>(modal.selectedProjectIndex)];
                
                // T8-08: REQ-002 — Abort switch if save fails.
                // SaveSceneIfChanged returns false on failure; preserve old project.
                if (sceneDirty_ && !SaveSceneIfChanged(true))
                {
                    // Save failed; modal stays open, user can retry or cancel.
                    break;
                }
                
                // T8-08: REQ-003 — Validate destination project/scene in staging.
                // Do NOT clear or modify current state until validation passes.
                
                // Phase 1: Validate project directory exists
                std::error_code ec;
                if (!std::filesystem::exists(projectPath, ec) || !std::filesystem::is_directory(projectPath, ec))
                {
                    editorUi_.SetSwitchProjectError("Project directory does not exist: " + projectPath);
                    break;
                }
                
                // Phase 2: Validate scene file can be loaded (staging load)
                // EnsureDefaultScene will create scenes/ dir if needed
                core::ProjectManager stagingProject;
                std::string sceneError;
                if (!stagingProject.OpenProject(projectPath, &sceneError))
                {
                    editorUi_.SetSwitchProjectError("Failed to open project: " + sceneError);
                    break;
                }
                
                // Phase 3: Validate scene file exists and is loadable
                const std::string scenePath = stagingProject.ActiveScenePath();
                std::vector<assets::SceneObjectSpec> stagingObjects;
                if (!assets::SceneRepository::LoadScene(scenePath, stagingObjects, &sceneError))
                {
                    editorUi_.SetSwitchProjectError("Failed to load scene: " + sceneError);
                    break;
                }
                
                // All validation passed — safe to commit.
                // T8-08: REQ-005 — Apply selection/assets/status/modal after commit.
                editorUi_.SetSwitchProjectModalOpen(false);
                initialProjectPath_ = projectPath;
                sceneManager_.Clear();
                
                if (!SelectProjectAndLoadScene())
                {
                    // SelectProjectAndLoadScene surfaced the error; reopen the
                    // modal so the user can pick another project.
                    editorUi_.SetSwitchProjectModalOpen(true);
                    RefreshProjectList();
                }
                break;
            }
            case Action::Cancel:
            {
                editorUi_.SetSwitchProjectModalOpen(false);
                break;
            }
            case Action::None:
            default:
                break;
        }
    }

    void EditorApplication::DeleteSelectedEntity()
    {
        if (!sceneManager_.DestroySelectedEntity(selection_.SelectedEntity()))
        {
            return;
        }

        selection_.Clear();
        editorUi_.SetSelectedEntity(ecs::kInvalidEntity);
        sceneDirty_ = true;
        SaveSceneIfChanged();
    }

    bool EditorApplication::SaveSceneIfChanged(bool force)
    {
        const std::string currentJson = assets::SceneRepository::BuildSceneJson(
            sceneManager_.GetScene().ExportSceneObjects());
        if (!force && !sceneDirty_)
        {
            return false;
        }

        std::string saveError;
        if (sceneManager_.SaveScene(projectManager_.ActiveScenePath(), &saveError))
        {
            lastSavedSceneJson_ = std::move(currentJson);
            sceneDirty_ = false;
            sceneSaveFailed_ = false;
            return true;
        }

        // Failed save: surface a visible ERROR notification. Repeat toasts for
        // the same failure episode are suppressed; the next success resets it.
        if (!sceneSaveFailed_)
        {
            sceneSaveFailed_ = true;
            editorUi_.QueueNotification(
                "Scene save failed: " + (saveError.empty() ? std::string("unknown error") : saveError),
                NotificationSeverity::Error);
        }
        return false;
    }

    void EditorApplication::ApplyViewportLayout()
    {
        // Use central dock node rect when available (dockspace layout),
        // otherwise fall back to full window height.
        float nodeX = 0.0f;
        float nodeY = 0.0f;
        float nodeWidth = 0.0f;
        float nodeHeight = 0.0f;

        if (editorUi_.GetCentralNodeRect(&nodeX, &nodeY, &nodeWidth, &nodeHeight))
        {
            // When the window is minimized the dock layout collapses and the
            // central node rect becomes degenerate (e.g. 6x15). Applying that
            // would shrink the DX11 viewport to nothing and leave the swap
            // chain unable to block on Present. Keep the last valid viewport
            // instead; a healthy rect will be applied on the next resize.
            const uint32_t nodeW = static_cast<uint32_t>(nodeWidth);
            const uint32_t nodeH = static_cast<uint32_t>(nodeHeight);
            if (nodeW >= 64 && nodeH >= 64)
            {
                engineContext_.SetViewport(
                    static_cast<uint32_t>(nodeX),
                    static_cast<uint32_t>(nodeY),
                    nodeW,
                    nodeH);
            }
        }
        else
        {
            engineContext_.SetViewport(0, 0, Width(), Height());
        }

        engineContext_.Renderer().OnResize(Width(), Height());
    }
}

#include "editor/core/EditorApplication.h"

#include <commctrl.h>

#include <cstdint>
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
    constexpr int kCatalogTreeId = 9101;
    constexpr int kSceneTreeId = 9102;
    constexpr int kBtnDeleteEntityId = 9201;
    constexpr uint64_t kPayloadTypeNone = 0;
    constexpr uint64_t kPayloadTypeAsset = 1;
    constexpr uint64_t kPayloadTypeEntity = 2;
    constexpr float kSceneSaveIntervalSeconds = 1.0f;

    uint64_t EncodePayload(uint64_t type, uint32_t value)
    {
        return (type << 32ull) | static_cast<uint64_t>(value);
    }

    uint64_t PayloadType(LPARAM payload)
    {
        return (static_cast<uint64_t>(payload) >> 32ull) & 0xFFFFFFFFull;
    }

    uint32_t PayloadValue(LPARAM payload)
    {
        return static_cast<uint32_t>(static_cast<uint64_t>(payload) & 0xFFFFFFFFull);
    }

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
        LOG_INFO("EditorApplication", "OnInitialize", "build marker: 2026-12-16.v7 rebind-backbuffer");
        LOG_DEBUG("EditorApplication", "OnInitialize", "start");

        if (!SelectProjectAndLoadScene())
        {
            LOG_DEBUG("EditorApplication", "OnInitialize", "project selection aborted");
            return false;
        }

        INITCOMMONCONTROLSEX icc{};
        icc.dwSize = sizeof(icc);
        icc.dwICC = ICC_TREEVIEW_CLASSES | ICC_STANDARD_CLASSES;
        InitCommonControlsEx(&icc);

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
        CreateBackButton();
        LOG_DEBUG("EditorApplication", "OnInitialize", "creating editor panels");
        CreateEditorPanels();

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

        // Menu bar, toolbar and keyboard shortcuts dispatch through this handler.
        editorUi_.SetCommandHandler([this](EditorCommand command) { HandleEditorCommand(command); });

        // Create offscreen scene render target for ImGui::Image display
        if (engineContext_.RenderContext().GetBackendType() == renderer::RenderBackendType::DirectX11)
        {
            auto* dx11Context = static_cast<renderer::Dx11Context*>(&engineContext_.RenderContext());
            dx11Context->CreateSceneRenderTarget(1280, 720);  // Initial size, will be resized in first frame
            LOG_INFO("EditorApplication", "OnInitialize", "Scene render target created");
        }

        InstallImGuiInputHook();

        LoadCatalogTree();
        RefreshSceneTree();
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
            ctx.sceneDirty = SaveSceneIfChanged();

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
                SaveSceneIfChanged();
                RefreshSceneTree();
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
                SaveSceneIfChanged();
                RefreshSceneTree();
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
                SaveSceneIfChanged();
                RefreshSceneTree();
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
        RepositionBackButton();
        RepositionEditorPanels();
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
        SaveSceneIfChanged();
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

        InstallImGuiInputHook();

        LoadCatalogTree();
        RefreshSceneTree();
        ApplyViewportLayout();
    }

    void EditorApplication::OnWindowCommand(int id, int code)
    {
        if (code != BN_CLICKED)
        {
            return;
        }

        if (id == kBtnDeleteEntityId)
        {
            DeleteSelectedEntity();
        }
    }

    void EditorApplication::OnWindowNotify(const NMHDR* hdr)
    {
        if (!hdr)
        {
            return;
        }

        LPARAM payload = 0;
        if (hdr->code == TVN_SELCHANGEDW)
        {
            const auto* tvw = reinterpret_cast<const NMTREEVIEWW*>(hdr);
            payload = tvw ? tvw->itemNew.lParam : 0;
        }
        else if (hdr->code == TVN_SELCHANGEDA)
        {
            const auto* tva = reinterpret_cast<const NMTREEVIEWA*>(hdr);
            payload = tva ? tva->itemNew.lParam : 0;
        }
        else
        {
            return;
        }

        if (hdr->idFrom == kCatalogTreeId)
        {
            if (PayloadType(payload) == kPayloadTypeAsset)
            {
                const uint32_t index = PayloadValue(payload);
                if (index < assetFileNames_.size())
                {
                    placementAsset_ = assetFileNames_[index];
                }
            }
            return;
        }

        if (hdr->idFrom == kSceneTreeId)
        {
            if (PayloadType(payload) == kPayloadTypeEntity)
            {
                selection_.SetSelectedEntity(sceneManager_.GetScene(), static_cast<ecs::Entity>(PayloadValue(payload)));
                editorUi_.SetSelectedEntity(selection_.SelectedEntity());
            }
            else
            {
                selection_.Clear();
                editorUi_.SetSelectedEntity(ecs::kInvalidEntity);
            }
        }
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
        sceneSaveElapsed_ = 0.0f;
        SaveSceneIfChanged();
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

    void EditorApplication::CreateBackButton()
    {
        backButton_ = CreateWindowExW(
            0, L"BUTTON", L"Switch Project", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0, 0, 140, 30, MainWindow().GetHandle(),
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(core::Window::kBackToStartCommandId)),
            instance_, nullptr);
        RepositionBackButton();
    }

    void EditorApplication::CreateEditorPanels()
    {
        catalogLabel_ = CreateWindowExW(0, L"STATIC", L"Catalog", WS_CHILD | WS_VISIBLE, 14, 0, 300, 20, MainWindow().GetHandle(), nullptr, instance_, nullptr);
        catalogTree_ = CreateWindowExW(
            WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
            WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS | WS_BORDER,
            14, 0, 380, 190, MainWindow().GetHandle(),
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCatalogTreeId)), instance_, nullptr);

        sceneLabel_ = CreateWindowExW(0, L"STATIC", L"Scene", WS_CHILD | WS_VISIBLE, 408, 0, 300, 20, MainWindow().GetHandle(), nullptr, instance_, nullptr);
        sceneTree_ = CreateWindowExW(
            WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
            WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS | WS_BORDER,
            408, 0, 520, 190, MainWindow().GetHandle(),
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kSceneTreeId)), instance_, nullptr);

        btnDelete_ = CreateWindowExW(0, L"BUTTON", L"Delete", WS_CHILD | WS_VISIBLE, 0, 0, 80, 26,
            MainWindow().GetHandle(), reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBtnDeleteEntityId)), instance_, nullptr);

        const HFONT uiFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        SendMessageW(catalogLabel_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(sceneLabel_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(catalogTree_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(sceneTree_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        SendMessageW(btnDelete_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);

        TreeView_SetBkColor(catalogTree_, RGB(255, 255, 255));
        TreeView_SetTextColor(catalogTree_, RGB(0, 0, 0));
        TreeView_SetBkColor(sceneTree_, RGB(255, 255, 255));
        TreeView_SetTextColor(sceneTree_, RGB(0, 0, 0));

        RepositionEditorPanels();

        // T3: the ImGui dockspace hosts the Scene view; the native panels stay
        // hidden until T5 migrates them. They would otherwise occlude the
        // bottom dock region. The back button also overlaps the Hierarchy dock
        // node; T4 introduces the menu/toolbar that replaces it.
        ShowWindow(catalogLabel_, SW_HIDE);
        ShowWindow(catalogTree_, SW_HIDE);
        ShowWindow(sceneLabel_, SW_HIDE);
        ShowWindow(sceneTree_, SW_HIDE);
        ShowWindow(btnDelete_, SW_HIDE);
        if (backButton_)
        {
            ShowWindow(backButton_, SW_HIDE);
        }
    }

    void EditorApplication::RepositionBackButton()
    {
        if (backButton_)
        {
            // Top-left corner: the right edge overlaps the Inspector dock node.
            MoveWindow(backButton_, 14, 14, 140, 30, TRUE);
        }
    }

    void EditorApplication::RepositionEditorPanels()
    {
        // T5 migrates native controls into the dockspace. During T3 the native
        // panels stay visible but are positioned relative to the window bottom.
        const int panelHeight = 200;
        const int panelTop = static_cast<int>(Height()) - panelHeight - 8;
        const int treeHeight = panelHeight - 72;
        const int catalogWidth = static_cast<int>(Width() * 0.4f) - 20;
        const int sceneWidth = static_cast<int>(Width()) - catalogWidth - 42;

        MoveWindow(catalogLabel_, 14, panelTop, 240, 18, TRUE);
        MoveWindow(catalogTree_, 14, panelTop + 18, catalogWidth, treeHeight, TRUE);
        MoveWindow(sceneLabel_, 22 + catalogWidth, panelTop, 240, 18, TRUE);
        MoveWindow(sceneTree_, 22 + catalogWidth, panelTop + 18, sceneWidth, treeHeight, TRUE);

        const int btnY = panelTop + 22 + treeHeight;
        MoveWindow(btnDelete_, 14, btnY, 80, 26, TRUE);
    }

    HTREEITEM EditorApplication::InsertTreeItem(HWND tree, HTREEITEM parent, const std::wstring& text, LPARAM payload, std::deque<std::wstring>& textPool)
    {
        textPool.push_back(text);
        TVINSERTSTRUCTW item{};
        item.hParent = parent;
        item.hInsertAfter = TVI_LAST;
        item.item.mask = TVIF_TEXT | TVIF_PARAM;
        item.item.pszText = const_cast<wchar_t*>(textPool.back().c_str());
        item.item.lParam = payload;
        return reinterpret_cast<HTREEITEM>(SendMessageW(tree, TVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item)));
    }

    void EditorApplication::LoadCatalogTree()
    {
        assetFileNames_.clear();
        catalogTextPool_.clear();
        TreeView_DeleteAllItems(catalogTree_);
        HTREEITEM rootItem = InsertTreeItem(catalogTree_, TVI_ROOT, L"Create", static_cast<LPARAM>(EncodePayload(kPayloadTypeNone, 0)), catalogTextPool_);
        HTREEITEM assetsGroupItem = InsertTreeItem(catalogTree_, rootItem, L"Assets", static_cast<LPARAM>(EncodePayload(kPayloadTypeNone, 0)), catalogTextPool_);

        assets::AssetRegistry registry;
        std::string err;
        registry.ScanGltf(core::Paths::ResolveDataPath("assets/models"), &err);
        const auto paths = registry.GetAssetPaths();
        for (const std::string& p : paths)
        {
            const std::string file = std::filesystem::path(p).filename().string();
            const uint32_t idx = static_cast<uint32_t>(assetFileNames_.size());
            assetFileNames_.push_back(file);
            InsertTreeItem(catalogTree_, assetsGroupItem, ToWide(file), static_cast<LPARAM>(EncodePayload(kPayloadTypeAsset, idx)), catalogTextPool_);
        }
        TreeView_Expand(catalogTree_, rootItem, TVE_EXPAND);
        TreeView_Expand(catalogTree_, assetsGroupItem, TVE_EXPAND);
        if (!assetFileNames_.empty())
        {
            placementAsset_ = assetFileNames_[0];
        }
    }

    void EditorApplication::RefreshSceneTree()
    {
        sceneTextPool_.clear();
        TreeView_DeleteAllItems(sceneTree_);
        selection_.Sync(sceneManager_.GetScene());

        HTREEITEM rootItem = InsertTreeItem(sceneTree_, TVI_ROOT, L"Scene", static_cast<LPARAM>(EncodePayload(kPayloadTypeNone, 0)), sceneTextPool_);
        HTREEITEM assetsItem = InsertTreeItem(sceneTree_, rootItem, L"Assets", static_cast<LPARAM>(EncodePayload(kPayloadTypeNone, 0)), sceneTextPool_);

        const auto* trStorage = sceneManager_.GetScene().Components().TryGetStorage<scene::TransformComponent>();
        if (trStorage)
        {
            std::unordered_map<ecs::Entity, std::vector<ecs::Entity>> childrenByParent;
            std::vector<ecs::Entity> roots;
            const auto& entities = trStorage->Entities();
            const auto& transforms = trStorage->Components();
            for (size_t i = 0; i < entities.size() && i < transforms.size(); ++i)
            {
                const ecs::Entity e = entities[i];
                const ecs::Entity p = transforms[i].parent;
                if (p == ecs::kInvalidEntity || !sceneManager_.GetScene().Entities().IsAlive(p))
                {
                    roots.push_back(e);
                }
                else
                {
                    childrenByParent[p].push_back(e);
                }
            }

            const std::function<void(ecs::Entity, HTREEITEM)> addNode = [&](ecs::Entity entity, HTREEITEM parentItem)
            {
                std::string objectName = "Entity";
                if (const auto* name = sceneManager_.GetScene().Components().Get<scene::NameComponent>(entity))
                {
                    if (!name->value.empty())
                    {
                        objectName = name->value;
                    }
                }

                char buf[256];
                sprintf_s(buf, "%s (E%u)", objectName.c_str(), static_cast<unsigned int>(entity));
                const HTREEITEM thisItem = InsertTreeItem(
                    sceneTree_,
                    parentItem,
                    ToWide(buf),
                    static_cast<LPARAM>(EncodePayload(kPayloadTypeEntity, static_cast<uint32_t>(entity))),
                    sceneTextPool_);

                const auto childIt = childrenByParent.find(entity);
                if (childIt != childrenByParent.end())
                {
                    for (const ecs::Entity child : childIt->second)
                    {
                        addNode(child, thisItem);
                    }
                }
            };

            for (const ecs::Entity root : roots)
            {
                addNode(root, assetsItem);
            }
        }

        TreeView_Expand(sceneTree_, rootItem, TVE_EXPAND);
        TreeView_Expand(sceneTree_, assetsItem, TVE_EXPAND);
    }

    void EditorApplication::DeleteSelectedEntity()
    {
        if (!sceneManager_.DestroySelectedEntity(selection_.SelectedEntity()))
        {
            return;
        }

        selection_.Clear();
        editorUi_.SetSelectedEntity(ecs::kInvalidEntity);
        SaveSceneIfChanged();
        RefreshSceneTree();
    }

    bool EditorApplication::SaveSceneIfChanged(bool force)
    {
        const std::string currentJson = assets::SceneRepository::BuildSceneJson(
            sceneManager_.GetScene().ExportSceneObjects());
        if (!force && currentJson == lastSavedSceneJson_)
        {
            return false;
        }

        std::string saveError;
        if (sceneManager_.SaveScene(projectManager_.ActiveScenePath(), &saveError))
        {
            lastSavedSceneJson_ = std::move(currentJson);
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

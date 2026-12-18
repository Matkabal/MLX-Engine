#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "assets/AssetManager.h"
#include "core/Window.h"
#include "ecs/Entity.h"
#include "editor/GizmoSystem.h"
#include "editor/HierarchyPanel.h"
#include "editor/InspectorPanel.h"
#include "editor/ProjectPanel.h"
#include "editor/ConsolePanel.h"
#include "editor/SceneCamera.h"
#include "editor/SceneView.h"
#include "renderer/IRenderContext.h"
#include "scene/Scene.h"

namespace editor
{
    // Commands dispatched by the menu bar, toolbar and keyboard shortcuts.
    // Every command must have a real implementation in EditorApplication;
    // commands without one are disabled in the UI.
    enum class EditorCommand
    {
        SaveScene,
        Exit,
        Undo,
        Redo,
        DeleteSelected,
        DuplicateSelected,
        ImportAsset,
        CreateEmpty,
        CreateCamera,
        CreateLight,
        CreateMeshObject,
        AddComponent,
        RemoveComponent,
        ResetTransform,
        FocusSelected,
        ResetLayout,
        About,
        SwitchProject,
    };

    enum class NotificationSeverity
    {
        Info,
        Warning,
        Error,
    };

    // Requests queued by the Switch Project modal buttons; consumed once by
    // EditorApplication after the command handler runs.
    enum class SwitchProjectModalAction
    {
        None,
        CreateProject,
        DeleteProject,
        OpenProject,
        Cancel,
    };

    // Read-only context EditorApplication uses to feed the status bar.
    struct EditorCommandContext
    {
        std::string projectPath;
        std::string scenePath;
        std::string sceneName;
        std::string selectedName;
        bool sceneDirty = false;
    };

    // State of the Switch Project modal list (full project paths; the draw
    // code shows directory names). Maintained by EditorApplication.
    struct ProjectModalState
    {
        std::vector<std::string> projectNames;
        int selectedProjectIndex = -1;
    };

    using EditorCommandHandler = std::function<void(EditorCommand)>;

    class EditorUI
    {
    public:
        bool Initialize(core::Window& window, renderer::IRenderContext& context);
        void Shutdown();

        void BeginFrame();
        void Update(scene::Scene& scene, assets::AssetManager& assetManager, float dtSeconds);
        void EndFrame();

        const SceneCamera& Camera() const { return camera_; }
        SceneCamera& Camera() { return camera_; }
        ecs::Entity SelectedEntity() const { return selectedEntity_; }
        void SetSelectedEntity(ecs::Entity entity) { selectedEntity_ = entity; }
        bool WantsCaptureMouse() const { return wantsCaptureMouse_; }
        bool WantsCaptureKeyboard() const { return wantsCaptureKeyboard_; }

        // T8-07: Access to InspectorPanel for wiring dirty callback.
        InspectorPanel& GetInspectorPanel() { return inspector_; }

        // Central dock node rect in client-area pixels (for DX11 viewport).
        // Returns false if no central node is available yet.
        bool GetCentralNodeRect(float* x, float* y, float* width, float* height) const;

        // T4: menu bar / toolbar / status bar / notifications.
        void SetCommandHandler(EditorCommandHandler handler) { commandHandler_ = std::move(handler); }

        // Switch Project modal (File > Switch Project). State lives in
        // EditorApplication; the UI only draws and dispatches.
        bool IsSwitchProjectModalOpen() const { return switchProjectModalOpen_; }
        void SetSwitchProjectModalOpen(bool open)
        {
            switchProjectModalOpen_ = open;
            if (open)
            {
                projectNameBuffer_[0] = '\0';
                modalError_.clear();
                pendingAction_ = SwitchProjectModalAction::None;
            }
        }

        // Read by EditorApplication after the command handler runs (menu item
        // dispatch or modal button press) to act on the create/delete/open
        // request. None unless a button was pressed in the modal.
        SwitchProjectModalAction TakePendingAction()
        {
            const SwitchProjectModalAction action = pendingAction_;
            pendingAction_ = SwitchProjectModalAction::None;
            return action;
        }

        // Set inline error text shown inside the modal (e.g. empty project name).
        void SetSwitchProjectError(const std::string& text) { modalError_ = text; }
        void SetProjectNameBuffer(const std::string& name)
        {
            std::snprintf(projectNameBuffer_, sizeof(projectNameBuffer_), "%s", name.c_str());
        }
        std::string ProjectName() const { return projectNameBuffer_; }

        // Project list shown in the modal (full paths). EditorApplication
        // refreshes it via RefreshProjectList().
        ProjectModalState& ProjectModal() { return projectModal_; }
        const ProjectModalState& ProjectModal() const { return projectModal_; }
#if DX11_WITH_IMGUI
        void SetProjectPanelCallbacks(const ProjectPanelCallbacks& callbacks) { projectCallbacks_ = callbacks; }
#endif
        void QueueNotification(const std::string& text, NotificationSeverity severity = NotificationSeverity::Info);
        void SetStatusBarState(const EditorCommandContext& context) { statusBar_ = context; }
        void RebuildDockLayout();

    private:
        void ApplyEditorTheme();
        void BuildDefaultDockLayout();
#if DX11_WITH_IMGUI
        void DrawMenuBar();
        void DrawToolbar();
        void DrawStatusBar();
        void DrawNotifications(float dtSeconds);
        void DrawSwitchProjectModal();
        void HandleKeyboardShortcuts(scene::Scene& scene);

        // T6: layout persistence (ini under %LOCALAPPDATA%). Resolve the
        // ini path, validate an existing ini file (corrupt -> warn + delete
        // so the default layout applies), and save the ini on shutdown.
        void ArmIniSettings();
        void SaveIniSettingsToDisk() const;
        static std::string ResolveLayoutIniPath();
        static bool ValidateIniFile(const std::string& path);

        // Refinement: load the bundled DejaVu Sans TTF (16px + 13px/19px
        // sizes) anchored on the executable directory; falls back to the
        // default font when the file is missing or cannot be parsed.
        // Returns true when the bundled font was applied.
        bool LoadEditorFont();
        // Refinement: first-launch only -- make Project the active tab of the
        // bottom tab node once the dock node graph exists (DockBuilderFinish
        // creates the tab bar but leaves selection empty).
        void EnsureProjectTabSelected();

        struct Notification
        {
            std::string text;
            NotificationSeverity severity = NotificationSeverity::Info;
            std::chrono::steady_clock::time_point expiresAt{};
        };
#endif

        static constexpr size_t kMaxNotifications = 8;
        static constexpr float kNotificationLifetimeSeconds = 5.0f;

        core::Window* window_ = nullptr;
        renderer::IRenderContext* context_ = nullptr;
        SceneCamera camera_{};
        SceneView sceneView_{};
        HierarchyPanel hierarchy_{};
        InspectorPanel inspector_{};
        ProjectPanel projectPanel_{};
        ConsolePanel consolePanel_{};
        GizmoSystem gizmo_{};
        ecs::Entity selectedEntity_ = ecs::kInvalidEntity;
        bool useLocalSpace_ = false;
        bool wantsCaptureMouse_ = false;
        bool wantsCaptureKeyboard_ = false;
        bool defaultLayoutBuilt_ = false;
        bool pendingProjectTabSelect_ = false;
        float centralNodeX_ = 0.0f;
        float centralNodeY_ = 0.0f;
        float centralNodeWidth_ = 0.0f;
        float centralNodeHeight_ = 0.0f;
        bool hasCentralNodeRect_ = false;
        EditorCommandHandler commandHandler_{};
        std::string layoutIniPath_{};
        bool switchProjectModalOpen_ = false;
        SwitchProjectModalAction pendingAction_ = SwitchProjectModalAction::None;
        char projectNameBuffer_[128] = {};
        std::string modalError_{};
        ProjectModalState projectModal_{};
#if DX11_WITH_IMGUI
        std::deque<Notification> notifications_{};
        EditorCommandContext statusBar_{};
        ProjectPanelCallbacks projectCallbacks_{};
#endif
    };
}
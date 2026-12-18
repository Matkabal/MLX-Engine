#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>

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
    };

    enum class NotificationSeverity
    {
        Info,
        Warning,
        Error,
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

        // Central dock node rect in client-area pixels (for DX11 viewport).
        // Returns false if no central node is available yet.
        bool GetCentralNodeRect(float* x, float* y, float* width, float* height) const;

        // T4: menu bar / toolbar / status bar / notifications.
        void SetCommandHandler(EditorCommandHandler handler) { commandHandler_ = std::move(handler); }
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
        void HandleKeyboardShortcuts(scene::Scene& scene);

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
        float centralNodeX_ = 0.0f;
        float centralNodeY_ = 0.0f;
        float centralNodeWidth_ = 0.0f;
        float centralNodeHeight_ = 0.0f;
        bool hasCentralNodeRect_ = false;
        EditorCommandHandler commandHandler_{};
#if DX11_WITH_IMGUI
        std::deque<Notification> notifications_{};
        EditorCommandContext statusBar_{};
        ProjectPanelCallbacks projectCallbacks_{};
#endif
    };
}
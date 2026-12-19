#pragma once

#include <deque>
#include <string>
#include <vector>

#include <windows.h>

#include "editor/EditorUI.h"
#include "editor/selection/SelectionService.h"
#include "editor/viewport/ViewportController.h"
#include "engine/core/Application.h"
#include "engine/core/EngineContext.h"
#include "engine/core/ProjectManager.h"
#include "engine/core/ProjectSwitchCoordinator.h"
#include "engine/scene/SceneManager.h"
#include "scene/SceneRenderer.h"

namespace editor
{
    class EditorApplication final : public core::Application
    {
    public:
        ~EditorApplication() override = default;

        // Initialize with optional project path to skip project browser
        bool Initialize(HINSTANCE hInstance, const std::string* projectPath = nullptr);

    protected:
        bool OnInitialize() override;
        void OnFrame(float dtSeconds) override;
        void OnShutdown() override;
        void OnWindowResized(uint32_t width, uint32_t height) override;
        void OnMouseMoved(int32_t x, int32_t y) override;
        void OnMouseButtonChanged(bool leftDown) override;
        void OnMouseWheelDelta(float delta) override;

    private:
        bool SelectProjectAndLoadScene();
        // T8-08: resets dirty/selection bookkeeping after a scene swap. Shared by
        // the startup load and the switch commit so both stay consistent.
        void MarkSceneCleanAfterLoad();
        // T8-08: binds core::ProjectSwitchCoordinator to this editor's concrete
        // operations. Production and engine_tests run the same decision logic.
        core::ProjectSwitchPorts BuildProjectSwitchPorts();
        void InstallImGuiInputHook();
        void ApplyViewportLayout();
        void DeleteSelectedEntity();
        void HandleEditorCommand(EditorCommand command);
        bool SaveSceneIfChanged(bool force = false);
        // T8-14: Marks the scene dirty and triggers an immediate save.
        // Consolidates the repeated pattern "sceneDirty_ = true; SaveSceneIfChanged();"
        // found in 6 command handlers.
        void MarkDirtyAndSave();
        void RefreshProjectList();
        void ProcessSwitchProjectModalAction();

    private:
        core::EngineContext engineContext_{};
        core::ProjectManager projectManager_{};
        scene::SceneManager sceneManager_{};
        scene::SceneRenderer sceneRenderer_{};
        editor::SelectionService selection_{};
        editor::ViewportController viewport_{};
        editor::EditorUI editorUi_{};
        HINSTANCE instance_ = nullptr;
        std::string placementAsset_{};
        std::string lastSavedSceneJson_{};
        // Dirty flag: true when the in-memory scene differs from the last
        // persisted JSON. Set by mutations, cleared only after a confirmed
        // successful save. Never conflated with the save I/O result.
        bool sceneDirty_ = false;
        float sceneSaveElapsed_ = 0.0f;
        // True while the last save attempt failed, so the ERROR toast is only
        // queued once per failure episode instead of every save attempt.
        bool sceneSaveFailed_ = false;
        int frameCount_ = 0;
        // True once the renderer and editor UI are initialized. WM_SIZE can be
        // delivered synchronously during window creation/show, before those
        // exist, so viewport layout must not run until this is set.
        bool uiReady_ = false;
        std::vector<std::string> assetFileNames_{};
        std::string initialProjectPath_;  // Optional: skip project browser if set
    };
}

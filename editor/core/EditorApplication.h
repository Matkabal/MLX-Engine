#pragma once

#include <deque>
#include <string>
#include <vector>

#include <windows.h>
#include <commctrl.h>

#include "editor/EditorUI.h"
#include "editor/selection/SelectionService.h"
#include "editor/viewport/ViewportController.h"
#include "engine/core/Application.h"
#include "engine/core/EngineContext.h"
#include "engine/core/ProjectManager.h"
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
        void OnReturnToProjectBrowser() override;
        void OnWindowCommand(int id, int code) override;
        void OnWindowNotify(const NMHDR* hdr) override;

    private:
        bool SelectProjectAndLoadScene();
        void InstallImGuiInputHook();
        void CreateBackButton();
        void CreateEditorPanels();
        void RepositionBackButton();
        void RepositionEditorPanels();
        void ApplyViewportLayout();
        void LoadCatalogTree();
        void RefreshSceneTree();
        void DeleteSelectedEntity();
        void HandleEditorCommand(EditorCommand command);
        bool SaveSceneIfChanged(bool force = false);
        HTREEITEM InsertTreeItem(HWND tree, HTREEITEM parent, const std::wstring& text, LPARAM payload, std::deque<std::wstring>& textPool);

    private:
        core::EngineContext engineContext_{};
        core::ProjectManager projectManager_{};
        scene::SceneManager sceneManager_{};
        scene::SceneRenderer sceneRenderer_{};
        editor::SelectionService selection_{};
        editor::ViewportController viewport_{};
        editor::EditorUI editorUi_{};
        std::vector<std::string> assetFileNames_{};
        std::deque<std::wstring> catalogTextPool_{};
        std::deque<std::wstring> sceneTextPool_{};
        std::string placementAsset_{};
        std::string lastSavedSceneJson_{};
        float sceneSaveElapsed_ = 0.0f;
        // True while the last save attempt failed, so the ERROR toast is only
        // queued once per failure episode instead of every save attempt.
        bool sceneSaveFailed_ = false;
        int frameCount_ = 0;
        // True once the renderer and editor UI are initialized. WM_SIZE can be
        // delivered synchronously during window creation/show, before those
        // exist, so viewport layout must not run until this is set.
        bool uiReady_ = false;
        HINSTANCE instance_ = nullptr;
        HWND backButton_ = nullptr;
        HWND catalogLabel_ = nullptr;
        HWND sceneLabel_ = nullptr;
        HWND catalogTree_ = nullptr;
        HWND sceneTree_ = nullptr;
        HWND btnDelete_ = nullptr;
        std::string initialProjectPath_;  // Optional: skip project browser if set
    };
}

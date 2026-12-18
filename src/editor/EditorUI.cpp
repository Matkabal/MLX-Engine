#include "editor/EditorUI.h"

#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <objbase.h>

#include <filesystem>

#include "core/Logger.h"
#include "core/Paths.h"
#include "editor/ImGuiSupport.h"
#include "renderer/Dx11Context.h"
#include "scene/components/CameraComponent.h"
#include "scene/components/LightComponent.h"
#include "scene/components/MeshRendererComponent.h"
#include "scene/components/NameComponent.h"
#include "scene/components/TransformComponent.h"

#if DX11_WITH_IMGUI
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include "imgui_internal.h"
#endif

namespace editor
{
    namespace
    {
        math::Vec3 GetSelectionCenter(scene::Scene& scene, ecs::Entity entity)
        {
            if (const auto* transform = scene.Components().Get<scene::TransformComponent>(entity))
            {
                return transform->local.position;
            }
            return math::Vec3{};
        }

#if DX11_WITH_IMGUI
        // Stable window names used for dock layout (T5: + Project and Console).
        constexpr const char* kSceneWindowName = "Scene";
        constexpr const char* kHierarchyWindowName = "Hierarchy";
        constexpr const char* kInspectorWindowName = "Inspector";
        constexpr const char* kToolsWindowName = "Tools";
        constexpr const char* kProjectWindowName = "Project";
        constexpr const char* kConsoleWindowName = "Console";
        constexpr ImGuiID kDefaultDockspaceId = 0x1E010001u;
        
        // T4: Toolbar and status bar heights (fixed regions above/below dockspace).
        constexpr float kToolbarHeight = 32.0f;
        constexpr float kStatusBarHeight = 24.0f;

        // T6: layout ini lives under %LOCALAPPDATA%/MLX/Engine/ (never the
        // exe dir; see planning D4). imgui's default "imgui.ini" is CWD-
        // relative (imgui.cpp:1765), so io.IniFilename is overridden in
        // ArmIniSettings() before the first NewFrame.
        constexpr const char* kIniSubdir = "MLX\\Engine";
        constexpr const char* kIniFileName = "editor_layout.ini";

        std::string WideToUtf8(const wchar_t* text)
        {
            if (text == nullptr)
            {
                return {};
            }
            const int count = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
            if (count <= 0)
            {
                return {};
            }
            std::string out(static_cast<size_t>(count), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), count, nullptr, nullptr);
            if (!out.empty() && out.back() == '\0')
            {
                out.pop_back();
            }
            return out;
        }

        // Ensure the directory for path exists (creates MLX\Engine and any
        // missing parents). Returns false on failure (ini then stays off).
        bool EnsureDirectoryForFile(const std::string& path)
        {
            size_t separator = path.find_last_of("\\/");
            if (separator == std::string::npos || separator == 0)
            {
                return true;
            }
            std::string dir = path.substr(0, separator);
            size_t start = 0;
            while (start < dir.size())
            {
                const size_t next = dir.find('\\', start);
                const size_t end = (next == std::string::npos) ? dir.size() : next;
                const std::string part = dir.substr(start, end - start);
                if (!part.empty())
                {
                    if (!CreateDirectoryA(dir.substr(0, end).c_str(), nullptr) &&
                        GetLastError() != ERROR_ALREADY_EXISTS)
                    {
                        return false;
                    }
                }
                start = end + 1;
            }
            return true;
        }

        // T6 criterion 4: corrupt/invalid ini -> default layout + logged
        // warning + self-healing delete. A non-empty file with no "[Window]"
        // and no "[Docking]" section carries no settings imgui could parse,
        // so we discard it before imgui reads it. Malformed-but-real content
        // is passed through imgui's zero-tolerance parser (bad lines skipped
        // silently -> default layout applies, no crash).
        bool IniFileLooksCorrupt(const std::string& path)
        {
            FILE* file = nullptr;
            if (fopen_s(&file, path.c_str(), "rb") != 0 || file == nullptr)
            {
                return false; // No ini file (first run): nothing to validate.
            }

            std::string content;
            char buffer[4096];
            size_t readCount = 0;
            while ((readCount = fread(buffer, 1, sizeof(buffer), file)) > 0)
            {
                content.append(buffer, readCount);
            }
            fclose(file);

            if (content.empty())
            {
                return false; // Empty file: imgui loads nothing -> default layout.
            }
            return content.find("[Window]") == std::string::npos &&
                   content.find("[Docking]") == std::string::npos;
        }

        ImVec4 RgbToVec4(unsigned char r, unsigned char g, unsigned char b, float a = 1.0f)
        {
            return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
        }
#endif
    }

    bool EditorUI::LoadEditorFont()
    {
#if DX11_WITH_IMGUI
        // Anchor on the executable directory (CMake copies DejaVuSans.ttf
        // next to each target) instead of the process CWD, so the font is
        // found regardless of where the editor is launched from.
        const std::string fontPath = core::Paths::ExeDirectory() + "/DejaVuSans.ttf";
        if (!core::Paths::ResolveDataPath(fontPath).empty())
        {
            // ResolveDataPath returns the input unchanged when nothing
            // exists; only accept absolute candidates that actually exist.
            const std::filesystem::path candidate(fontPath);
            if (!std::filesystem::exists(candidate))
            {
                LOG_WARN("EditorUI", "LoadEditorFont", "font file not found: " + fontPath);
                return false;
            }

            // Glyph ranges are unnecessary with RendererHasTextures backends
            // (DX11 honors them); NULL keeps the full range default.
            ImFontConfig cfg{};
            cfg.SizePixels = 16.0f;
            ImFont* font = ImGui::GetIO().Fonts->AddFontFromFileTTF(
                fontPath.c_str(), cfg.SizePixels, &cfg, nullptr);
            if (font == nullptr)
            {
                LOG_WARN("EditorUI", "LoadEditorFont", "failed to load " + fontPath + "; keeping default font");
                return false;
            }

            // Extra sizes for small (13px) and large (19px) UI text.
            ImFontConfig smallCfg{};
            smallCfg.SizePixels = 13.0f;
            ImGui::GetIO().Fonts->AddFontFromFileTTF(
                fontPath.c_str(), smallCfg.SizePixels, &smallCfg, nullptr);
            ImFontConfig largeCfg{};
            largeCfg.SizePixels = 19.0f;
            ImGui::GetIO().Fonts->AddFontFromFileTTF(
                fontPath.c_str(), largeCfg.SizePixels, &largeCfg, nullptr);

            LOG_INFO("EditorUI", "LoadEditorFont", "loaded " + fontPath);
            return true;
        }
#endif
        return false;
    }

    void EditorUI::ApplyEditorTheme()
    {
#if DX11_WITH_IMGUI
        ImGuiStyle& style = ImGui::GetStyle();
        ImGui::StyleColorsDark();

        // ED-01 spec palette (exact values):
        // Background #282828, Panels #383838, Toolbar #353535,
        // Input fields #292929, Selection #365E91, Text #D5D5D5.
        const ImVec4 background = RgbToVec4(0x28, 0x28, 0x28);
        const ImVec4 panel = RgbToVec4(0x38, 0x38, 0x38);
        const ImVec4 toolbar = RgbToVec4(0x35, 0x35, 0x35);
        const ImVec4 input = RgbToVec4(0x29, 0x29, 0x29);
        const ImVec4 selection = RgbToVec4(0x36, 0x5E, 0x91);
        const ImVec4 text = RgbToVec4(0xD5, 0xD5, 0xD5);

        ImVec4* colors = style.Colors;
        colors[ImGuiCol_Text] = text;
        colors[ImGuiCol_TextDisabled] = ImVec4(text.x * 0.5f, text.y * 0.5f, text.z * 0.5f, text.w);
        colors[ImGuiCol_WindowBg] = panel;
        colors[ImGuiCol_ChildBg] = panel;
        colors[ImGuiCol_PopupBg] = panel;
        colors[ImGuiCol_Border] = ImVec4(background.x * 0.8f, background.y * 0.8f, background.z * 0.8f, 0.75f);
        colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        colors[ImGuiCol_FrameBg] = input;
        colors[ImGuiCol_FrameBgHovered] = ImVec4(
            input.x * 1.25f, input.y * 1.25f, input.z * 1.25f, input.w);
        colors[ImGuiCol_FrameBgActive] = ImVec4(
            input.x * 1.5f, input.y * 1.5f, input.z * 1.5f, input.w);
        colors[ImGuiCol_TitleBg] = toolbar;
        colors[ImGuiCol_TitleBgActive] = toolbar;
        colors[ImGuiCol_TitleBgCollapsed] = toolbar;
        colors[ImGuiCol_MenuBarBg] = toolbar;
        colors[ImGuiCol_ScrollbarBg] = background;
        colors[ImGuiCol_ScrollbarGrab] = ImVec4(background.x * 1.6f, background.y * 1.6f, background.z * 1.6f, 1.0f);
        colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(background.x * 2.0f, background.y * 2.0f, background.z * 2.0f, 1.0f);
        colors[ImGuiCol_ScrollbarGrabActive] = selection;
        colors[ImGuiCol_CheckMark] = selection;
        colors[ImGuiCol_SliderGrab] = selection;
        colors[ImGuiCol_SliderGrabActive] = selection;
        colors[ImGuiCol_Button] = ImVec4(
            panel.x * 1.25f, panel.y * 1.25f, panel.z * 1.25f, panel.w);
        colors[ImGuiCol_ButtonHovered] = ImVec4(
            panel.x * 1.55f, panel.y * 1.55f, panel.z * 1.55f, panel.w);
        colors[ImGuiCol_ButtonActive] = selection;
        colors[ImGuiCol_Header] = ImVec4(panel.x * 1.1f, panel.y * 1.1f, panel.z * 1.1f, 1.0f);
        colors[ImGuiCol_HeaderHovered] = selection;
        colors[ImGuiCol_HeaderActive] = selection;
        colors[ImGuiCol_Separator] = colors[ImGuiCol_Border];
        colors[ImGuiCol_ResizeGrip] = ImVec4(background.x * 1.6f, background.y * 1.6f, background.z * 1.6f, 0.5f);
        colors[ImGuiCol_ResizeGripHovered] = selection;
        colors[ImGuiCol_ResizeGripActive] = selection;
        colors[ImGuiCol_Tab] = toolbar;
        colors[ImGuiCol_TabHovered] = selection;
        // Tab bar unfocused: dimmed tabs stay dark, selected tab stays panel
        // colored. Both selected states draw an accent overline so the active
        // tab is identified even when the tab bar has no focus.
        colors[ImGuiCol_TabSelected] = panel;
        colors[ImGuiCol_TabSelectedOverline] = ImVec4(
            selection.x, selection.y, selection.z, 1.0f);
        colors[ImGuiCol_TabDimmed] = ImVec4(
            toolbar.x * 0.85f, toolbar.y * 0.85f, toolbar.z * 0.85f, 1.0f);
        colors[ImGuiCol_TabDimmedSelected] = panel;
        colors[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(
            selection.x, selection.y, selection.z, 0.85f);
        colors[ImGuiCol_DockingPreview] = ImVec4(selection.x, selection.y, selection.z, 0.7f);
        colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        colors[ImGuiCol_PlotLines] = selection;
        colors[ImGuiCol_PlotLinesHovered] = selection;
        colors[ImGuiCol_PlotHistogram] = selection;
        colors[ImGuiCol_PlotHistogramHovered] = selection;
        colors[ImGuiCol_TextSelectedBg] = selection;
        colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.35f);

        // Dark, compact, professional: no excessive rounding.
        style.WindowRounding = 2.0f;
        style.ChildRounding = 2.0f;
        style.FrameRounding = 2.0f;
        style.PopupRounding = 2.0f;
        style.ScrollbarRounding = 2.0f;
        style.GrabRounding = 2.0f;
        style.TabRounding = 2.0f;
        style.WindowPadding = ImVec2(8.0f, 8.0f);
        style.FramePadding = ImVec2(5.0f, 3.0f);
        style.ItemSpacing = ImVec2(6.0f, 4.0f);
        style.ItemInnerSpacing = ImVec2(4.0f, 4.0f);
        style.IndentSpacing = 18.0f;
        style.ScrollbarSize = 12.0f;
        style.GrabMinSize = 10.0f;
        // Refinement: thicker overline and a fixed tab-bar height make the
        // active tab unmistakable and keep tab bars aligned across docks.
        style.TabBarOverlineSize = 2.0f;
        style.TabBarBorderSize = 1.0f;
        style.WindowBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.TabBorderSize = 0.0f;
#endif
    }

    void EditorUI::BuildDefaultDockLayout()
    {
#if DX11_WITH_IMGUI
        // One-time default layout. Stable IDs; not rebuilt per frame.
        // T4: Dockspace occupies the region between toolbar (top) and status bar (bottom).
        // Proportions per spec (refined for the ED-01 distribution review):
        //   Hierarchy ~20% total width, left column, full height,
        //   Inspector ~25% right (full height),
        //   bottom region holding Project/Console/Tools as one tab node
        //   (25% height), spanning the full width of Hierarchy + Scene View
        //   (~75% total), Scene View as the central remainder.
        //
        // The dockspace node is created by DockSpace() in BeginFrame() with
        // the same ID. DockBuilderSplitNode/DockWindow only work BEFORE
        // DockSpace(), so we build on the first frame before DockSpace() has
        // consumed the ID.
        ImGui::DockBuilderRemoveNode(kDefaultDockspaceId);

        ImGuiID rootNode = ImGui::DockBuilderAddNode(
            kDefaultDockspaceId, ImGuiDockNodeFlags_DockSpace);

        // T4: Use the dockspace host window size (below toolbar, above status bar).
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImVec2 dockspaceSize(
            viewport->WorkSize.x,
            viewport->WorkSize.y - kToolbarHeight - kStatusBarHeight);
        ImGui::DockBuilderSetNodeSize(rootNode, dockspaceSize);

        // ED-01 refinement: split order matters. The bottom region must span
        // the full width of Hierarchy + Scene View, so the Down split has to
        // happen BEFORE the Left split:
        //   1. Right: Inspector (~25% of the full width), full height.
        //   2. Down: bottom tab node (25% of the remaining height), spanning
        //      the whole remaining width (Hierarchy + Scene View + Inspector
        //      columns); the Inspector docked above it keeps full height.
        //   3. Left: Hierarchy (~26.67% of the remaining width ~= 20% of the
        //      total width), full height of the remainder.
        ImGuiID rightId = ImGui::DockBuilderSplitNode(
            rootNode, ImGuiDir_Right, 0.25f, nullptr, &rootNode);
        ImGuiID bottomId = ImGui::DockBuilderSplitNode(
            rootNode, ImGuiDir_Down, 0.25f, nullptr, &rootNode);
        ImGuiID leftId = ImGui::DockBuilderSplitNode(
            rootNode, ImGuiDir_Left, 0.2667f, nullptr, &rootNode);

        ImGui::DockBuilderDockWindow(kHierarchyWindowName, leftId);
        ImGui::DockBuilderDockWindow(kInspectorWindowName, rightId);
        ImGui::DockBuilderDockWindow(kSceneWindowName, rootNode);
        // Project/Console/Tools share one bottom node: ImGui creates tab
        // windows automatically when windows dock into the same node. Dock
        // order determines the tab order.
        ImGui::DockBuilderDockWindow(kProjectWindowName, bottomId);
        ImGui::DockBuilderDockWindow(kConsoleWindowName, bottomId);
        ImGui::DockBuilderDockWindow(kToolsWindowName, bottomId);

        ImGui::DockBuilderFinish(kDefaultDockspaceId);
        // The tab bar exists but no tab is selected yet (selection happens in
        // DockNodeUpdateTabBar on the next frame). Request the Project tab to
        // be selected; EnsureProjectTabSelected() applies it once the node
        // graph is ready (first launch / Reset Layout only).
        pendingProjectTabSelect_ = true;
        defaultLayoutBuilt_ = true;
#endif
    }

    // Refinement: on first launch (and after Reset Layout) the bottom node's
    // tab bar is created empty; DockNodeUpdateTabBar defaults the selection to
    // Tabs.back() (Tools) on the first frame the tabs appear. To satisfy the
    // spec ("Project initially active"), pre-select the Project tab bar once
    // the dock node graph exists: DockNodeUpdateTabBar's recreated-tab-bar
    // branch then applies node->SelectedTabId (Project) instead of the default.
    // Runs only while pendingProjectTabSelect_ is set, so restored layouts
    // (ini) and later frame updates are untouched.
    void EditorUI::EnsureProjectTabSelected()
    {
#if DX11_WITH_IMGUI
        if (!pendingProjectTabSelect_)
        {
            return;
        }

        ImGuiWindow* projectWindow = ImGui::FindWindowByName(kProjectWindowName);
        if (projectWindow == nullptr)
        {
            return; // Panel not begun yet; retry next frame.
        }

        // The window binds to its dock node in BeginDocked() ->
        // DockContextBindNodeToWindow(), which runs after Begin() sets
        // LastFrameActive (imgui.cpp:8165). A window whose DockNode is still
        // null was created before the split graph was ready; wait.
        ImGuiDockNode* bottomNode = projectWindow->DockNode;
        if (bottomNode == nullptr)
        {
            return;
        }

        // Wait until all three bottom-node windows are bound, then select
        // the Project tab. DockNodeUpdateTabBar's recreated-tab-bar branch
        // applies node->SelectedTabId when the tab exists; the ini-restore
        // branch reads SelectedTabId back at load, so this write only affects
        // the default-layout first frames.
        int boundCount = 0;
        for (ImGuiWindow* window : bottomNode->Windows)
        {
            if (window != nullptr && window->DockNode == bottomNode)
            {
                ++boundCount;
            }
        }
        if (boundCount < 3)
        {
            return;
        }

        bottomNode->SelectedTabId = projectWindow->TabId;
        pendingProjectTabSelect_ = false;
#endif
    }

    bool EditorUI::GetCentralNodeRect(float* x, float* y, float* width, float* height) const
    {
        if (!hasCentralNodeRect_)
        {
            return false;
        }

        if (x)
        {
            *x = centralNodeX_;
        }
        if (y)
        {
            *y = centralNodeY_;
        }
        if (width)
        {
            *width = centralNodeWidth_;
        }
        if (height)
        {
            *height = centralNodeHeight_;
        }
        return true;
    }

    // T6: resolve %LOCALAPPDATA%/MLX/Engine/editor_layout.ini via
    // SHGetKnownFolderPath(FOLDERID_LocalAppData). Fallbacks:
    // GetEnvironmentVariable("LOCALAPPDATA"); last resort -> no ini
    // (ImGui default layout only). Never the exe dir (planning D4).
    std::string EditorUI::ResolveLayoutIniPath()
    {
        std::wstring localAppData;

        wchar_t* knownPath = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &knownPath)) &&
            knownPath != nullptr)
        {
            localAppData = knownPath;
            CoTaskMemFree(knownPath);
        }

        if (localAppData.empty())
        {
            wchar_t buffer[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
            if (length > 0 && length < MAX_PATH)
            {
                localAppData = buffer;
            }
        }

        if (localAppData.empty())
        {
            LOG_WARN("EditorUI", "ResolveLayoutIniPath",
                "LOCALAPPDATA could not be resolved; layout persistence disabled (default layout only).");
            return {};
        }

        std::string path = WideToUtf8(localAppData.c_str());
        if (path.empty())
        {
            return {};
        }
        if (path.back() != '\\' && path.back() != '/')
        {
            path += '\\';
        }
        path += kIniSubdir;
        path += '\\';
        path += kIniFileName;
        return path;
    }

    // T6: validate an existing ini file. Corrupt (no parseable sections) ->
    // warn + self-healing delete; imgui then starts with the default layout.
    bool EditorUI::ValidateIniFile(const std::string& path)
    {
        if (path.empty())
        {
            return false;
        }
        if (!IniFileLooksCorrupt(path))
        {
            return true;
        }

        LOG_WARN("EditorUI", "ValidateIniFile",
            "Layout ini appears corrupt or empty; discarding it and starting with the default layout.");
        DeleteFileA(path.c_str());
        return false;
    }

    // T6: arm io.IniFilename with the absolute LOCALAPPDATA path. Called from
    // Initialize() before any NewFrame; safe to re-arm on re-initialization
    // (OnReturnToProjectBrowser calls Shutdown + Initialize again).
    void EditorUI::ArmIniSettings()
    {
        layoutIniPath_ = ResolveLayoutIniPath();
        if (layoutIniPath_.empty())
        {
            ImGui::GetIO().IniFilename = nullptr;
            return;
        }

        if (!EnsureDirectoryForFile(layoutIniPath_))
        {
            LOG_WARN("EditorUI", "ArmIniSettings",
                "Could not create the ini directory (" + layoutIniPath_ +
                "); layout persistence disabled.");
            layoutIniPath_.clear();
            ImGui::GetIO().IniFilename = nullptr;
            return;
        }

        ValidateIniFile(layoutIniPath_);

        // imgui reads the file on the first frame (UpdateSettings,
        // imgui.cpp:16663) and auto-saves after IniSavingRate; explicit
        // saves happen in RebuildDockLayout() and Shutdown().
        ImGui::GetIO().IniFilename = layoutIniPath_.c_str();
        LOG_INFO("EditorUI", "ArmIniSettings", "Layout ini armed: " + layoutIniPath_);
    }

    // T6: persist the current layout. Safe no-op when the ini path is unset
    // or the ImGui context is gone (Shutdown may run twice via
    // OnReturnToProjectBrowser).
    void EditorUI::SaveIniSettingsToDisk() const
    {
#if DX11_WITH_IMGUI
        if (layoutIniPath_.empty())
        {
            return;
        }
        ImGui::SaveIniSettingsToDisk(layoutIniPath_.c_str());
#else
        (void)this;
#endif
    }

    bool EditorUI::Initialize(core::Window& window, renderer::IRenderContext& context)
    {
        window_ = &window;
        context_ = &context;
#if DX11_WITH_IMGUI
        if (context.GetBackendType() != renderer::RenderBackendType::DirectX11)
        {
            LOG_ERROR("EditorUI", "Initialize", "Current editor integration only supports DX11 backend.");
            return false;
        }

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

        // T6: override the CWD-relative default ini path with the absolute
        // LOCALAPPDATA path before the first NewFrame (UpdateSettings loads
        // it on the first frame, imgui.cpp:16663).
        ArmIniSettings();

        // Refinement: replace the pixelated default font with the bundled
        // DejaVu Sans TTF before the first NewFrame builds the atlas.
        LoadEditorFont();

        ApplyEditorTheme();
        ImGui_ImplWin32_Init(window.GetHandle());
        ImGui_ImplDX11_Init(
            static_cast<ID3D11Device*>(context.GetNativeDevice()),
            static_cast<ID3D11DeviceContext*>(context.GetNativeImmediateContext()));
#else
        LOG_WARN("EditorUI", "Initialize", "Dear ImGui not found in include path. Editor panels disabled.");
#endif
        return true;
    }

    void EditorUI::Shutdown()
    {
#if DX11_WITH_IMGUI
        // T6: persist the layout before tearing the ImGui context down.
        // SaveIniSettingsToDisk() resets SettingsDirtyTimer; imgui's
        // DestroyContext would also auto-save (imgui.cpp:4764) when the
        // ini was loaded, but we save explicitly to guarantee the file
        // reflects the final state even if nothing was marked dirty.
        SaveIniSettingsToDisk();
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        layoutIniPath_.clear();
#endif
    }

    void EditorUI::BeginFrame()
    {
#if DX11_WITH_IMGUI
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // T4: Draw menu bar at the very top (ImGui main menu bar system).
        DrawMenuBar();

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        
        // T4: Draw toolbar in a dedicated window at the top of the viewport.
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x, viewport->WorkPos.y));
        ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, kToolbarHeight));
        ImGui::SetNextWindowCollapsed(false, ImGuiCond_Always);
        
        ImGuiWindowFlags toolbarFlags = ImGuiWindowFlags_NoDecoration
            | ImGuiWindowFlags_NoNav
            | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoSavedSettings
            | ImGuiWindowFlags_NoBringToFrontOnFocus
            | ImGuiWindowFlags_NoFocusOnAppearing;
        
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
        ImGui::Begin("##Toolbar", nullptr, toolbarFlags);
        ImGui::PopStyleVar(2);
        
        DrawToolbar();
        
        ImGui::End();
        
        // T4: Dockspace host starts below the toolbar.
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + kToolbarHeight));
        ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, viewport->WorkSize.y - kToolbarHeight - kStatusBarHeight));
        ImGui::SetNextWindowViewport(viewport->ID);

        ImGuiWindowFlags hostFlags = ImGuiWindowFlags_NoDecoration
            | ImGuiWindowFlags_NoDocking
            | ImGuiWindowFlags_NoNavFocus
            | ImGuiWindowFlags_NoBringToFrontOnFocus
            | ImGuiWindowFlags_NoBackground;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.0f);
        ImGui::Begin("Editor Dockspace Host", nullptr, hostFlags);
        ImGui::PopStyleVar(2);

        ImGuiID dockspaceId = ImGui::DockSpace(
            kDefaultDockspaceId,
            ImVec2(0.0f, 0.0f),
            ImGuiDockNodeFlags_PassthruCentralNode);

        if (dockspaceId != 0 && !defaultLayoutBuilt_)
        {
            BuildDefaultDockLayout();
        }

        // Extract central node rect for the DX11 viewport.
        hasCentralNodeRect_ = false;
        if (ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(kDefaultDockspaceId))
        {
            centralNodeX_ = central->Pos.x;
            centralNodeY_ = central->Pos.y;
            centralNodeWidth_ = central->Size.x;
            centralNodeHeight_ = central->Size.y;
            hasCentralNodeRect_ = centralNodeWidth_ > 1.0f && centralNodeHeight_ > 1.0f;
        }

        ImGui::End();
#endif
    }

    // T4: request a dock layout rebuild; the layout is rebuilt on the next
    // BeginFrame (BuildDefaultDockLayout runs again).
    // T6 (D5): Reset Layout also clears the in-memory ini settings (window
    // positions + dock node graph) and rewrites the ini immediately so the
    // persisted state reflects the reset (observable criterion 3).
    void EditorUI::RebuildDockLayout()
    {
#if DX11_WITH_IMGUI
        ImGui::ClearIniSettings();
        ImGui::DockBuilderRemoveNode(kDefaultDockspaceId);
        defaultLayoutBuilt_ = false;
        // Refinement: after a reset the default layout is rebuilt on the next
        // frame; re-arm the first-launch Project tab selection so the rebuilt
        // bottom tab node also defaults to Project.
        pendingProjectTabSelect_ = true;
        SaveIniSettingsToDisk();
#endif
    }

    void EditorUI::Update(scene::Scene& scene, assets::AssetManager& assetManager, float dtSeconds)
    {
        (void)assetManager;
        
        // Get scene texture SRV from Dx11Context if available
        ID3D11ShaderResourceView* sceneTextureSRV = nullptr;
        if (context_ && context_->GetBackendType() == renderer::RenderBackendType::DirectX11)
        {
            // Dynamic cast to Dx11Context to access scene texture
            auto* dx11Context = static_cast<renderer::Dx11Context*>(context_);
            sceneTextureSRV = dx11Context->GetSceneTextureSRV();
        }
        
        const SceneViewFrameData viewData = sceneView_.Draw(sceneTextureSRV);
        if (viewData.hovered)
        {
            camera_.Update(viewData.cameraInput, dtSeconds);
        }

        hierarchy_.Draw(scene, selectedEntity_, commandHandler_);
        inspector_.Draw(scene, selectedEntity_);

#if DX11_WITH_IMGUI
        // Refinement (first launch / Reset Layout only): select the Project tab
        // of the bottom tab node as soon as its tab bar exists, so the dock
        // tab bar defaults to Project instead of the last window (Tools).
        EnsureProjectTabSelected();

        wantsCaptureMouse_ = ImGui::GetIO().WantCaptureMouse;
        wantsCaptureKeyboard_ = ImGui::GetIO().WantCaptureKeyboard;

        HandleKeyboardShortcuts(scene);

        // T4: menu bar is drawn by ImGui's main menu bar system.
        // T4: toolbar is drawn in BeginFrame() inside a dedicated window.
        // T4/T5: panels are drawn here (hierarchy, inspector, scene view, tools,
        //        project, console).

        if (ImGui::Begin("Project"))
        {
            projectPanel_.Draw(projectCallbacks_);
        }
        ImGui::End();

        if (ImGui::Begin("Console"))
        {
            consolePanel_.Draw();
        }
        ImGui::End();

        if (ImGui::Begin("Tools"))
        {
            if (ImGui::Button("Empty"))
            {
                selectedEntity_ = scene.FindEntity(scene.CreateObject(scene::SceneObjectType::Empty, "Empty"));
            }
            ImGui::SameLine();
            if (ImGui::Button("Camera"))
            {
                selectedEntity_ = scene.FindEntity(scene.CreateObject(scene::SceneObjectType::Camera, "Camera"));
            }
            ImGui::SameLine();
            if (ImGui::Button("Light"))
            {
                selectedEntity_ = scene.FindEntity(scene.CreateObject(scene::SceneObjectType::Light, "Light"));
            }
            ImGui::Separator();
            ImGui::Text("Mode");
            ImGui::SameLine();
            if (ImGui::RadioButton("Move", gizmo_.GetMode() == GizmoMode::Translate))
            {
                gizmo_.SetMode(GizmoMode::Translate);
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("Rotate", gizmo_.GetMode() == GizmoMode::Rotate))
            {
                gizmo_.SetMode(GizmoMode::Rotate);
            }
            ImGui::SameLine();
            if (ImGui::RadioButton("Scale", gizmo_.GetMode() == GizmoMode::Scale))
            {
                gizmo_.SetMode(GizmoMode::Scale);
            }
            ImGui::Checkbox("Local Space", &useLocalSpace_);
        }
        ImGui::End();
#endif

        GizmoInput gizmoInput{};
#if DX11_WITH_IMGUI
        gizmoInput.leftPressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        gizmoInput.leftHeld = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        gizmoInput.leftReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        gizmoInput.mouseDelta = viewData.cameraInput.mouseDelta;
        gizmoInput.localSpace = useLocalSpace_;
#endif
        gizmoInput.ndcX = viewData.ndcX;
        gizmoInput.ndcY = viewData.ndcY;
        gizmoInput.aspect = (viewData.viewportHeight > 0.0f) ? (viewData.viewportWidth / viewData.viewportHeight) : 1.0f;
        gizmo_.Update(scene, selectedEntity_, camera_, gizmoInput);

        DrawStatusBar();
        DrawNotifications(dtSeconds);

        // T5 refinement: Switch Project ImGui modal (drawn last so it is on top).
        DrawSwitchProjectModal();
    }

    void EditorUI::QueueNotification(const std::string& text, NotificationSeverity severity)
    {
        if (text.empty())
        {
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        notifications_.push_back(Notification{
            text,
            severity,
            now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<float>(kNotificationLifetimeSeconds))});
        while (notifications_.size() > kMaxNotifications)
        {
            notifications_.pop_front();
        }
    }

#if DX11_WITH_IMGUI
    namespace
    {
        ImVec4 SeverityColor(NotificationSeverity severity)
        {
            switch (severity)
            {
            case NotificationSeverity::Error:
                return ImVec4(0.92f, 0.34f, 0.34f, 1.0f);
            case NotificationSeverity::Warning:
                return ImVec4(0.95f, 0.78f, 0.30f, 1.0f);
            case NotificationSeverity::Info:
            default:
                return ImVec4(0.55f, 0.78f, 0.55f, 1.0f);
            }
        }
    }

    void EditorUI::DrawMenuBar()
    {
        if (!ImGui::BeginMainMenuBar())
        {
            return;
        }

        const bool hasHandler = static_cast<bool>(commandHandler_);
        auto dispatch = [this](EditorCommand command)
        {
            if (commandHandler_)
            {
                commandHandler_(command);
            }
        };
        // Helper: menu item that is enabled only when the handler exists.
        auto item = [&dispatch, hasHandler](const char* label) -> bool
        {
            return ImGui::MenuItem(label, nullptr, false, hasHandler);
        };
        auto disabledItem = [](const char* label, const char* reason)
        {
            ImGui::BeginDisabled();
            ImGui::MenuItem(label, nullptr, false, false);
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", reason);
            }
        };

        if (ImGui::BeginMenu("File"))
        {
            if (item("Save Scene"))
            {
                dispatch(EditorCommand::SaveScene);
            }
            ImGui::Separator();
            if (item("Switch Project"))
            {
                dispatch(EditorCommand::SwitchProject);
            }
            ImGui::Separator();
            if (item("Exit"))
            {
                dispatch(EditorCommand::Exit);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit"))
        {
            disabledItem("Undo", "Undo is not implemented yet.");
            disabledItem("Redo", "Redo is not implemented yet.");
            ImGui::Separator();
            if (item("Delete"))
            {
                dispatch(EditorCommand::DeleteSelected);
            }
            if (item("Duplicate"))
            {
                dispatch(EditorCommand::DuplicateSelected);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Assets"))
        {
            disabledItem("Import Asset", "Asset import is not implemented yet.");
            ImGui::Separator();
            if (item("Create Empty"))
            {
                dispatch(EditorCommand::CreateEmpty);
            }
            if (item("Create Camera"))
            {
                dispatch(EditorCommand::CreateCamera);
            }
            if (item("Create Light"))
            {
                dispatch(EditorCommand::CreateLight);
            }
            if (item("Create Mesh Object"))
            {
                dispatch(EditorCommand::CreateMeshObject);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("GameObject"))
        {
            if (item("Reset Transform"))
            {
                dispatch(EditorCommand::ResetTransform);
            }
            if (item("Focus Selected"))
            {
                dispatch(EditorCommand::FocusSelected);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Component"))
        {
            disabledItem("Add Component", "Component commands are not implemented yet.");
            disabledItem("Remove Component", "Component commands are not implemented yet.");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Tools"))
        {
            if (item("Reset Layout"))
            {
                dispatch(EditorCommand::ResetLayout);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window"))
        {
            disabledItem("Panels", "Panel management is not implemented yet.");
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help"))
        {
            if (item("About"))
            {
                dispatch(EditorCommand::About);
            }
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }

    void EditorUI::DrawToolbar()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 2.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));

        const bool hasHandler = static_cast<bool>(commandHandler_);
        auto dispatch = [this](EditorCommand command)
        {
            if (commandHandler_)
            {
                commandHandler_(command);
            }
        };

        const float startX = ImGui::GetCursorPosX();
        ImGui::SetCursorPosX(startX + 4.0f);

        // Save
        ImGui::BeginDisabled(!hasHandler);
        if (ImGui::Button("Save"))
        {
            dispatch(EditorCommand::SaveScene);
        }
        ImGui::EndDisabled();
        if (!hasHandler && ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Save Scene is unavailable.");
        }

        ImGui::SameLine();
        // Duplicate
        ImGui::BeginDisabled(!hasHandler || selectedEntity_ == ecs::kInvalidEntity);
        if (ImGui::Button("Duplicate"))
        {
            dispatch(EditorCommand::DuplicateSelected);
        }
        ImGui::EndDisabled();
        if (selectedEntity_ == ecs::kInvalidEntity && ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Select an entity first.");
        }

        ImGui::SameLine();
        // Delete
        ImGui::BeginDisabled(!hasHandler || selectedEntity_ == ecs::kInvalidEntity);
        if (ImGui::Button("Delete"))
        {
            dispatch(EditorCommand::DeleteSelected);
        }
        ImGui::EndDisabled();
        if (selectedEntity_ == ecs::kInvalidEntity && ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Select an entity first.");
        }

        ImGui::SameLine();
        ImGui::Separator();
        ImGui::SameLine();

        // Gizmo modes
        ImGui::BeginDisabled(!hasHandler);
        if (ImGui::Button("Move"))
        {
            gizmo_.SetMode(GizmoMode::Translate);
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::BeginDisabled(!hasHandler);
        if (ImGui::Button("Rotate"))
        {
            gizmo_.SetMode(GizmoMode::Rotate);
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::BeginDisabled(!hasHandler);
        if (ImGui::Button("Scale"))
        {
            gizmo_.SetMode(GizmoMode::Scale);
        }
        ImGui::EndDisabled();

        ImGui::PopStyleVar(2);
    }

    void EditorUI::DrawStatusBar()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 2.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, 1.0f));

        // T4: Full-width bottom strip anchored to the main viewport, below the dockspace.
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float barHeight = kStatusBarHeight;
        ImGui::SetNextWindowPos(
            ImVec2(viewport->WorkPos.x, viewport->WorkPos.y + viewport->WorkSize.y - barHeight),
            ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x, barHeight), ImGuiCond_Always);
        ImGui::SetNextWindowCollapsed(false, ImGuiCond_Always);

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration
            | ImGuiWindowFlags_NoNav
            | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoSavedSettings
            | ImGuiWindowFlags_NoBringToFrontOnFocus
            | ImGuiWindowFlags_NoFocusOnAppearing;

        if (ImGui::Begin("##StatusBar", nullptr, flags))
        {
            // Left: project / scene / dirty state.
            if (!statusBar_.projectPath.empty())
            {
                ImGui::Text("Project: %s", statusBar_.projectPath.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("|");
                ImGui::SameLine();
            }
            if (!statusBar_.sceneName.empty())
            {
                ImGui::Text("Scene: %s", statusBar_.sceneName.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("|");
                ImGui::SameLine();
            }
            ImGui::Text("%s", statusBar_.sceneDirty ? "Unsaved changes" : "Saved");

            // Right: selection.
            const float textWidth = ImGui::CalcTextSize(statusBar_.selectedName.empty() ? "No selection" : statusBar_.selectedName.c_str()).x;
            ImGui::SameLine(ImGui::GetWindowWidth() - textWidth - 16.0f);
            if (statusBar_.selectedName.empty())
            {
                ImGui::TextDisabled("No selection");
            }
            else
            {
                ImGui::Text("Selection: %s", statusBar_.selectedName.c_str());
            }
        }
        ImGui::End();

        ImGui::PopStyleVar(2);
    }

    void EditorUI::DrawNotifications(float dtSeconds)
    {
        const auto now = std::chrono::steady_clock::now();
        while (!notifications_.empty() && notifications_.front().expiresAt <= now)
        {
            notifications_.pop_front();
        }
        if (notifications_.empty())
        {
            return;
        }

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float width = 320.0f;
        const float padding = 8.0f;
        const float rowHeight = 32.0f;
        float yOffset = padding;

        for (auto it = notifications_.rbegin(); it != notifications_.rend(); ++it)
        {
            ImGui::SetNextWindowPos(
                ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - width - padding, viewport->WorkPos.y + yOffset),
                ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(width, rowHeight), ImGuiCond_Always);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.12f, 0.12f, 0.12f, 0.95f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 2.0f));
            ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration
                | ImGuiWindowFlags_NoNav
                | ImGuiWindowFlags_NoMove
                | ImGuiWindowFlags_NoSavedSettings
                | ImGuiWindowFlags_AlwaysAutoResize
                | ImGuiWindowFlags_NoBringToFrontOnFocus;
            ImGui::Begin("##Notification", nullptr, flags);
            ImGui::PushStyleColor(ImGuiCol_Text, SeverityColor(it->severity));
            ImGui::TextWrapped("%s", it->text.c_str());
            ImGui::PopStyleColor();
            ImGui::End();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            yOffset += rowHeight + 4.0f;
        }

        (void)dtSeconds;
    }

    void EditorUI::DrawSwitchProjectModal()
    {
#if DX11_WITH_IMGUI
        if (!switchProjectModalOpen_)
        {
            return;
        }

        // Themed modal centered on the main viewport. Business logic (scan,
        // create, delete, open) lives in EditorApplication; the UI only draws
        // widgets and dispatches requests via the command handler.
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(480.0f, 0.0f), ImGuiCond_Appearing);

        ImGuiWindowFlags modalFlags = ImGuiWindowFlags_NoResize
            | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoCollapse
            | ImGuiWindowFlags_NoSavedSettings;

        if (ImGui::Begin("Switch Project", nullptr, modalFlags))
        {
            ImGui::TextWrapped(
                "Switching projects will close the current scene. Unsaved "
                "changes are saved automatically before switching.");
            ImGui::Spacing();

            // Project list selection.
            ImGui::Text("Projects:");
            if (ImGui::BeginListBox("##projectList", ImVec2(-1.0f, 160.0f)))
            {
                for (int i = 0; i < static_cast<int>(projectModal_.projectNames.size()); ++i)
                {
                    const bool selected = (i == projectModal_.selectedProjectIndex);
                    if (ImGui::Selectable(projectModal_.projectNames[i].c_str(), selected))
                    {
                        projectModal_.selectedProjectIndex = i;
                    }
                }
                ImGui::EndListBox();
            }
            if (!projectModal_.projectNames.empty() &&
                projectModal_.selectedProjectIndex >= static_cast<int>(projectModal_.projectNames.size()))
            {
                projectModal_.selectedProjectIndex = -1;
            }

            ImGui::Spacing();

            // Create project row.
            ImGui::SetNextItemWidth(220.0f);
            const bool nameEdited = ImGui::InputText("New project name", projectNameBuffer_, sizeof(projectNameBuffer_));
            ImGui::SameLine();
            if (ImGui::Button("Create"))
            {
                pendingAction_ = SwitchProjectModalAction::CreateProject;
            }
            ImGui::SameLine();
            const bool hasSelection =
                projectModal_.selectedProjectIndex >= 0 &&
                projectModal_.selectedProjectIndex < static_cast<int>(projectModal_.projectNames.size());
            ImGui::BeginDisabled(!hasSelection);
            if (ImGui::Button("Delete"))
            {
                pendingAction_ = SwitchProjectModalAction::DeleteProject;
            }
            ImGui::EndDisabled();
            (void)nameEdited;

            // Inline error text (empty name, filesystem errors...).
            if (!modalError_.empty())
            {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.35f, 0.35f, 1.0f));
                ImGui::TextWrapped("%s", modalError_.c_str());
                ImGui::PopStyleColor();
            }

            ImGui::Spacing();
            ImGui::Separator();

            // Action buttons.
            ImGui::BeginDisabled(!hasSelection);
            if (ImGui::Button("Open"))
            {
                pendingAction_ = SwitchProjectModalAction::OpenProject;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                pendingAction_ = SwitchProjectModalAction::Cancel;
            }
        }
        ImGui::End();
#endif
    }

    void EditorUI::HandleKeyboardShortcuts(scene::Scene& scene)
    {
        if (wantsCaptureKeyboard_)
        {
            return;
        }

        auto dispatch = [this](EditorCommand command)
        {
            if (commandHandler_)
            {
                commandHandler_(command);
            }
        };

        if (ImGui::IsKeyPressed(ImGuiKey_W))
        {
            gizmo_.SetMode(GizmoMode::Translate);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_E))
        {
            gizmo_.SetMode(GizmoMode::Rotate);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_R))
        {
            gizmo_.SetMode(GizmoMode::Scale);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) && selectedEntity_ != ecs::kInvalidEntity)
        {
            if (commandHandler_)
            {
                dispatch(EditorCommand::DeleteSelected);
            }
            else
            {
                scene.DestroyObject(scene.GetObjectId(selectedEntity_));
                selectedEntity_ = ecs::kInvalidEntity;
            }
        }
        if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D) && selectedEntity_ != ecs::kInvalidEntity)
        {
            if (commandHandler_)
            {
                dispatch(EditorCommand::DuplicateSelected);
            }
            else
            {
                const scene::SceneObjectId duplicated = scene.DuplicateObject(scene.GetObjectId(selectedEntity_));
                selectedEntity_ = scene.FindEntity(duplicated);
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F) && selectedEntity_ != ecs::kInvalidEntity)
        {
            if (commandHandler_)
            {
                dispatch(EditorCommand::FocusSelected);
            }
            else
            {
                camera_.FocusOn(GetSelectionCenter(scene, selectedEntity_));
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_L))
        {
            useLocalSpace_ = !useLocalSpace_;
        }
    }
#endif

    void EditorUI::EndFrame()
    {
#if DX11_WITH_IMGUI
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
#endif
    }
}

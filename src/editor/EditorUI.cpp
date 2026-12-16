#include "editor/EditorUI.h"

#include <windows.h>

#include "core/Logger.h"
#include "editor/ImGuiSupport.h"
#include "renderer/Dx11Context.h"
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
        // Stable window names used for dock layout (T5 may add more).
        constexpr const char* kSceneWindowName = "Scene";
        constexpr const char* kHierarchyWindowName = "Hierarchy";
        constexpr const char* kInspectorWindowName = "Inspector";
        constexpr const char* kToolsWindowName = "Tools";
        constexpr ImGuiID kDefaultDockspaceId = 0x1E010001u;

        ImVec4 RgbToVec4(unsigned char r, unsigned char g, unsigned char b, float a = 1.0f)
        {
            return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
        }
#endif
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
        colors[ImGuiCol_Button] = panel;
        colors[ImGuiCol_ButtonHovered] = ImVec4(
            panel.x * 1.2f, panel.y * 1.2f, panel.z * 1.2f, panel.w);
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
        colors[ImGuiCol_TabSelected] = panel;
        colors[ImGuiCol_TabDimmed] = toolbar;
        colors[ImGuiCol_TabDimmedSelected] = panel;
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
        style.WindowBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.TabBorderSize = 0.0f;
#endif
    }

    void EditorUI::BuildDefaultDockLayout()
    {
#if DX11_WITH_IMGUI
        // One-time default layout. Stable IDs; not rebuilt per frame.
        // Proportions per spec:
        //   Hierarchy ~20% left, Inspector ~25% right,
        //   bottom region (Project/Console) reserved via Tools dock (25% height),
        //   Scene View central remainder.
        //
        // The dockspace node is created by DockSpace() in BeginFrame() with the
        // same ID. DockBuilderSplitNode/DockWindow only work BEFORE DockSpace(),
        // so we build on the first frame before DockSpace() has consumed the ID.
        ImGui::DockBuilderRemoveNode(kDefaultDockspaceId);

        ImGuiID rootNode = ImGui::DockBuilderAddNode(
            kDefaultDockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(rootNode, ImGui::GetMainViewport()->Size);

        // Split: left column (Hierarchy) and right remainder.
        ImGuiID leftId = ImGui::DockBuilderSplitNode(
            rootNode, ImGuiDir_Left, 0.20f, nullptr, &rootNode);
        // Split right remainder: right column (Inspector) and central remainder.
        ImGuiID rightId = ImGui::DockBuilderSplitNode(
            rootNode, ImGuiDir_Right, 0.25f, nullptr, &rootNode);
        // Split central remainder: bottom row (Tools placeholder for bottom region)
        // and top (Scene View).
        ImGuiID bottomId = ImGui::DockBuilderSplitNode(
            rootNode, ImGuiDir_Down, 0.25f, nullptr, &rootNode);

        ImGui::DockBuilderDockWindow(kHierarchyWindowName, leftId);
        ImGui::DockBuilderDockWindow(kInspectorWindowName, rightId);
        ImGui::DockBuilderDockWindow(kToolsWindowName, bottomId);
        ImGui::DockBuilderDockWindow(kSceneWindowName, rootNode);

        ImGui::DockBuilderFinish(kDefaultDockspaceId);
        defaultLayoutBuilt_ = true;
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
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
#endif
    }

    void EditorUI::BeginFrame()
    {
#if DX11_WITH_IMGUI
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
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

        hierarchy_.Draw(scene, selectedEntity_);
        inspector_.Draw(scene, selectedEntity_);

#if DX11_WITH_IMGUI
        wantsCaptureMouse_ = ImGui::GetIO().WantCaptureMouse;
        wantsCaptureKeyboard_ = ImGui::GetIO().WantCaptureKeyboard;

        if (!wantsCaptureKeyboard_)
        {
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
                scene.DestroyObject(scene.GetObjectId(selectedEntity_));
                selectedEntity_ = ecs::kInvalidEntity;
            }
            if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D) && selectedEntity_ != ecs::kInvalidEntity)
            {
                const scene::SceneObjectId duplicated = scene.DuplicateObject(scene.GetObjectId(selectedEntity_));
                selectedEntity_ = scene.FindEntity(duplicated);
            }
            if (ImGui::IsKeyPressed(ImGuiKey_F) && selectedEntity_ != ecs::kInvalidEntity)
            {
                camera_.FocusOn(GetSelectionCenter(scene, selectedEntity_));
            }
            if (ImGui::IsKeyPressed(ImGuiKey_L))
            {
                useLocalSpace_ = !useLocalSpace_;
            }
        }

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
    }

    void EditorUI::EndFrame()
    {
#if DX11_WITH_IMGUI
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
#endif
    }
}

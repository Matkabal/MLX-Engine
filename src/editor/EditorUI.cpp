#include "editor/EditorUI.h"

#include <windows.h>

#include "core/Logger.h"
#include "editor/ImGuiSupport.h"
#include "scene/components/NameComponent.h"
#include "scene/components/TransformComponent.h"

#if DX11_WITH_IMGUI
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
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

        ImGui::StyleColorsDark();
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

#endif
    }

    void EditorUI::Update(scene::Scene& scene, assets::AssetManager& assetManager, float dtSeconds)
    {
        (void)assetManager;
        const SceneViewFrameData viewData = sceneView_.Draw();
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

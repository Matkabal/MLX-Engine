#include "editor/InspectorPanel.h"

#include "scene/components/CameraComponent.h"
#include "scene/components/LightComponent.h"
#include "scene/components/MaterialComponent.h"
#include "scene/components/MeshRendererComponent.h"
#include "scene/components/NameComponent.h"
#include "scene/components/SceneObjectComponent.h"
#include "scene/components/TransformComponent.h"

#if DX11_WITH_IMGUI
#include "imgui.h"
#endif

namespace editor
{
    void InspectorPanel::Draw(scene::Scene& scene, ecs::Entity selectedEntity)
    {
#if DX11_WITH_IMGUI
        if (!ImGui::Begin("Inspector"))
        {
            ImGui::End();
            return;
        }

        if (selectedEntity == ecs::kInvalidEntity || !scene.Entities().IsAlive(selectedEntity))
        {
            ImGui::TextUnformatted("Select an entity.");
            ImGui::End();
            return;
        }

        ImGui::Text("Entity: %u", static_cast<unsigned int>(selectedEntity));
        if (const auto* object = scene.Components().Get<scene::SceneObjectComponent>(selectedEntity))
        {
            ImGui::Text("Object Id: %llu", static_cast<unsigned long long>(object->id));
        }

        if (auto* name = scene.Components().Get<scene::NameComponent>(selectedEntity))
        {
            char nameBuffer[128]{};
            const size_t count = (name->value.size() < sizeof(nameBuffer) - 1u) ? name->value.size() : (sizeof(nameBuffer) - 1u);
            for (size_t i = 0; i < count; ++i)
            {
                nameBuffer[i] = name->value[i];
            }
            if (ImGui::InputText("Name", nameBuffer, sizeof(nameBuffer)))
            {
                name->value = nameBuffer;
                if (dirtyCallback_) dirtyCallback_();
            }
        }
        else if (ImGui::Button("Add NameComponent"))
        {
            scene.Components().Add<scene::NameComponent>(selectedEntity, scene::NameComponent{"Entity"});
            if (dirtyCallback_) dirtyCallback_();
        }

        if (auto* transform = scene.Components().Get<scene::TransformComponent>(selectedEntity))
        {
            if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
            {
                bool changed = false;
                if (ImGui::DragFloat3("Position", &transform->local.position.x, 0.05f)) changed = true;
                if (ImGui::DragFloat3("Rotation", &transform->local.rotationRadians.x, 0.02f)) changed = true;
                if (ImGui::DragFloat3("Scale", &transform->local.scale.x, 0.02f)) changed = true;
                if (changed && dirtyCallback_) dirtyCallback_();
            }
        }

        if (auto* camera = scene.Components().Get<scene::CameraComponent>(selectedEntity))
        {
            if (ImGui::CollapsingHeader("CameraComponent", ImGuiTreeNodeFlags_DefaultOpen))
            {
                bool changed = false;
                if (ImGui::DragFloat("FOV", &camera->fovRadians, 0.01f, 0.2f, 2.6f)) changed = true;
                if (ImGui::DragFloat("Near", &camera->nearPlane, 0.01f, 0.01f, 10.0f)) changed = true;
                if (ImGui::DragFloat("Far", &camera->farPlane, 1.0f, 1.0f, 5000.0f)) changed = true;
                if (ImGui::Checkbox("Primary", &camera->primary)) changed = true;
                if (changed && dirtyCallback_) dirtyCallback_();
            }
        }

        if (auto* light = scene.Components().Get<scene::LightComponent>(selectedEntity))
        {
            if (ImGui::CollapsingHeader("LightComponent", ImGuiTreeNodeFlags_DefaultOpen))
            {
                bool changed = false;
                int type = static_cast<int>(light->type);
                if (ImGui::Combo("Type", &type, "Directional\0Point\0"))
                {
                    light->type = static_cast<scene::LightType>(type);
                    changed = true;
                }
                if (ImGui::ColorEdit3("Color", &light->color.x)) changed = true;
                if (ImGui::DragFloat("Intensity", &light->intensity, 0.05f, 0.0f, 100.0f)) changed = true;
                if (ImGui::DragFloat("Range", &light->range, 0.1f, 0.1f, 1000.0f)) changed = true;
                if (changed && dirtyCallback_) dirtyCallback_();
            }
        }

        if (auto* mesh = scene.Components().Get<scene::MeshRendererComponent>(selectedEntity))
        {
            if (ImGui::CollapsingHeader("MeshComponent", ImGuiTreeNodeFlags_DefaultOpen))
            {
                bool changed = false;
                ImGui::Text("Asset: %s", mesh->assetPath.c_str());
                if (ImGui::DragInt("Mesh Index", &mesh->meshIndex, 1.0f, -1, 1024)) changed = true;
                if (ImGui::DragInt("Primitive Index", &mesh->primitiveIndex, 1.0f, -1, 1024)) changed = true;
                if (ImGui::Checkbox("Visible", &mesh->visible)) changed = true;
                if (changed && dirtyCallback_) dirtyCallback_();
                if (ImGui::Button("Remove MeshComponent"))
                {
                    scene.Components().Remove<scene::MeshRendererComponent>(selectedEntity);
                    if (dirtyCallback_) dirtyCallback_();
                }
            }
        }
        else if (ImGui::Button("Add MeshComponent"))
        {
            scene.Components().Add<scene::MeshRendererComponent>(selectedEntity, scene::MeshRendererComponent{});
            if (dirtyCallback_) dirtyCallback_();
        }

        if (auto* material = scene.Components().Get<scene::MaterialComponent>(selectedEntity))
        {
            if (ImGui::CollapsingHeader("MaterialComponent", ImGuiTreeNodeFlags_DefaultOpen))
            {
                char materialId[128]{};
                const std::string& src = material->materialId;
                const size_t count = (src.size() < sizeof(materialId) - 1u) ? src.size() : (sizeof(materialId) - 1u);
                for (size_t i = 0; i < count; ++i)
                {
                    materialId[i] = src[i];
                }
                bool changed = false;
                if (ImGui::InputText("Material", materialId, sizeof(materialId)))
                {
                    material->materialId = materialId;
                    changed = true;
                }
                if (changed && dirtyCallback_) dirtyCallback_();
                if (ImGui::Button("Remove MaterialComponent"))
                {
                    scene.Components().Remove<scene::MaterialComponent>(selectedEntity);
                    if (dirtyCallback_) dirtyCallback_();
                }
            }
        }
        else if (ImGui::Button("Add MaterialComponent"))
        {
            scene.Components().Add<scene::MaterialComponent>(selectedEntity, scene::MaterialComponent{});
            if (dirtyCallback_) dirtyCallback_();
        }

        ImGui::End();
#else
        (void)scene;
        (void)selectedEntity;
#endif
    }
}

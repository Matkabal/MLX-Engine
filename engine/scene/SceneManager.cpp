#include "engine/scene/SceneManager.h"

#include <filesystem>

namespace scene
{
    void SceneManager::NormalizeLegacySceneObjects(std::vector<assets::SceneObjectSpec>& objects)
    {
        scene::SceneObjectId nextId = 1;
        for (auto& spec : objects)
        {
            if (spec.id == scene::kInvalidSceneObjectId)
            {
                spec.id = nextId++;
            }
            else if (spec.id >= nextId)
            {
                nextId = spec.id + 1;
            }

            if (spec.type == scene::SceneObjectType::Mesh && spec.name.empty() && !spec.assetPath.empty())
            {
                spec.name = std::filesystem::path(spec.assetPath).stem().string();
            }
        }
    }

    bool SceneManager::LoadScene(const std::string& scenePath, std::string* outError)
    {
        std::vector<assets::SceneObjectSpec> objects;
        if (!assets::SceneRepository::LoadScene(scenePath, objects, outError))
        {
            return false;
        }

        NormalizeLegacySceneObjects(objects);

        scene_.Clear();
        for (const auto& obj : objects)
        {
            const std::string objectName = obj.name.empty()
                ? (obj.assetPath.empty() ? "Entity" : std::filesystem::path(obj.assetPath).stem().string())
                : obj.name;

            if (obj.type == scene::SceneObjectType::Mesh)
            {
                const scene::SceneObjectId objectId = scene_.CreateMeshObject(
                    obj.assetPath,
                    obj.meshIndex,
                    obj.primitiveIndex,
                    obj.transform,
                    objectName,
                    scene::kInvalidSceneObjectId,
                    obj.id);
                const ecs::Entity entity = scene_.FindEntity(objectId);
                if (auto* mesh = scene_.Components().Get<scene::MeshRendererComponent>(entity))
                {
                    mesh->visible = obj.visible;
                }
            }
            else
            {
                const scene::SceneObjectId objectId = scene_.CreateObject(
                    obj.type,
                    objectName,
                    scene::kInvalidSceneObjectId,
                    obj.id);
                const ecs::Entity entity = scene_.FindEntity(objectId);
                if (auto* transform = scene_.Components().Get<scene::TransformComponent>(entity))
                {
                    transform->local = obj.transform;
                }
                if (auto* camera = scene_.Components().Get<scene::CameraComponent>(entity))
                {
                    camera->fovRadians = obj.camera.fovRadians;
                    camera->nearPlane = obj.camera.nearPlane;
                    camera->farPlane = obj.camera.farPlane;
                    camera->primary = obj.camera.primary;
                }
                if (auto* light = scene_.Components().Get<scene::LightComponent>(entity))
                {
                    light->type = obj.light.type;
                    light->color = obj.light.color;
                    light->intensity = obj.light.intensity;
                    light->range = obj.light.range;
                }
            }
        }

        for (const auto& obj : objects)
        {
            if (obj.parentId != scene::kInvalidSceneObjectId)
            {
                scene_.ReparentObject(obj.id, obj.parentId);
            }
        }

        EnsureFallbackScene();
        return true;
    }

    bool SceneManager::SaveScene(const std::string& scenePath, std::string* outError) const
    {
        const auto objects = scene_.ExportSceneObjects();
        return assets::SceneRepository::SaveScene(scenePath, objects, outError);
    }

    void SceneManager::Clear()
    {
        scene_.Clear();
    }

    SceneObjectId SceneManager::InstantiateMeshObject(const std::string& assetFileName, const math::Transform& rootTransform)
    {
        const std::string name = std::filesystem::path(assetFileName).stem().string();
        return scene_.CreateMeshObject(assetFileName, -1, -1, rootTransform, name);
    }

    bool SceneManager::DestroySelectedEntity(ecs::Entity entity)
    {
        if (entity == ecs::kInvalidEntity)
        {
            return false;
        }

        return scene_.DestroyObject(scene_.GetObjectId(entity));
    }

    void SceneManager::EnsureFallbackScene()
    {
        if (scene_.BuildRenderList().empty())
        {
            scene_.CreateMeshObject("triangle.gltf", -1, -1, math::Transform{}, "triangle");
        }
    }
}

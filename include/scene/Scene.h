#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "assets/SceneRepository.h"
#include "ecs/ComponentSystem.h"
#include "ecs/EntityManager.h"
#include "math/mat4.h"
#include "scene/components/CameraComponent.h"
#include "scene/components/LightComponent.h"
#include "scene/components/MeshRendererComponent.h"
#include "scene/components/NameComponent.h"
#include "scene/components/SceneObjectComponent.h"
#include "scene/components/TransformComponent.h"
#include "scene/systems/TransformSystem.h"

namespace scene
{
    struct RenderEntity
    {
        ecs::Entity entity = ecs::kInvalidEntity;
        SceneObjectId objectId = kInvalidSceneObjectId;
        std::string assetPath;
        int meshIndex = -1;
        int primitiveIndex = -1;
        math::Mat4 world = math::Identity();
    };

    class Scene
    {
    public:
        Scene();

        ecs::Entity CreateEntity();
        bool DestroyEntity(ecs::Entity entity);

        SceneObjectId CreateObject(
            SceneObjectType type,
            const std::string& name,
            SceneObjectId parentId = kInvalidSceneObjectId,
            SceneObjectId preferredId = kInvalidSceneObjectId);
        SceneObjectId CreateMeshObject(
            const std::string& assetPath,
            int meshIndex,
            int primitiveIndex,
            const math::Transform& transform,
            const std::string& name,
            SceneObjectId parentId = kInvalidSceneObjectId,
            SceneObjectId preferredId = kInvalidSceneObjectId);
        bool DestroyObject(SceneObjectId objectId);
        bool ReparentObject(SceneObjectId objectId, SceneObjectId newParentId);
        SceneObjectId DuplicateObject(SceneObjectId objectId, SceneObjectId newParentId = kInvalidSceneObjectId);

        void Clear();
        void Update();
        std::vector<RenderEntity> BuildRenderList() const;
        std::vector<assets::SceneObjectSpec> ExportSceneObjects() const;

        SceneObjectId GetObjectId(ecs::Entity entity) const;
        ecs::Entity FindEntity(SceneObjectId objectId) const;
        SceneObjectType GetObjectType(ecs::Entity entity) const;
        std::vector<ecs::Entity> GetRootEntities() const;
        std::vector<ecs::Entity> GetChildEntities(ecs::Entity parent) const;
        std::vector<SceneObjectId> GetRootObjectIds() const;
        bool IsObjectAlive(SceneObjectId objectId) const;

        ecs::EntityManager& Entities() { return entities_; }
        const ecs::EntityManager& Entities() const { return entities_; }
        ecs::ComponentSystem& Components() { return components_; }
        const ecs::ComponentSystem& Components() const { return components_; }

    private:
        SceneObjectId AllocateObjectId(SceneObjectId preferredId);
        void RegisterObject(ecs::Entity entity, SceneObjectId objectId);
        void DestroyEntityRecursive(ecs::Entity entity);
        ecs::Entity DuplicateEntityRecursive(ecs::Entity source, ecs::Entity newParent);

    private:
        ecs::EntityManager entities_{};
        ecs::ComponentSystem components_;
        TransformSystem transformSystem_{};
        SceneObjectId nextObjectId_ = 1;
        std::unordered_map<SceneObjectId, ecs::Entity> objectToEntity_{};
        std::unordered_map<ecs::Entity, SceneObjectId> entityToObject_{};
    };
}

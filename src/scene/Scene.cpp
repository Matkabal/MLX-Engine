#include "scene/Scene.h"

#include <algorithm>

#include "core/Logger.h"

namespace scene
{
    namespace
    {
        const char* ToTypeName(SceneObjectType type)
        {
            switch (type)
            {
            case SceneObjectType::Mesh:
                return "Mesh";
            case SceneObjectType::Camera:
                return "Camera";
            case SceneObjectType::Light:
                return "Light";
            case SceneObjectType::Empty:
            default:
                return "Empty";
            }
        }
    }

    Scene::Scene()
        : components_(entities_)
    {
        LOG_METHOD("Scene", "Scene");
    }

    ecs::Entity Scene::CreateEntity()
    {
        LOG_METHOD("Scene", "CreateEntity");
        return entities_.Create();
    }

    bool Scene::DestroyEntity(ecs::Entity entity)
    {
        LOG_METHOD("Scene", "DestroyEntity");
        if (!entities_.Destroy(entity))
        {
            return false;
        }

        const auto idIt = entityToObject_.find(entity);
        if (idIt != entityToObject_.end())
        {
            objectToEntity_.erase(idIt->second);
            entityToObject_.erase(idIt);
        }

        components_.OnEntityDestroyed(entity);

        auto* trStorage = components_.TryGetStorage<TransformComponent>();
        if (trStorage)
        {
            for (auto& child : trStorage->Components())
            {
                if (child.parent == entity)
                {
                    child.parent = ecs::kInvalidEntity;
                }
            }
        }
        return true;
    }

    SceneObjectId Scene::CreateObject(
        SceneObjectType type,
        const std::string& name,
        SceneObjectId parentId,
        SceneObjectId preferredId)
    {
        // Validate the parent BEFORE allocating anything: an unresolvable or
        // dead parent must never create a dead dependency (REQ-002; the same
        // rejection semantics as ReparentObject).
        const ecs::Entity parentEntity = FindEntity(parentId);
        if (parentId != kInvalidSceneObjectId
            && (parentEntity == ecs::kInvalidEntity || !entities_.IsAlive(parentEntity)))
        {
            LOG_ERROR("Scene", "CreateObject",
                      "rejected: parent object id is unresolvable or its entity is dead");
            return kInvalidSceneObjectId;
        }

        const ecs::Entity entity = CreateEntity();
        const SceneObjectId objectId = AllocateObjectId(preferredId);
        RegisterObject(entity, objectId);

        components_.Add<SceneObjectComponent>(entity, SceneObjectComponent{objectId, type});
        components_.Add<NameComponent>(entity, NameComponent{name.empty() ? ToTypeName(type) : name});

        TransformComponent transform{};
        if (parentId != kInvalidSceneObjectId)
        {
            transform.parent = parentEntity;
        }
        components_.Add<TransformComponent>(entity, transform);

        if (type == SceneObjectType::Camera)
        {
            components_.Add<CameraComponent>(entity, CameraComponent{});
        }
        else if (type == SceneObjectType::Light)
        {
            components_.Add<LightComponent>(entity, LightComponent{});
        }
        return objectId;
    }

    SceneObjectId Scene::CreateMeshObject(
        const std::string& assetPath,
        int meshIndex,
        int primitiveIndex,
        const math::Transform& transform,
        const std::string& name,
        SceneObjectId parentId,
        SceneObjectId preferredId)
    {
        const SceneObjectId objectId = CreateObject(SceneObjectType::Mesh, name, parentId, preferredId);
        const ecs::Entity entity = FindEntity(objectId);
        if (entity == ecs::kInvalidEntity)
        {
            return kInvalidSceneObjectId;
        }

        if (auto* tc = components_.Get<TransformComponent>(entity))
        {
            tc->local = transform;
        }
        components_.Add<MeshRendererComponent>(entity, MeshRendererComponent{assetPath, meshIndex, primitiveIndex, true});
        return objectId;
    }

    bool Scene::DestroyObject(SceneObjectId objectId)
    {
        const ecs::Entity entity = FindEntity(objectId);
        if (entity == ecs::kInvalidEntity)
        {
            return false;
        }
        DestroyEntityRecursive(entity);
        return true;
    }

    bool Scene::ReparentObject(SceneObjectId objectId, SceneObjectId newParentId)
    {
        const ecs::Entity entity = FindEntity(objectId);
        if (entity == ecs::kInvalidEntity)
        {
            return false;
        }

        auto* transform = components_.Get<TransformComponent>(entity);
        if (!transform)
        {
            return false;
        }

        if (newParentId == kInvalidSceneObjectId)
        {
            transform->parent = ecs::kInvalidEntity;
            return true;
        }

        const ecs::Entity newParent = FindEntity(newParentId);
        if (newParent == ecs::kInvalidEntity || newParent == entity)
        {
            return false;
        }

        for (ecs::Entity cursor = newParent; cursor != ecs::kInvalidEntity;)
        {
            if (cursor == entity)
            {
                return false;
            }
            const auto* cursorTransform = components_.Get<TransformComponent>(cursor);
            cursor = cursorTransform ? cursorTransform->parent : ecs::kInvalidEntity;
        }

        transform->parent = newParent;
        return true;
    }

    SceneObjectId Scene::DuplicateObject(SceneObjectId objectId, SceneObjectId newParentId)
    {
        const ecs::Entity source = FindEntity(objectId);
        if (source == ecs::kInvalidEntity)
        {
            return kInvalidSceneObjectId;
        }

        const ecs::Entity newParent = FindEntity(newParentId);
        const ecs::Entity copy = DuplicateEntityRecursive(source, newParent);
        return GetObjectId(copy);
    }

    void Scene::Clear()
    {
        LOG_METHOD("Scene", "Clear");
        objectToEntity_.clear();
        entityToObject_.clear();
        nextObjectId_ = 1;
        components_.Clear();
        entities_.Clear();
    }

    void Scene::Update()
    {
        transformSystem_.Update(components_);
    }

    std::vector<RenderEntity> Scene::BuildRenderList() const
    {
        std::vector<RenderEntity> out;
        const auto* meshStorage = components_.TryGetStorage<MeshRendererComponent>();
        if (!meshStorage)
        {
            return out;
        }

        const auto& entities = meshStorage->Entities();
        const auto& meshes = meshStorage->Components();
        out.reserve(meshes.size());

        for (size_t i = 0; i < meshes.size(); ++i)
        {
            const auto& mesh = meshes[i];
            if (!mesh.visible || mesh.assetPath.empty())
            {
                continue;
            }

            RenderEntity item{};
            item.entity = entities[i];
            item.objectId = GetObjectId(item.entity);
            item.assetPath = mesh.assetPath;
            item.meshIndex = mesh.meshIndex;
            item.primitiveIndex = mesh.primitiveIndex;

            const auto* transform = components_.Get<TransformComponent>(item.entity);
            if (transform)
            {
                item.world = transform->world;
            }
            out.push_back(std::move(item));
        }

        return out;
    }

    std::vector<assets::SceneObjectSpec> Scene::ExportSceneObjects() const
    {
        std::vector<assets::SceneObjectSpec> out;
        const auto* objectStorage = components_.TryGetStorage<SceneObjectComponent>();
        if (!objectStorage)
        {
            return out;
        }

        const auto& entities = objectStorage->Entities();
        const auto& objects = objectStorage->Components();
        out.reserve(objects.size());

        for (size_t i = 0; i < objects.size(); ++i)
        {
            assets::SceneObjectSpec spec{};
            const ecs::Entity entity = entities[i];
            const SceneObjectComponent& object = objects[i];
            spec.id = object.id;
            spec.type = object.type;

            if (const auto* name = components_.Get<NameComponent>(entity))
            {
                spec.name = name->value;
            }

            if (const auto* transform = components_.Get<TransformComponent>(entity))
            {
                spec.transform = transform->local;
                spec.parentId = GetObjectId(transform->parent);
            }

            if (const auto* mesh = components_.Get<MeshRendererComponent>(entity))
            {
                spec.assetPath = mesh->assetPath;
                spec.meshIndex = mesh->meshIndex;
                spec.primitiveIndex = mesh->primitiveIndex;
                spec.visible = mesh->visible;
            }

            if (const auto* camera = components_.Get<CameraComponent>(entity))
            {
                spec.camera.fovRadians = camera->fovRadians;
                spec.camera.nearPlane = camera->nearPlane;
                spec.camera.farPlane = camera->farPlane;
                spec.camera.primary = camera->primary;
            }

            if (const auto* light = components_.Get<LightComponent>(entity))
            {
                spec.light.type = light->type;
                spec.light.color = light->color;
                spec.light.intensity = light->intensity;
                spec.light.range = light->range;
            }

            out.push_back(std::move(spec));
        }

        return out;
    }

    SceneObjectId Scene::GetObjectId(ecs::Entity entity) const
    {
        const auto it = entityToObject_.find(entity);
        if (it == entityToObject_.end())
        {
            return kInvalidSceneObjectId;
        }
        return it->second;
    }

    ecs::Entity Scene::FindEntity(SceneObjectId objectId) const
    {
        const auto it = objectToEntity_.find(objectId);
        if (it == objectToEntity_.end())
        {
            return ecs::kInvalidEntity;
        }
        return it->second;
    }

    SceneObjectType Scene::GetObjectType(ecs::Entity entity) const
    {
        const auto* object = components_.Get<SceneObjectComponent>(entity);
        return object ? object->type : SceneObjectType::Empty;
    }

    std::vector<ecs::Entity> Scene::GetRootEntities() const
    {
        std::vector<ecs::Entity> roots;
        const auto* storage = components_.TryGetStorage<TransformComponent>();
        if (!storage)
        {
            return roots;
        }

        const auto& entities = storage->Entities();
        const auto& transforms = storage->Components();
        for (size_t i = 0; i < entities.size(); ++i)
        {
            if (transforms[i].parent == ecs::kInvalidEntity || !entities_.IsAlive(transforms[i].parent))
            {
                roots.push_back(entities[i]);
            }
        }
        return roots;
    }

    std::vector<ecs::Entity> Scene::GetChildEntities(ecs::Entity parent) const
    {
        std::vector<ecs::Entity> children;
        const auto* storage = components_.TryGetStorage<TransformComponent>();
        if (!storage)
        {
            return children;
        }

        const auto& entities = storage->Entities();
        const auto& transforms = storage->Components();
        for (size_t i = 0; i < entities.size(); ++i)
        {
            if (transforms[i].parent == parent)
            {
                children.push_back(entities[i]);
            }
        }
        return children;
    }

    std::vector<SceneObjectId> Scene::GetRootObjectIds() const
    {
        std::vector<SceneObjectId> roots;
        for (ecs::Entity entity : GetRootEntities())
        {
            roots.push_back(GetObjectId(entity));
        }
        return roots;
    }

    bool Scene::IsObjectAlive(SceneObjectId objectId) const
    {
        const ecs::Entity entity = FindEntity(objectId);
        return entity != ecs::kInvalidEntity && entities_.IsAlive(entity);
    }

    SceneObjectId Scene::AllocateObjectId(SceneObjectId preferredId)
    {
        if (preferredId != kInvalidSceneObjectId && objectToEntity_.find(preferredId) == objectToEntity_.end())
        {
            nextObjectId_ = std::max(nextObjectId_, preferredId + 1);
            return preferredId;
        }

        const SceneObjectId id = nextObjectId_;
        ++nextObjectId_;
        return id;
    }

    void Scene::RegisterObject(ecs::Entity entity, SceneObjectId objectId)
    {
        objectToEntity_[objectId] = entity;
        entityToObject_[entity] = objectId;
    }

    void Scene::DestroyEntityRecursive(ecs::Entity entity)
    {
        for (ecs::Entity child : GetChildEntities(entity))
        {
            DestroyEntityRecursive(child);
        }
        DestroyEntity(entity);
    }

    ecs::Entity Scene::DuplicateEntityRecursive(ecs::Entity source, ecs::Entity newParent)
    {
        const SceneObjectType type = GetObjectType(source);
        std::string newName = "Entity";
        if (const auto* name = components_.Get<NameComponent>(source))
        {
            newName = name->value + " Copy";
        }

        const SceneObjectId newObjectId = CreateObject(type, newName);
        const ecs::Entity copy = FindEntity(newObjectId);
        if (copy == ecs::kInvalidEntity)
        {
            return ecs::kInvalidEntity;
        }

        if (auto* dstTransform = components_.Get<TransformComponent>(copy))
        {
            if (const auto* srcTransform = components_.Get<TransformComponent>(source))
            {
                dstTransform->local = srcTransform->local;
            }
            dstTransform->parent = newParent;
        }

        if (const auto* srcMesh = components_.Get<MeshRendererComponent>(source))
        {
            components_.Add<MeshRendererComponent>(copy, *srcMesh);
        }
        if (const auto* srcCamera = components_.Get<CameraComponent>(source))
        {
            components_.Add<CameraComponent>(copy, *srcCamera);
        }
        if (const auto* srcLight = components_.Get<LightComponent>(source))
        {
            components_.Add<LightComponent>(copy, *srcLight);
        }

        for (ecs::Entity child : GetChildEntities(source))
        {
            DuplicateEntityRecursive(child, copy);
        }

        return copy;
    }
}

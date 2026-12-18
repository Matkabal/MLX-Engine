#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <typeindex>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/ecs/ComponentMask.h"
#include "engine/ecs/ComponentTypeRegistry.h"
#include "engine/ecs/EntityHandle.h"
#include "engine/ecs/SparseSetStorage.h"

namespace engine::ecs
{
    class World
    {
    public:
        EntityHandle CreateEntity();
        bool DestroyEntity(EntityHandle entity);
        bool IsAlive(EntityHandle entity) const;
        void Clear();

        template <typename T>
        T* AddComponent(EntityHandle entity, T component)
        {
            if (!IsAlive(entity))
            {
                return nullptr;
            }

            auto& storage = GetOrCreateStorage<T>();
            T* ptr = storage.Add(entity, std::move(component));
            auto& signature = signatures_[entity.index];
            const ComponentMask oldSignature = signature;
            signature.Set(ComponentTypeRegistry::TypeId<T>());
            UpdateArchetypeMembership(entity, oldSignature, signature);
            events_.push_back(ComponentEvent{entity, ComponentTypeRegistry::TypeId<T>(), ComponentEventType::Added});
            return ptr;
        }

        template <typename T>
        void RemoveComponent(EntityHandle entity)
        {
            if (!IsAlive(entity))
            {
                return;
            }

            auto* storage = FindStorage<T>();
            if (!storage || !storage->Has(entity))
            {
                return;
            }

            auto& signature = signatures_[entity.index];
            const ComponentMask oldSignature = signature;
            signature.Clear(ComponentTypeRegistry::TypeId<T>());
            storage->Remove(entity);
            UpdateArchetypeMembership(entity, oldSignature, signature);
            events_.push_back(ComponentEvent{entity, ComponentTypeRegistry::TypeId<T>(), ComponentEventType::Removed});
        }

        template <typename T>
        T* GetComponent(EntityHandle entity)
        {
            if (!IsAlive(entity))
            {
                return nullptr;
            }

            auto* storage = FindStorage<T>();
            return storage ? storage->Get(entity) : nullptr;
        }

        template <typename T>
        const T* GetComponent(EntityHandle entity) const
        {
            if (!IsAlive(entity))
            {
                return nullptr;
            }

            const auto* storage = FindStorage<T>();
            return storage ? storage->Get(entity) : nullptr;
        }

        template <typename T>
        bool HasComponent(EntityHandle entity) const
        {
            if (!IsAlive(entity))
            {
                return false;
            }

            const auto* storage = FindStorage<T>();
            return storage ? storage->Has(entity) : false;
        }

        const std::vector<ComponentEvent>& Events() const { return events_; }
        void ClearEvents() { events_.clear(); }

        template <typename... TRequired>
        std::vector<EntityHandle> Query() const
        {
            ComponentMask required;
            (required.Set(ComponentTypeRegistry::TypeId<TRequired>()), ...);
            return Query(required, ComponentMask{});
        }

        std::vector<EntityHandle> Query(const ComponentMask& required, const ComponentMask& excluded) const;

        template <typename... TRequired, typename TFn>
        void ForEach(TFn&& fn)
        {
            const auto entities = Query<TRequired...>();
            for (EntityHandle entity : entities)
            {
                fn(entity, *GetComponent<TRequired>(entity)...);
            }
        }

        const std::unordered_map<ComponentMask, std::vector<EntityHandle>, ComponentMaskHash>& Archetypes() const
        {
            return archetypeBuckets_;
        }

    private:
        template <typename T>
        SparseSetStorage<T>& GetOrCreateStorage()
        {
            const auto key = std::type_index(typeid(T));
            auto it = storages_.find(key);
            if (it != storages_.end())
            {
                return *static_cast<SparseSetStorage<T>*>(it->second.get());
            }

            auto storage = std::make_unique<SparseSetStorage<T>>();
            auto* raw = storage.get();
            storages_.emplace(key, std::move(storage));
            return *raw;
        }

        template <typename T>
        SparseSetStorage<T>* FindStorage()
        {
            auto it = storages_.find(std::type_index(typeid(T)));
            if (it == storages_.end())
            {
                return nullptr;
            }
            return static_cast<SparseSetStorage<T>*>(it->second.get());
        }

        template <typename T>
        const SparseSetStorage<T>* FindStorage() const
        {
            auto it = storages_.find(std::type_index(typeid(T)));
            if (it == storages_.end())
            {
                return nullptr;
            }
            return static_cast<const SparseSetStorage<T>*>(it->second.get());
        }

        void UpdateArchetypeMembership(EntityHandle entity, const ComponentMask& oldSignature, const ComponentMask& newSignature);

    private:
        std::vector<uint32_t> generations_{};
        std::vector<uint8_t> alive_{};
        std::vector<uint32_t> freeList_{};
        std::vector<ComponentMask> signatures_{};
        std::unordered_map<std::type_index, std::unique_ptr<IComponentStorage>> storages_{};
        std::unordered_map<ComponentMask, std::vector<EntityHandle>, ComponentMaskHash> archetypeBuckets_{};
        std::vector<ComponentEvent> events_{};
    };
}

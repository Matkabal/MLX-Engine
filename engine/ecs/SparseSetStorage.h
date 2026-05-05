#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/ecs/EntityHandle.h"

namespace engine::ecs
{
    enum class ComponentEventType : uint8_t
    {
        Added,
        Removed,
    };

    struct ComponentEvent
    {
        EntityHandle entity{};
        std::size_t componentType = 0;
        ComponentEventType type = ComponentEventType::Added;
    };

    class IComponentStorage
    {
    public:
        virtual ~IComponentStorage() = default;
        virtual void Remove(EntityHandle entity) = 0;
        virtual bool Has(EntityHandle entity) const = 0;
        virtual std::size_t Size() const = 0;
        virtual const std::vector<EntityHandle>& DenseEntities() const = 0;
    };

    template <typename T>
    class SparseSetStorage final : public IComponentStorage
    {
    public:
        T* Add(EntityHandle entity, T component)
        {
            EnsureSparseSize(entity.index + 1u);
            uint32_t dense = sparse_[entity.index];
            if (dense != 0u)
            {
                denseComponents_[dense - 1u] = std::move(component);
                denseEntities_[dense - 1u] = entity;
                return &denseComponents_[dense - 1u];
            }

            denseEntities_.push_back(entity);
            denseComponents_.push_back(std::move(component));
            sparse_[entity.index] = static_cast<uint32_t>(denseComponents_.size());
            return &denseComponents_.back();
        }

        void Remove(EntityHandle entity) override
        {
            if (entity.index >= sparse_.size())
            {
                return;
            }

            uint32_t dense = sparse_[entity.index];
            if (dense == 0u)
            {
                return;
            }

            const uint32_t removeAt = dense - 1u;
            const uint32_t last = static_cast<uint32_t>(denseComponents_.size() - 1u);
            if (removeAt != last)
            {
                denseComponents_[removeAt] = std::move(denseComponents_[last]);
                denseEntities_[removeAt] = denseEntities_[last];
                sparse_[denseEntities_[removeAt].index] = removeAt + 1u;
            }

            denseComponents_.pop_back();
            denseEntities_.pop_back();
            sparse_[entity.index] = 0u;
        }

        bool Has(EntityHandle entity) const override
        {
            return entity.index < sparse_.size() && sparse_[entity.index] != 0u;
        }

        T* Get(EntityHandle entity)
        {
            if (!Has(entity))
            {
                return nullptr;
            }
            return &denseComponents_[sparse_[entity.index] - 1u];
        }

        const T* Get(EntityHandle entity) const
        {
            if (!Has(entity))
            {
                return nullptr;
            }
            return &denseComponents_[sparse_[entity.index] - 1u];
        }

        std::size_t Size() const override { return denseComponents_.size(); }
        const std::vector<EntityHandle>& DenseEntities() const override { return denseEntities_; }
        const std::vector<T>& DenseComponents() const { return denseComponents_; }

    private:
        void EnsureSparseSize(std::size_t size)
        {
            if (sparse_.size() < size)
            {
                sparse_.resize(size, 0u);
            }
        }

    private:
        std::vector<uint32_t> sparse_{};
        std::vector<EntityHandle> denseEntities_{};
        std::vector<T> denseComponents_{};
    };
}

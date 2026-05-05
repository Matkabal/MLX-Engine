#include "engine/ecs/World.h"

namespace engine::ecs
{
    EntityHandle World::CreateEntity()
    {
        uint32_t index = 0;
        if (!freeList_.empty())
        {
            index = freeList_.back();
            freeList_.pop_back();
        }
        else
        {
            index = static_cast<uint32_t>(generations_.size());
            generations_.push_back(0);
            alive_.push_back(0);
            signatures_.emplace_back();
        }

        alive_[index] = 1;
        const EntityHandle entity{index, generations_[index]};
        archetypeBuckets_[signatures_[index]].push_back(entity);
        return entity;
    }

    bool World::DestroyEntity(EntityHandle entity)
    {
        if (!IsAlive(entity))
        {
            return false;
        }

        const ComponentMask oldSignature = signatures_[entity.index];
        for (auto& [_, storage] : storages_)
        {
            storage->Remove(entity);
        }

        UpdateArchetypeMembership(entity, oldSignature, ComponentMask{});
        alive_[entity.index] = 0;
        ++generations_[entity.index];
        signatures_[entity.index] = ComponentMask{};
        freeList_.push_back(entity.index);
        return true;
    }

    bool World::IsAlive(EntityHandle entity) const
    {
        return entity.index < alive_.size() && alive_[entity.index] != 0 && generations_[entity.index] == entity.version;
    }

    void World::Clear()
    {
        generations_.clear();
        alive_.clear();
        freeList_.clear();
        signatures_.clear();
        storages_.clear();
        archetypeBuckets_.clear();
        events_.clear();
    }

    std::vector<EntityHandle> World::Query(const ComponentMask& required, const ComponentMask& excluded) const
    {
        std::vector<EntityHandle> result{};
        for (const auto& [signature, entities] : archetypeBuckets_)
        {
            if (!signature.ContainsAll(required) || signature.IntersectsAny(excluded))
            {
                continue;
            }

            for (EntityHandle entity : entities)
            {
                if (IsAlive(entity))
                {
                    result.push_back(entity);
                }
            }
        }
        return result;
    }

    void World::UpdateArchetypeMembership(EntityHandle entity, const ComponentMask& oldSignature, const ComponentMask& newSignature)
    {
        auto oldIt = archetypeBuckets_.find(oldSignature);
        if (oldIt != archetypeBuckets_.end())
        {
            auto& entities = oldIt->second;
            entities.erase(std::remove(entities.begin(), entities.end(), entity), entities.end());
            if (entities.empty())
            {
                archetypeBuckets_.erase(oldIt);
            }
        }

        if (alive_[entity.index] != 0)
        {
            archetypeBuckets_[newSignature].push_back(entity);
        }
    }
}

#pragma once

#include "ecs/Entity.h"
#include "scene/Scene.h"

namespace editor
{
    class SelectionService
    {
    public:
        ecs::Entity SelectedEntity() const { return selectedEntity_; }

        void SetSelectedEntity(const scene::Scene& sceneRef, ecs::Entity entity)
        {
            if (entity == ecs::kInvalidEntity || !sceneRef.Entities().IsAlive(entity))
            {
                selectedEntity_ = ecs::kInvalidEntity;
                return;
            }
            selectedEntity_ = entity;
        }

        void Sync(const scene::Scene& sceneRef)
        {
            if (selectedEntity_ != ecs::kInvalidEntity && !sceneRef.Entities().IsAlive(selectedEntity_))
            {
                selectedEntity_ = ecs::kInvalidEntity;
            }
        }

        void Clear()
        {
            selectedEntity_ = ecs::kInvalidEntity;
        }

    private:
        ecs::Entity selectedEntity_ = ecs::kInvalidEntity;
    };
}

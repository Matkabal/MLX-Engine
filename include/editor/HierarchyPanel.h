#pragma once

#include <functional>

#include "ecs/Entity.h"
#include "editor/ImGuiSupport.h"
#include "scene/Scene.h"

namespace editor
{
    enum class EditorCommand;

    class HierarchyPanel
    {
    public:
        void Draw(scene::Scene& scene, ecs::Entity& selectedEntity, const std::function<void(EditorCommand)>& commandHandler);
    };
}


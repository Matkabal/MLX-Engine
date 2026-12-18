#pragma once

#include <functional>

#include "ecs/Entity.h"
#include "editor/ImGuiSupport.h"
#include "scene/Scene.h"

namespace editor
{
    class InspectorPanel
    {
    public:
        // Callback invoked when any component is modified (position, rotation,
        // scale, camera properties, light properties, mesh properties, material
        // properties, name, or component add/remove). EditorApplication sets
        // this to mark the scene as dirty.
        using DirtyCallback = std::function<void()>;
        void SetDirtyCallback(DirtyCallback callback) { dirtyCallback_ = std::move(callback); }

        void Draw(scene::Scene& scene, ecs::Entity selectedEntity);

    private:
        DirtyCallback dirtyCallback_{};
    };
}


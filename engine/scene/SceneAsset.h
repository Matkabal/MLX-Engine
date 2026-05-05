#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "assets/SceneRepository.h"
#include "engine/reflection/Reflection.h"
#include "engine/scene/Guid.h"
#include "math/transform.h"

namespace engine::scene
{
    enum class SceneNodeKind : uint8_t
    {
        Empty = 0,
        Mesh = 1,
        Camera = 2,
        Light = 3,
    };

    struct SceneNodeRecord
    {
        Guid guid{};
        Guid parentGuid{};
        SceneNodeKind kind = SceneNodeKind::Empty;
        std::string name{};
        std::string assetPath{};
        math::Transform localTransform{};
        bool visible = true;
    };

    struct SceneAsset
    {
        Guid guid{};
        std::string name{};
        std::vector<SceneNodeRecord> nodes{};
    };

    struct PrefabAsset
    {
        Guid guid{};
        std::string name{};
        SceneNodeRecord root{};
        std::vector<SceneNodeRecord> children{};
    };

    SceneAsset BuildSceneAssetFromLegacyObjects(const std::string& name, const std::vector<assets::SceneObjectSpec>& objects);
}

namespace engine::scene
{
    inline const engine::reflection::TypeInfo& GetSceneNodeRecordTypeInfo()
    {
        static const engine::reflection::PropertyInfo properties[] = {
            {"name", offsetof(SceneNodeRecord, name), engine::reflection::PropertyKind::String},
            {"assetPath", offsetof(SceneNodeRecord, assetPath), engine::reflection::PropertyKind::String},
            {"visible", offsetof(SceneNodeRecord, visible), engine::reflection::PropertyKind::Bool},
        };
        static const engine::reflection::TypeInfo typeInfo{"SceneNodeRecord", properties};
        return typeInfo;
    }
}

#pragma once

#include <cstdint>

namespace scene
{
    using SceneObjectId = uint64_t;
    constexpr SceneObjectId kInvalidSceneObjectId = 0;

    enum class SceneObjectType : uint8_t
    {
        Empty = 0,
        Mesh = 1,
        Camera = 2,
        Light = 3,
    };

    struct SceneObjectComponent
    {
        SceneObjectId id = kInvalidSceneObjectId;
        SceneObjectType type = SceneObjectType::Empty;
    };
}

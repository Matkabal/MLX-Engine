#pragma once

#include "math/vec3.h"

namespace scene
{
    enum class LightType : unsigned char
    {
        Directional = 0,
        Point = 1,
    };

    struct LightComponent
    {
        LightType type = LightType::Directional;
        math::Vec3 color{1.0f, 1.0f, 1.0f};
        float intensity = 1.0f;
        float range = 10.0f;
    };
}

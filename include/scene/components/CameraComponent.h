#pragma once

namespace scene
{
    struct CameraComponent
    {
        float fovRadians = 1.04719755f;
        float nearPlane = 0.05f;
        float farPlane = 500.0f;
        bool primary = false;
    };
}

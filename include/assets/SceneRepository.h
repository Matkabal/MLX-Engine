#pragma once

#include <string>
#include <vector>

#include "math/transform.h"
#include "math/vec3.h"
#include "scene/components/LightComponent.h"
#include "scene/components/SceneObjectComponent.h"

namespace assets
{
    struct SceneCameraSpec
    {
        float fovRadians = 1.04719755f;
        float nearPlane = 0.05f;
        float farPlane = 500.0f;
        bool primary = false;
    };

    struct SceneLightSpec
    {
        scene::LightType type = scene::LightType::Directional;
        math::Vec3 color{1.0f, 1.0f, 1.0f};
        float intensity = 1.0f;
        float range = 10.0f;
    };

    struct SceneObjectSpec
    {
        scene::SceneObjectId id = scene::kInvalidSceneObjectId;
        std::string name;
        scene::SceneObjectType type = scene::SceneObjectType::Mesh;
        scene::SceneObjectId parentId = scene::kInvalidSceneObjectId;
        std::string assetPath;
        int meshIndex = -1;
        int primitiveIndex = -1;
        bool visible = true;
        math::Transform transform{};
        SceneCameraSpec camera{};
        SceneLightSpec light{};
    };

    class SceneRepository
    {
    public:
        static bool EnsureDefaultScene(const std::string& projectPath, std::string& outScenePath, std::string* outError = nullptr);
        static bool LoadScene(const std::string& scenePath, std::vector<SceneObjectSpec>& outObjects, std::string* outError = nullptr);
        static std::string BuildSceneJson(const std::vector<SceneObjectSpec>& objects);
        static bool SaveScene(const std::string& scenePath, const std::vector<SceneObjectSpec>& objects, std::string* outError = nullptr);
    };
}

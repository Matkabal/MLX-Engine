#pragma once

#include <string>
#include <vector>

#include "assets/SceneRepository.h"
#include "math/transform.h"
#include "scene/Scene.h"

namespace scene
{
    class SceneManager
    {
    public:
        bool LoadScene(const std::string& scenePath, std::string* outError = nullptr);
        bool SaveScene(const std::string& scenePath, std::string* outError = nullptr) const;
        void Clear();

        SceneObjectId InstantiateMeshObject(const std::string& assetFileName, const math::Transform& rootTransform);
        bool DestroySelectedEntity(ecs::Entity entity);
        void EnsureFallbackScene();

        scene::Scene& MutableScene() { return scene_; }
        const scene::Scene& GetScene() const { return scene_; }

    private:
        static void NormalizeLegacySceneObjects(std::vector<assets::SceneObjectSpec>& objects);

    private:
        scene::Scene scene_{};
    };
}

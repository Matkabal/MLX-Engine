#include "engine/scene/SceneAsset.h"

namespace engine::scene
{
    namespace
    {
        SceneNodeKind ToNodeKind(::scene::SceneObjectType type)
        {
            switch (type)
            {
            case ::scene::SceneObjectType::Mesh:
                return SceneNodeKind::Mesh;
            case ::scene::SceneObjectType::Camera:
                return SceneNodeKind::Camera;
            case ::scene::SceneObjectType::Light:
                return SceneNodeKind::Light;
            case ::scene::SceneObjectType::Empty:
            default:
                return SceneNodeKind::Empty;
            }
        }
    }

    SceneAsset BuildSceneAssetFromLegacyObjects(const std::string& name, const std::vector<assets::SceneObjectSpec>& objects)
    {
        SceneAsset asset{};
        asset.guid = Guid::Generate();
        asset.name = name;
        asset.nodes.reserve(objects.size());

        for (const auto& object : objects)
        {
            SceneNodeRecord node{};
            node.guid = Guid::Generate();
            node.parentGuid = Guid{};
            node.kind = ToNodeKind(object.type);
            node.name = object.name;
            node.assetPath = object.assetPath;
            node.localTransform = object.transform;
            node.visible = object.visible;
            asset.nodes.push_back(std::move(node));
        }

        return asset;
    }
}

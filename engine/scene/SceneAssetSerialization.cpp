#include "engine/scene/SceneAssetSerialization.h"

#include <filesystem>
#include <fstream>

#include "json.hpp"

namespace engine::scene
{
    namespace
    {
        nlohmann::json ToJson(const math::Vec3& value)
        {
            return nlohmann::json::array({value.x, value.y, value.z});
        }

        void FromJson(const nlohmann::json& json, math::Vec3& outValue)
        {
            if (json.is_array() && json.size() >= 3)
            {
                outValue.x = json[0].get<float>();
                outValue.y = json[1].get<float>();
                outValue.z = json[2].get<float>();
            }
        }
    }

    bool SaveSceneAssetJson(const SceneAsset& asset, const std::string& path, std::string* outError)
    {
        nlohmann::json root{};
        root["guid"] = asset.guid.ToString();
        root["name"] = asset.name;
        root["nodes"] = nlohmann::json::array();

        for (const auto& node : asset.nodes)
        {
            root["nodes"].push_back({
                {"guid", node.guid.ToString()},
                {"parentGuid", node.parentGuid.ToString()},
                {"kind", static_cast<int>(node.kind)},
                {"name", node.name},
                {"assetPath", node.assetPath},
                {"visible", node.visible},
                {"position", ToJson(node.localTransform.position)},
                {"rotation", ToJson(node.localTransform.rotationRadians)},
                {"scale", ToJson(node.localTransform.scale)},
            });
        }

        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        std::ofstream file(path);
        if (!file.is_open())
        {
            if (outError)
            {
                *outError = "Failed to open file for scene asset save.";
            }
            return false;
        }

        file << root.dump(2);
        return true;
    }

    bool LoadSceneAssetJson(const std::string& path, SceneAsset& outAsset, std::string* outError)
    {
        std::ifstream file(path);
        if (!file.is_open())
        {
            if (outError)
            {
                *outError = "Failed to open scene asset file.";
            }
            return false;
        }

        nlohmann::json root{};
        file >> root;
        outAsset = SceneAsset{};
        outAsset.name = root.value("name", "");

        Guid assetGuid{};
        if (!Guid::TryParse(root.value("guid", std::string{}), assetGuid))
        {
            assetGuid = Guid::Generate();
        }
        outAsset.guid = assetGuid;

        if (root.contains("nodes") && root["nodes"].is_array())
        {
            for (const auto& nodeJson : root["nodes"])
            {
                SceneNodeRecord node{};
                if (!Guid::TryParse(nodeJson.value("guid", std::string{}), node.guid))
                {
                    node.guid = Guid::Generate();
                }

                Guid parsedParentGuid{};
                Guid::TryParse(nodeJson.value("parentGuid", std::string{}), parsedParentGuid);
                node.parentGuid = parsedParentGuid;

                node.kind = static_cast<SceneNodeKind>(nodeJson.value("kind", 0));
                node.name = nodeJson.value("name", "");
                node.assetPath = nodeJson.value("assetPath", "");
                node.visible = nodeJson.value("visible", true);
                FromJson(nodeJson["position"], node.localTransform.position);
                FromJson(nodeJson["rotation"], node.localTransform.rotationRadians);
                FromJson(nodeJson["scale"], node.localTransform.scale);
                outAsset.nodes.push_back(std::move(node));
            }
        }
        return true;
    }
}

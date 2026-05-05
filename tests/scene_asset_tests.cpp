#include <filesystem>
#include <stdexcept>

#include "engine/scene/SceneAsset.h"
#include "engine/scene/SceneAssetSerialization.h"

bool RunSceneAssetTests()
{
    engine::scene::SceneAsset asset{};
    asset.guid = engine::scene::Guid::Generate();
    asset.name = "RoundtripScene";

    engine::scene::SceneNodeRecord node{};
    node.guid = engine::scene::Guid::Generate();
    node.name = "Root";
    node.kind = engine::scene::SceneNodeKind::Mesh;
    node.assetPath = "triangle.gltf";
    asset.nodes.push_back(node);

    const std::filesystem::path tempPath = std::filesystem::path("build") / "tests" / "scene_asset_roundtrip.json";
    std::string error;
    if (!engine::scene::SaveSceneAssetJson(asset, tempPath.string(), &error))
    {
        throw std::runtime_error("Scene asset save failed: " + error);
    }

    engine::scene::SceneAsset loaded{};
    if (!engine::scene::LoadSceneAssetJson(tempPath.string(), loaded, &error))
    {
        throw std::runtime_error("Scene asset load failed: " + error);
    }

    if (loaded.name != asset.name || loaded.nodes.size() != 1 || loaded.nodes[0].assetPath != "triangle.gltf")
    {
        throw std::runtime_error("Scene asset roundtrip produced inconsistent data.");
    }

    return true;
}

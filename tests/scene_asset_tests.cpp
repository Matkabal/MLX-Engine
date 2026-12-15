#include <filesystem>
#include <stdexcept>

#include "engine/scene/SceneAsset.h"
#include "engine/scene/SceneAssetSerialization.h"

bool RunSceneAssetTests()
{
    engine::scene::SceneAsset asset{};
    asset.guid = engine::scene::Guid::Generate();
    asset.name = "RoundtripScene";

    engine::scene::Guid parsedGuid{};
    if (!engine::scene::Guid::TryParse(asset.guid.ToString(), parsedGuid) || parsedGuid != asset.guid)
    {
        throw std::runtime_error("Guid string roundtrip failed.");
    }

    engine::scene::Guid invalidGuid{};
    if (engine::scene::Guid::TryParse("not-a-guid", invalidGuid))
    {
        throw std::runtime_error("Guid::TryParse accepted malformed text.");
    }
    if (engine::scene::Guid::TryParse(asset.guid.ToString() + "0", invalidGuid))
    {
        throw std::runtime_error("Guid::TryParse accepted oversized text.");
    }
    if (engine::scene::Guid::TryParse(std::string(32, 'x'), invalidGuid))
    {
        throw std::runtime_error("Guid::TryParse accepted non-hex text.");
    }

    engine::scene::SceneNodeRecord rootNode{};
    rootNode.guid = engine::scene::Guid::Generate();
    rootNode.name = "Root";
    rootNode.kind = engine::scene::SceneNodeKind::Mesh;
    rootNode.assetPath = "triangle.gltf";
    asset.nodes.push_back(rootNode);

    engine::scene::SceneNodeRecord childNode{};
    childNode.guid = engine::scene::Guid::Generate();
    childNode.parentGuid = rootNode.guid;
    childNode.name = "Child";
    childNode.kind = engine::scene::SceneNodeKind::Camera;
    childNode.visible = false;
    childNode.localTransform.position = math::Vec3{1.5f, -2.25f, 3.125f};
    childNode.localTransform.rotationRadians = math::Vec3{0.5f, 0.25f, 1.75f};
    childNode.localTransform.scale = math::Vec3{2.0f, 0.5f, 1.0f};
    asset.nodes.push_back(childNode);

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

    if (loaded.name != asset.name || loaded.nodes.size() != 2 || loaded.nodes[0].assetPath != "triangle.gltf")
    {
        throw std::runtime_error("Scene asset roundtrip produced inconsistent data.");
    }

    if (loaded.guid != asset.guid)
    {
        throw std::runtime_error("Scene asset guid did not survive the roundtrip.");
    }

    if (loaded.nodes[0].guid != rootNode.guid || loaded.nodes[1].guid != childNode.guid)
    {
        throw std::runtime_error("Scene node guids did not survive the roundtrip.");
    }

    if (loaded.nodes[0].parentGuid != engine::scene::Guid{})
    {
        throw std::runtime_error("Root node parentGuid should stay null after roundtrip.");
    }

    if (loaded.nodes[1].parentGuid != childNode.parentGuid)
    {
        throw std::runtime_error("Child node parentGuid did not survive the roundtrip.");
    }

    if (loaded.nodes[1].kind != engine::scene::SceneNodeKind::Camera || loaded.nodes[1].visible)
    {
        throw std::runtime_error("Scene node kind or visibility changed during roundtrip.");
    }

    const math::Vec3 actualPosition = loaded.nodes[1].localTransform.position;
    if (actualPosition.x != 1.5f || actualPosition.y != -2.25f || actualPosition.z != 3.125f)
    {
        throw std::runtime_error("Scene node position changed during roundtrip.");
    }

    const math::Vec3 actualRotation = loaded.nodes[1].localTransform.rotationRadians;
    if (actualRotation.x != 0.5f || actualRotation.y != 0.25f || actualRotation.z != 1.75f)
    {
        throw std::runtime_error("Scene node rotation changed during roundtrip.");
    }

    const math::Vec3 actualScale = loaded.nodes[1].localTransform.scale;
    if (actualScale.x != 2.0f || actualScale.y != 0.5f || actualScale.z != 1.0f)
    {
        throw std::runtime_error("Scene node scale changed during roundtrip.");
    }

    return true;
}

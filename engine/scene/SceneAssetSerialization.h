#pragma once

#include <string>

#include "engine/scene/SceneAsset.h"

namespace engine::scene
{
    bool SaveSceneAssetJson(const SceneAsset& asset, const std::string& path, std::string* outError = nullptr);
    bool LoadSceneAssetJson(const std::string& path, SceneAsset& outAsset, std::string* outError = nullptr);
}

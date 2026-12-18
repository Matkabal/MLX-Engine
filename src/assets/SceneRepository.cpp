#include "assets/SceneRepository.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <unordered_map>

#include "core/Logger.h"
#include "json.hpp"

namespace assets
{
    namespace
    {
        nlohmann::json Vec3ToJson(const math::Vec3& v)
        {
            return nlohmann::json::array({v.x, v.y, v.z});
        }

        nlohmann::json ObjectToJson(const SceneObjectSpec& obj)
        {
            return {
                {"id", obj.id},
                {"name", obj.name},
                {"type", static_cast<int>(obj.type)},
                {"parentId", obj.parentId},
                {"asset", obj.assetPath},
                {"meshIndex", obj.meshIndex},
                {"primitiveIndex", obj.primitiveIndex},
                {"visible", obj.visible},
                {"position", Vec3ToJson(obj.transform.position)},
                {"rotation", Vec3ToJson(obj.transform.rotationRadians)},
                {"scale", Vec3ToJson(obj.transform.scale)},
                {"camera", {
                    {"fovRadians", obj.camera.fovRadians},
                    {"nearPlane", obj.camera.nearPlane},
                    {"farPlane", obj.camera.farPlane},
                    {"primary", obj.camera.primary},
                }},
                {"light", {
                    {"type", static_cast<int>(obj.light.type)},
                    {"color", Vec3ToJson(obj.light.color)},
                    {"intensity", obj.light.intensity},
                    {"range", obj.light.range},
                }},
            };
        }

        void ReadVec3(const nlohmann::json& j, const char* field, math::Vec3& outValue)
        {
            if (j.contains(field) && j[field].is_array() && j[field].size() >= 3)
            {
                outValue.x = j[field][0].get<float>();
                outValue.y = j[field][1].get<float>();
                outValue.z = j[field][2].get<float>();
            }
        }

        SceneObjectSpec JsonToObject(const nlohmann::json& j, size_t fallbackIndex)
        {
            SceneObjectSpec obj{};
            obj.id = j.value("id", static_cast<scene::SceneObjectId>(fallbackIndex + 1));
            obj.name = j.value("name", "");
            obj.type = static_cast<scene::SceneObjectType>(j.value("type", static_cast<int>(scene::SceneObjectType::Mesh)));
            obj.parentId = j.value("parentId", scene::kInvalidSceneObjectId);
            obj.assetPath = j.value("asset", "");
            obj.meshIndex = j.value("meshIndex", -1);
            obj.primitiveIndex = j.value("primitiveIndex", -1);
            obj.visible = j.value("visible", true);

            ReadVec3(j, "position", obj.transform.position);
            ReadVec3(j, "rotation", obj.transform.rotationRadians);
            ReadVec3(j, "scale", obj.transform.scale);

            if (obj.transform.scale.x == 0.0f && obj.transform.scale.y == 0.0f && obj.transform.scale.z == 0.0f)
            {
                obj.transform.scale = math::Vec3{1.0f, 1.0f, 1.0f};
            }

            if (j.contains("camera") && j["camera"].is_object())
            {
                const auto& c = j["camera"];
                obj.camera.fovRadians = c.value("fovRadians", obj.camera.fovRadians);
                obj.camera.nearPlane = c.value("nearPlane", obj.camera.nearPlane);
                obj.camera.farPlane = c.value("farPlane", obj.camera.farPlane);
                obj.camera.primary = c.value("primary", obj.camera.primary);
            }

            if (j.contains("light") && j["light"].is_object())
            {
                const auto& l = j["light"];
                obj.light.type = static_cast<scene::LightType>(l.value("type", static_cast<int>(obj.light.type)));
                ReadVec3(l, "color", obj.light.color);
                obj.light.intensity = l.value("intensity", obj.light.intensity);
                obj.light.range = l.value("range", obj.light.range);
            }

            if (obj.name.empty())
            {
                if (!obj.assetPath.empty())
                {
                    obj.name = std::filesystem::path(obj.assetPath).stem().string();
                }
                else
                {
                    switch (obj.type)
                    {
                    case scene::SceneObjectType::Camera:
                        obj.name = "Camera";
                        break;
                    case scene::SceneObjectType::Light:
                        obj.name = "Light";
                        break;
                    case scene::SceneObjectType::Empty:
                        obj.name = "Empty";
                        break;
                    case scene::SceneObjectType::Mesh:
                    default:
                        obj.name = "Mesh";
                        break;
                    }
                }
            }

            // Backward compatibility with pre-editor scenes:
            // anything with an asset but no explicit type becomes Mesh.
            if (j.find("type") == j.end() && !obj.assetPath.empty())
            {
                obj.type = scene::SceneObjectType::Mesh;
            }
            return obj;
        }
    } // namespace

    bool SceneRepository::EnsureDefaultScene(const std::string& projectPath, std::string& outScenePath, std::string* outError)
    {
        LOG_METHOD("SceneRepository", "EnsureDefaultScene");
        namespace fs = std::filesystem;
        const fs::path scenesDir = fs::path(projectPath) / "scenes";
        std::error_code ec;
        fs::create_directories(scenesDir, ec);
        if (ec)
        {
            if (outError)
            {
                *outError = "Failed creating scenes directory.";
            }
            return false;
        }

        const fs::path defaultScene = scenesDir / "default.scene.json";
        outScenePath = defaultScene.string();
        if (fs::exists(defaultScene))
        {
            return true;
        }

        SceneObjectSpec initial{};
        initial.id = 1;
        initial.name = "triangle";
        initial.type = scene::SceneObjectType::Mesh;
        initial.assetPath = "triangle.gltf";
        initial.meshIndex = -1;
        initial.primitiveIndex = -1;
        initial.transform = math::Transform{};
        return SaveScene(defaultScene.string(), {initial}, outError);
    }

    bool SceneRepository::LoadScene(const std::string& scenePath, std::vector<SceneObjectSpec>& outObjects, std::string* outError)
    {
        LOG_METHOD("SceneRepository", "LoadScene");
        
        // REQ-003: Build in staging and swap outObjects only on success
        // Do NOT clear outObjects until we know the load will succeed
        std::vector<SceneObjectSpec> stagingObjects;
        nlohmann::json j;
        std::ifstream in(scenePath);
        
        // REQ-005: File not found error with path
        if (!in.is_open())
        {
            if (outError)
            {
                *outError = "Scene file not found: " + scenePath;
            }
            LOG_ERROR("SceneRepository", "LoadScene", "file not found: " + scenePath);
            return false;
        }

        // Parse JSON with exception handling (existing behavior preserved)
        try
        {
            in >> j;
        }
        catch (const std::exception& ex)
        {
            if (outError)
            {
                *outError = std::string("Failed to parse scene JSON: ") + ex.what();
            }
            LOG_ERROR("SceneRepository", "LoadScene", "JSON parse error for " + scenePath + ": " + ex.what());
            return false;
        }

        // REQ-001: Validate schema - root must be an object
        if (!j.is_object())
        {
            if (outError)
            {
                *outError = "Invalid scene file: root must be a JSON object";
            }
            LOG_ERROR("SceneRepository", "LoadScene", "root is not an object for " + scenePath);
            return false;
        }

        // REQ-001: Validate version field (optional for backward compatibility)
        // Version 2 is the current schema; missing version is treated as legacy (v1)
        int version = 1;
        if (j.contains("version"))
        {
            if (!j["version"].is_number_integer())
            {
                if (outError)
                {
                    *outError = "Invalid scene file: 'version' must be an integer";
                }
                LOG_ERROR("SceneRepository", "LoadScene", "version is not integer for " + scenePath);
                return false;
            }
            version = j["version"].get<int>();
            if (version != 1 && version != 2)
            {
                if (outError)
                {
                    *outError = "Unsupported scene version: " + std::to_string(version) + " (supported: 1, 2)";
                }
                LOG_ERROR("SceneRepository", "LoadScene", "unsupported version " + std::to_string(version) + " for " + scenePath);
                return false;
            }
        }

        // REQ-001: Validate objects field exists and is an array
        if (!j.contains("objects"))
        {
            if (outError)
            {
                *outError = "Invalid scene file: missing 'objects' field";
            }
            LOG_ERROR("SceneRepository", "LoadScene", "missing 'objects' field for " + scenePath);
            return false;
        }
        
        if (!j["objects"].is_array())
        {
            if (outError)
            {
                *outError = "Invalid scene file: 'objects' must be an array";
            }
            LOG_ERROR("SceneRepository", "LoadScene", "'objects' is not an array for " + scenePath);
            return false;
        }

        // REQ-002: Validate numbers/references/limits and build staging objects
        try
        {
            size_t index = 0;
            std::unordered_map<scene::SceneObjectId, size_t> idToObjectIndex;
            
            for (const auto& item : j["objects"])
            {
                // REQ-001: Validate each object is an object
                if (!item.is_object())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: object at index " + std::to_string(index) + " must be a JSON object";
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "object at index " + std::to_string(index) + " is not an object for " + scenePath);
                    return false;
                }

                SceneObjectSpec obj{};
                
                // REQ-002: Validate id field
                if (item.contains("id"))
                {
                    if (!item["id"].is_number_integer())
                    {
                        if (outError)
                        {
                            *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-integer 'id'";
                        }
                        LOG_ERROR("SceneRepository", "LoadScene", "non-integer id at index " + std::to_string(index) + " for " + scenePath);
                        return false;
                    }
                    obj.id = item["id"].get<scene::SceneObjectId>();
                }
                else
                {
                    // Fallback to index+1 for legacy compatibility
                    obj.id = static_cast<scene::SceneObjectId>(index + 1);
                }
                
                // Check for duplicate ids
                if (idToObjectIndex.find(obj.id) != idToObjectIndex.end())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: duplicate id " + std::to_string(obj.id) + " at index " + std::to_string(index);
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "duplicate id " + std::to_string(obj.id) + " at index " + std::to_string(index) + " for " + scenePath);
                    return false;
                }
                idToObjectIndex[obj.id] = index;

                // REQ-002: Validate name field (optional, defaults to empty)
                if (item.contains("name") && !item["name"].is_string())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-string 'name'";
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "non-string name at index " + std::to_string(index) + " for " + scenePath);
                    return false;
                }
                obj.name = item.value("name", "");

                // REQ-002: Validate type field
                if (item.contains("type"))
                {
                    if (!item["type"].is_number_integer())
                    {
                        if (outError)
                        {
                            *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-integer 'type'";
                        }
                        LOG_ERROR("SceneRepository", "LoadScene", "non-integer type at index " + std::to_string(index) + " for " + scenePath);
                        return false;
                    }
                    obj.type = static_cast<scene::SceneObjectType>(item["type"].get<int>());
                }
                else
                {
                    // Legacy compatibility: default to Mesh
                    obj.type = scene::SceneObjectType::Mesh;
                }

                // REQ-002: Validate parentId field
                if (item.contains("parentId"))
                {
                    if (!item["parentId"].is_number_integer())
                    {
                        if (outError)
                        {
                            *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-integer 'parentId'";
                        }
                        LOG_ERROR("SceneRepository", "LoadScene", "non-integer parentId at index " + std::to_string(index) + " for " + scenePath);
                        return false;
                    }
                    obj.parentId = item["parentId"].get<scene::SceneObjectId>();
                }
                else
                {
                    obj.parentId = scene::kInvalidSceneObjectId;
                }

                // REQ-002: Validate asset field
                if (item.contains("asset") && !item["asset"].is_string())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-string 'asset'";
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "non-string asset at index " + std::to_string(index) + " for " + scenePath);
                    return false;
                }
                obj.assetPath = item.value("asset", "");

                // REQ-002: Validate meshIndex and primitiveIndex
                if (item.contains("meshIndex") && !item["meshIndex"].is_number_integer())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-integer 'meshIndex'";
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "non-integer meshIndex at index " + std::to_string(index) + " for " + scenePath);
                    return false;
                }
                obj.meshIndex = item.value("meshIndex", -1);

                if (item.contains("primitiveIndex") && !item["primitiveIndex"].is_number_integer())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-integer 'primitiveIndex'";
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "non-integer primitiveIndex at index " + std::to_string(index) + " for " + scenePath);
                    return false;
                }
                obj.primitiveIndex = item.value("primitiveIndex", -1);

                // REQ-002: Validate visible field
                if (item.contains("visible") && !item["visible"].is_boolean())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-boolean 'visible'";
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "non-boolean visible at index " + std::to_string(index) + " for " + scenePath);
                    return false;
                }
                obj.visible = item.value("visible", true);

                // REQ-002: Validate transform fields (position, rotation, scale)
                auto validateVec3 = [&](const char* field) -> bool {
                    if (!item.contains(field)) return true; // Optional
                    if (!item[field].is_array() || item[field].size() < 3)
                    {
                        if (outError)
                        {
                            *outError = "Invalid scene file: object at index " + std::to_string(index) + " has invalid '" + field + "' (must be array of 3 numbers)";
                        }
                        LOG_ERROR("SceneRepository", "LoadScene", "invalid " + std::string(field) + " at index " + std::to_string(index) + " for " + scenePath);
                        return false;
                    }
                    for (int i = 0; i < 3; ++i)
                    {
                        if (!item[field][i].is_number())
                        {
                            if (outError)
                            {
                                *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-number in '" + field + "'";
                            }
                            LOG_ERROR("SceneRepository", "LoadScene", "non-number in " + std::string(field) + " at index " + std::to_string(index) + " for " + scenePath);
                            return false;
                        }
                        float val = item[field][i].get<float>();
                        if (!std::isfinite(val))
                        {
                            if (outError)
                            {
                                *outError = "Invalid scene file: object at index " + std::to_string(index) + " has non-finite value in '" + field + "'";
                            }
                            LOG_ERROR("SceneRepository", "LoadScene", "non-finite value in " + std::string(field) + " at index " + std::to_string(index) + " for " + scenePath);
                            return false;
                        }
                    }
                    return true;
                };

                if (!validateVec3("position")) return false;
                ReadVec3(item, "position", obj.transform.position);
                
                if (!validateVec3("rotation")) return false;
                ReadVec3(item, "rotation", obj.transform.rotationRadians);
                
                if (!validateVec3("scale")) return false;
                ReadVec3(item, "scale", obj.transform.scale);

                // Backward compatibility: derive name from asset if empty
                if (obj.name.empty())
                {
                    if (!obj.assetPath.empty())
                    {
                        obj.name = std::filesystem::path(obj.assetPath).stem().string();
                    }
                    else
                    {
                        switch (obj.type)
                        {
                        case scene::SceneObjectType::Camera:
                            obj.name = "Camera";
                            break;
                        case scene::SceneObjectType::Light:
                            obj.name = "Light";
                            break;
                        case scene::SceneObjectType::Empty:
                            obj.name = "Empty";
                            break;
                        case scene::SceneObjectType::Mesh:
                        default:
                            obj.name = "Mesh";
                            break;
                        }
                    }
                }

                // Legacy compatibility: anything with an asset but no explicit type becomes Mesh
                if (!item.contains("type") && !obj.assetPath.empty())
                {
                    obj.type = scene::SceneObjectType::Mesh;
                }

                // REQ-002: Validate Mesh has asset (no longer skip silently)
                if (obj.type == scene::SceneObjectType::Mesh && obj.assetPath.empty())
                {
                    if (outError)
                    {
                        *outError = "Invalid scene file: Mesh object at index " + std::to_string(index) + " has empty 'asset' field";
                    }
                    LOG_ERROR("SceneRepository", "LoadScene", "Mesh with empty asset at index " + std::to_string(index) + " for " + scenePath);
                    return false;
                }

                stagingObjects.push_back(std::move(obj));
                ++index;
            }

            // REQ-002: Validate parentId references (after all objects are loaded)
            for (size_t i = 0; i < stagingObjects.size(); ++i)
            {
                scene::SceneObjectId parentId = stagingObjects[i].parentId;
                if (parentId != scene::kInvalidSceneObjectId)
                {
                    if (idToObjectIndex.find(parentId) == idToObjectIndex.end())
                    {
                        if (outError)
                        {
                            *outError = "Invalid scene file: object at index " + std::to_string(i) + " references non-existent parentId " + std::to_string(parentId);
                        }
                        LOG_ERROR("SceneRepository", "LoadScene", "invalid parentId " + std::to_string(parentId) + " at index " + std::to_string(i) + " for " + scenePath);
                        return false;
                    }
                }
            }
        }
        catch (const std::exception& ex)
        {
            if (outError)
            {
                *outError = std::string("Invalid scene file: ") + ex.what();
            }
            LOG_ERROR("SceneRepository", "LoadScene", "validation error for " + scenePath + ": " + ex.what());
            return false;
        }

        // REQ-003: Success - swap staging to output
        outObjects = std::move(stagingObjects);
        return true;
    }

    std::string SceneRepository::BuildSceneJson(const std::vector<SceneObjectSpec>& objects)
    {
        nlohmann::json j;
        j["version"] = 2;
        j["objects"] = nlohmann::json::array();
        for (const SceneObjectSpec& obj : objects)
        {
            j["objects"].push_back(ObjectToJson(obj));
        }
        return j.dump(2);
    }

    bool SceneRepository::SaveScene(const std::string& scenePath, const std::vector<SceneObjectSpec>& objects, std::string* outError)
    {
        LOG_METHOD("SceneRepository", "SaveScene");
        
        // REQ-001: Serialize/validate before touching destination
        const std::string jsonText = BuildSceneJson(objects);
        
        namespace fs = std::filesystem;
        const fs::path destPath(scenePath);
        const fs::path parentDir = destPath.parent_path();
        
        // REQ-001: Ensure parent directory exists with error checking
        std::error_code ec;
        fs::create_directories(parentDir, ec);
        if (ec)
        {
            if (outError)
            {
                *outError = "Failed to create parent directory for scene file: " + scenePath + " (" + ec.message() + ")";
            }
            LOG_ERROR("SceneRepository", "SaveScene", "create_directories failed for " + parentDir.string() + ": " + ec.message());
            return false;
        }
        
        // REQ-002: Write to temporary file in same directory/volume
        // Generate unique temp filename
        const fs::path tempPath = parentDir / (destPath.stem().string() + ".tmp-" + 
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + 
            ".json");
        
        // Track temp file for cleanup on failure
        bool tempFileCreated = false;
        
        try 
        {
            // Open temp file for writing
            std::ofstream out(tempPath, std::ios::out | std::ios::trunc);
            if (!out.is_open())
            {
                if (outError)
                {
                    *outError = "Failed to open temporary scene file: " + tempPath.string();
                }
                LOG_ERROR("SceneRepository", "SaveScene", "failed to open temp file: " + tempPath.string());
                return false;
            }
            tempFileCreated = true;
            
            // Write content with error checking
            out << jsonText;
            if (out.fail() || out.bad())
            {
                if (outError)
                {
                    *outError = "Failed to write to temporary scene file: " + tempPath.string();
                }
                LOG_ERROR("SceneRepository", "SaveScene", "write failed for temp file: " + tempPath.string());
                out.close();
                fs::remove(tempPath, ec); // Ignore error on cleanup
                return false;
            }
            
            // REQ-003: Verify flush
            out.flush();
            if (out.fail() || out.bad())
            {
                if (outError)
                {
                    *outError = "Failed to flush temporary scene file: " + tempPath.string();
                }
                LOG_ERROR("SceneRepository", "SaveScene", "flush failed for temp file: " + tempPath.string());
                out.close();
                fs::remove(tempPath, ec);
                return false;
            }
            
            // REQ-003: Verify close
            out.close();
            if (out.fail() || out.bad())
            {
                if (outError)
                {
                    *outError = "Failed to close temporary scene file: " + tempPath.string();
                }
                LOG_ERROR("SceneRepository", "SaveScene", "close failed for temp file: " + tempPath.string());
                fs::remove(tempPath, ec);
                return false;
            }
            
            // REQ-003: Atomic replace using rename
            // On Windows, std::filesystem::rename may fail if destination exists
            // (e.g. destination is a directory: ERROR_ACCESS_DENIED).
            // Keep the original rename error_code intact for diagnostics; use a
            // separate error_code for cleanup so the failure message is not
            // overwritten by the cleanup result (MSVC STL reuses/sets success
            // text when the secondary operation succeeds).
            fs::rename(tempPath, destPath, ec);
            if (ec)
            {
                const std::string renameErrorMessage = ec.message();

                // If rename failed, try to clean up temp file without
                // disturbing the reported error.
                std::error_code cleanupEc;
                fs::remove(tempPath, cleanupEc);

                if (outError)
                {
                    *outError = "Failed to replace scene file: " + scenePath + " (" + renameErrorMessage + ")";
                }
                LOG_ERROR("SceneRepository", "SaveScene", "rename failed from " + tempPath.string() + " to " + destPath.string() + ": " + renameErrorMessage);
                return false;
            }
            
            // Success: temp file is now the destination
            tempFileCreated = false; // Prevent cleanup in catch block

            // Post-condition check: destination must exist as a regular file.
            // Guards against platform-specific rename semantics where the
            // operation reports success but the destination was not replaced
            // (observed with MSVC STL when the destination path pre-exists as
            // a directory in some code paths).
            std::error_code statEc;
            fs::file_status destStatus = fs::status(destPath, statEc);
            if (statEc || !fs::is_regular_file(destStatus))
            {
                // Rename reported success but destination is not a regular
                // file — treat as failure, clean up temp if still present.
                if (fs::exists(tempPath))
                {
                    std::error_code cleanupEc;
                    fs::remove(tempPath, cleanupEc);
                }

                if (outError)
                {
                    *outError = "Failed to replace scene file: " + scenePath + " (destination is not a regular file after rename)";
                }
                LOG_ERROR("SceneRepository", "SaveScene", "post-rename check failed: destination " + destPath.string() + " is not a regular file");
                return false;
            }

            return true;
        }
        catch (const std::exception& ex)
        {
            // REQ-004: Clean up temp file on any exception
            if (tempFileCreated)
            {
                fs::remove(tempPath, ec);
            }
            
            if (outError)
            {
                *outError = std::string("Exception during scene save: ") + ex.what();
            }
            LOG_ERROR("SceneRepository", "SaveScene", std::string("exception: ") + ex.what());
            return false;
        }
    }
}

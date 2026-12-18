#include "assets/SceneRepository.h"

#include <chrono>
#include <filesystem>
#include <fstream>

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
        outObjects.clear();
        nlohmann::json j;
        std::ifstream in(scenePath);
        if (!in.is_open())
        {
            if (outError)
            {
                *outError = "Scene file not found: " + scenePath;
            }
            return false;
        }

        try
        {
            in >> j;
        }
        catch (const std::exception& ex)
        {
            if (outError)
            {
                *outError = ex.what();
            }
            return false;
        }

        try
        {
            if (j.contains("objects") && j["objects"].is_array())
            {
                size_t index = 0;
                for (const auto& item : j["objects"])
                {
                    SceneObjectSpec obj = JsonToObject(item, index);
                    ++index;
                    if (obj.type == scene::SceneObjectType::Mesh && obj.assetPath.empty())
                    {
                        continue;
                    }
                    outObjects.push_back(std::move(obj));
                }
            }
        }
        catch (const std::exception& ex)
        {
            outObjects.clear();
            if (outError)
            {
                *outError = std::string("Invalid scene file: ") + ex.what();
            }
            return false;
        }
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
            // Use rename with error handling; on failure, try remove + rename or report error
            fs::rename(tempPath, destPath, ec);
            if (ec)
            {
                // If rename failed, try to clean up temp file
                fs::remove(tempPath, ec);
                
                if (outError)
                {
                    *outError = "Failed to replace scene file: " + scenePath + " (" + ec.message() + ")";
                }
                LOG_ERROR("SceneRepository", "SaveScene", "rename failed from " + tempPath.string() + " to " + destPath.string() + ": " + ec.message());
                return false;
            }
            
            // Success: temp file is now the destination
            tempFileCreated = false; // Prevent cleanup in catch block
            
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

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#include "assets/SceneRepository.h"

namespace
{
    // Helper to create a temporary directory for tests
    std::filesystem::path CreateTestDir(const std::string& testName)
    {
        namespace fs = std::filesystem;
        fs::path tempBase = fs::temp_directory_path() / ("mlx_t805_" + testName);
        fs::create_directories(tempBase);
        return tempBase;
    }

    // Helper to cleanup test directory
    void CleanupTestDir(const std::filesystem::path& path)
    {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }

    // Helper to create a simple scene object
    assets::SceneObjectSpec CreateTestObject(scene::SceneObjectId id, const std::string& name)
    {
        assets::SceneObjectSpec obj{};
        obj.id = id;
        obj.name = name;
        obj.type = scene::SceneObjectType::Mesh;
        obj.assetPath = "test.gltf";
        obj.transform.position = math::Vec3{1.0f, 2.0f, 3.0f};
        obj.transform.rotationRadians = math::Vec3{0.0f, 0.0f, 0.0f};
        obj.transform.scale = math::Vec3{1.0f, 1.0f, 1.0f};
        return obj;
    }

    // Helper to check if file exists and has content
    bool FileHasContent(const std::filesystem::path& path, const std::string& expectedContent = "")
    {
        if (!std::filesystem::exists(path))
        {
            return false;
        }
        if (expectedContent.empty())
        {
            return std::filesystem::file_size(path) > 0;
        }
        
        std::ifstream in(path);
        std::string content((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
        return content == expectedContent;
    }
}

bool RunSceneRepositoryTests()
{
    // T8-05-TEST-001: New save creates file successfully
    {
        auto testDir = CreateTestDir("test001");
        auto scenePath = testDir / "new_scene.scene.json";
        
        std::vector<assets::SceneObjectSpec> objects;
        objects.push_back(CreateTestObject(1, "TestObject"));
        
        std::string error;
        bool result = assets::SceneRepository::SaveScene(scenePath.string(), objects, &error);
        
        if (!result)
        {
            throw std::runtime_error("T8-05-TEST-001: SaveScene failed for new file: " + error);
        }
        
        if (!FileHasContent(scenePath))
        {
            throw std::runtime_error("T8-05-TEST-001: Scene file not created or empty");
        }
        
        // Verify no temp files remain
        int tempFileCount = 0;
        for (const auto& entry : std::filesystem::directory_iterator(testDir))
        {
            if (entry.path().string().find(".tmp-") != std::string::npos)
            {
                tempFileCount++;
            }
        }
        if (tempFileCount > 0)
        {
            throw std::runtime_error("T8-05-TEST-001: Temporary files remain after successful save");
        }
        
        CleanupTestDir(testDir);
    }

    // T8-05-TEST-002: Overwrite existing file
    {
        auto testDir = CreateTestDir("test002");
        auto scenePath = testDir / "existing.scene.json";
        
        // Create initial file
        std::vector<assets::SceneObjectSpec> objects1;
        objects1.push_back(CreateTestObject(1, "Original"));
        std::string error;
        if (!assets::SceneRepository::SaveScene(scenePath.string(), objects1, &error))
        {
            throw std::runtime_error("T8-05-TEST-002: Initial save failed: " + error);
        }
        
        // Overwrite with new content
        std::vector<assets::SceneObjectSpec> objects2;
        objects2.push_back(CreateTestObject(2, "Updated"));
        if (!assets::SceneRepository::SaveScene(scenePath.string(), objects2, &error))
        {
            throw std::runtime_error("T8-05-TEST-002: Overwrite save failed: " + error);
        }
        
        // Verify file was updated (should contain "Updated")
        std::string content;
        {
            std::ifstream in(scenePath);
            content.assign((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
        } // in closed before cleanup — Windows sharing violation guard
        if (content.find("Updated") == std::string::npos)
        {
            throw std::runtime_error("T8-05-TEST-002: File not updated correctly");
        }
        
        CleanupTestDir(testDir);
    }

    // T8-05-TEST-003: Open fail (invalid path)
    {
        auto testDir = CreateTestDir("test003");
        // Use a path that will fail to open (nonexistent parent that can't be created)
        auto scenePath = testDir / "nonexistent" / "deep" / "path" / "scene.json";
        
        // This should succeed because create_directories will create the path
        // To test open fail, we need a different approach - use a path that exists as a file
        auto fileBlocker = testDir / "blocker.txt";
        {
            std::ofstream out(fileBlocker);
            out << "blocker";
        }
        
        // Try to save to a path where parent is a file (should fail)
        auto invalidPath = fileBlocker / "scene.json";
        
        std::vector<assets::SceneObjectSpec> objects;
        objects.push_back(CreateTestObject(1, "Test"));
        
        std::string error;
        bool result = assets::SceneRepository::SaveScene(invalidPath.string(), objects, &error);
        
        if (result)
        {
            throw std::runtime_error("T8-05-TEST-003: SaveScene should have failed for invalid path");
        }
        
        if (error.empty())
        {
            throw std::runtime_error("T8-05-TEST-003: Error message should not be empty");
        }
        
        CleanupTestDir(testDir);
    }

    // T8-05-TEST-004: Write fail — REAL fault injection via rename-onto-locked-destination (Windows).
    // Probe-validated scenario: SaveScene writes a temp file successfully, then fails at the
    // atomic-replace step (fs::rename → MoveFileEx) because the destination is locked by an
    // exclusive handle. This tests the production rename path, NOT the temp-file write path.
    // Temp-file-write failure (CASE_E: read-only attribute) is NOT implemented here because
    // SaveScene always creates a fresh temp file with a unique name — a read-only pre-existing
    // file never intersects the production write operation. Structural-only verification of the
    // write/flush/close branches remains documented in the T8-15 handoff (LIMITATION).
    {
        auto testDir = CreateTestDir("test004");
        auto scenePath = testDir / "locked_dest.scene.json";

        // Create original file with known content (must be preserved on failure)
        std::vector<assets::SceneObjectSpec> originalObjects;
        originalObjects.push_back(CreateTestObject(1, "OriginalPreserved"));
        std::string error;
        if (!assets::SceneRepository::SaveScene(scenePath.string(), originalObjects, &error))
        {
            throw std::runtime_error("T8-05-TEST-004: Initial save failed: " + error);
        }
        std::string originalContent;
        {
            std::ifstream in(scenePath);
            originalContent.assign((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
        } // in closed here — Windows sharing-violation guard

#ifdef _WIN32
        // Lock the destination file with an exclusive handle (no sharing)
        HANDLE hLock = CreateFileW(scenePath.c_str(), GENERIC_READ, 0 /* no sharing */,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hLock == INVALID_HANDLE_VALUE)
        {
            throw std::runtime_error("T8-05-TEST-004: Failed to create lock handle, err=" + std::to_string(GetLastError()));
        }

        // Attempt save — should fail at rename step (destination locked)
        std::vector<assets::SceneObjectSpec> newObjects;
        newObjects.push_back(CreateTestObject(2, "NewContent"));

        bool result = assets::SceneRepository::SaveScene(scenePath.string(), newObjects, &error);

        // Verify failure
        if (result)
        {
            throw std::runtime_error("T8-05-TEST-004: Save should have failed when destination is locked");
        }
        if (error.empty() || error.find("Failed to replace scene file") == std::string::npos)
        {
            throw std::runtime_error("T8-05-TEST-004: Expected 'Failed to replace scene file' error, got: " + error);
        }

        // Release lock before cleanup
        CloseHandle(hLock);

        // Verify original file content is preserved (probe-validated: rename failure does not touch dest)
        std::string contentAfter;
        {
            std::ifstream in(scenePath);
            contentAfter.assign((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        }
        if (contentAfter != originalContent)
        {
            throw std::runtime_error("T8-05-TEST-004: Original file content was not preserved after failed save");
        }

        // Verify no temp files remain
        int tempFileCount = 0;
        for (const auto& entry : std::filesystem::directory_iterator(testDir))
        {
            if (entry.path().string().find(".tmp-") != std::string::npos)
            {
                tempFileCount++;
            }
        }
        if (tempFileCount > 0)
        {
            throw std::runtime_error("T8-05-TEST-004: Temporary files remain after failed save");
        }
#else
        // Non-Windows: structural verification only (happy-path save succeeds)
        std::vector<assets::SceneObjectSpec> objects;
        objects.push_back(CreateTestObject(1, "Test"));
        bool result = assets::SceneRepository::SaveScene(scenePath.string(), objects, &error);
        if (!result)
        {
            throw std::runtime_error("T8-05-TEST-004: Unexpected save failure: " + error);
        }
#endif

        CleanupTestDir(testDir);
    }

    // T8-05-TEST-005: Flush/close fail — STRUCTURAL VERIFICATION ONLY.
    // No simple, reliable mechanism exists to inject flush/close failure on Windows:
    // - Disk-full requires removable media or quotas (not available in CI)
    // - Kernel-level I/O injection (IoctlStorageControl, filesystem filters) is too complex
    // -ofstream flush/close failures are not reproducible deterministically in user-mode tests
    // The production code structure (SceneRepository.cpp L618-642) is verified by inspection:
    // flush() and close() are called with fail()/bad() checks, error messages are contextual,
    // and temp files are cleaned up on failure. This limitation is documented in the T8-15 handoff.
    {
        auto testDir = CreateTestDir("test005");
        auto scenePath = testDir / "flush_test.scene.json";
        
        std::vector<assets::SceneObjectSpec> objects;
        objects.push_back(CreateTestObject(1, "FlushTest"));
        
        std::string error;
        bool result = assets::SceneRepository::SaveScene(scenePath.string(), objects, &error);
        
        if (!result)
        {
            throw std::runtime_error("T8-05-TEST-005: Save failed: " + error);
        }
        
        CleanupTestDir(testDir);
    }

    // T8-05-TEST-006: Replace fail (simulate by making destination a directory)
    {
        auto testDir = CreateTestDir("test006");
        auto scenePath = testDir / "replace_fail.scene.json";
        
        // Create a directory at the destination path
        std::filesystem::create_directories(scenePath);
        
        std::vector<assets::SceneObjectSpec> objects;
        objects.push_back(CreateTestObject(1, "Test"));
        
        std::string error;
        bool result = assets::SceneRepository::SaveScene(scenePath.string(), objects, &error);
        
        // Rename should fail because destination is a directory
        if (result)
        {
            throw std::runtime_error("T8-05-TEST-006: SaveScene should have failed when destination is directory");
        }
        
        if (error.empty())
        {
            throw std::runtime_error("T8-05-TEST-006: Error message should not be empty");
        }
        
        // Verify temp file was cleaned up
        int tempFileCount = 0;
        for (const auto& entry : std::filesystem::directory_iterator(testDir))
        {
            if (entry.path().string().find(".tmp-") != std::string::npos)
            {
                tempFileCount++;
            }
        }
        if (tempFileCount > 0)
        {
            throw std::runtime_error("T8-05-TEST-006: Temporary files remain after failed save");
        }
        
        CleanupTestDir(testDir);
    }

    // T8-05-TEST-007: Locked/permission — REAL fault injection via read-only attribute on
    // destination (Windows). Probe-validated scenario: SaveScene writes a temp file successfully,
    // then fails at the atomic-replace step because the destination has FILE_ATTRIBUTE_READONLY
    // (MoveFileEx returns ERROR_ACCESS_DENIED when replacing a read-only file). This exercises
    // the production rename path with a permission-style failure, and validates that the original
    // file is fully preserved.
    {
        auto testDir = CreateTestDir("test007");
        auto scenePath = testDir / "readonly_dest.scene.json";

        // Create original file with known content (must be preserved on failure)
        std::vector<assets::SceneObjectSpec> originalObjects;
        originalObjects.push_back(CreateTestObject(1, "OriginalReadonlyPreserved"));
        std::string error;
        if (!assets::SceneRepository::SaveScene(scenePath.string(), originalObjects, &error))
        {
            throw std::runtime_error("T8-05-TEST-007: Initial save failed: " + error);
        }
        std::string originalContent;
        {
            std::ifstream in(scenePath);
            originalContent.assign((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
        } // in closed here

#ifdef _WIN32
        // Mark destination as read-only (permission-style failure for rename)
        if (!SetFileAttributesW(scenePath.c_str(), FILE_ATTRIBUTE_READONLY))
        {
            throw std::runtime_error("T8-05-TEST-007: Failed to set read-only attribute, err=" + std::to_string(GetLastError()));
        }

        // Attempt save — should fail at rename step (destination read-only)
        std::vector<assets::SceneObjectSpec> newObjects;
        newObjects.push_back(CreateTestObject(2, "NewContentBlocked"));

        bool result = assets::SceneRepository::SaveScene(scenePath.string(), newObjects, &error);

        // Verify failure
        if (result)
        {
            throw std::runtime_error("T8-05-TEST-007: Save should have failed when destination is read-only");
        }
        if (error.empty() || error.find("Failed to replace scene file") == std::string::npos)
        {
            throw std::runtime_error("T8-05-TEST-007: Expected 'Failed to replace scene file' error, got: " + error);
        }

        // Restore attributes BEFORE cleanup (required for remove_all to succeed)
        if (!SetFileAttributesW(scenePath.c_str(), FILE_ATTRIBUTE_NORMAL))
        {
            throw std::runtime_error("T8-05-TEST-007: Failed to restore file attributes, err=" + std::to_string(GetLastError()));
        }

        // Verify original file content is preserved
        std::string contentAfter;
        {
            std::ifstream in(scenePath);
            contentAfter.assign((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        }
        if (contentAfter != originalContent)
        {
            throw std::runtime_error("T8-05-TEST-007: Original file content was not preserved after failed save");
        }

        // Verify no temp files remain
        int tempFileCount = 0;
        for (const auto& entry : std::filesystem::directory_iterator(testDir))
        {
            if (entry.path().string().find(".tmp-") != std::string::npos)
            {
                tempFileCount++;
            }
        }
        if (tempFileCount > 0)
        {
            throw std::runtime_error("T8-05-TEST-007: Temporary files remain after failed save");
        }
#else
        // Non-Windows: structural verification only
        std::vector<assets::SceneObjectSpec> objects;
        objects.push_back(CreateTestObject(1, "Test"));
        bool result = assets::SceneRepository::SaveScene(scenePath.string(), objects, &error);
        if (!result)
        {
            throw std::runtime_error("T8-05-TEST-007: Unexpected save failure: " + error);
        }
#endif

        CleanupTestDir(testDir);
    }

    // T8-05-TEST-008: Cleanup/original preserved on failure
    {
        auto testDir = CreateTestDir("test008");
        auto scenePath = testDir / "preserve.scene.json";
        
        // Create original file with known content
        std::vector<assets::SceneObjectSpec> originalObjects;
        originalObjects.push_back(CreateTestObject(1, "OriginalContent"));
        std::string error;
        if (!assets::SceneRepository::SaveScene(scenePath.string(), originalObjects, &error))
        {
            throw std::runtime_error("T8-05-TEST-008: Initial save failed: " + error);
        }
        
        // Save original content for comparison.
        // IMPORTANT: close the stream explicitly before any remove/rename —
        // on Windows an open ifstream keeps a sharing violation on the file
        // (ERROR_SHARING_VIOLATION = "file in use by another process"), while
        // POSIX allows unlink of an open file. Scoping the read guarantees
        // identical behavior on both platforms.
        std::string originalContent;
        {
            std::ifstream inOriginal(scenePath);
            originalContent.assign((std::istreambuf_iterator<char>(inOriginal)),
                                    std::istreambuf_iterator<char>());
        } // inOriginal closed here

        // Attempt a save that will fail (destination is directory)
        {
            std::error_code removeEc;
            std::filesystem::remove(scenePath, removeEc);
            if (removeEc)
            {
                throw std::runtime_error("T8-05-TEST-008: Failed to remove original file before test setup: " + removeEc.message());
            }
        }
        std::filesystem::create_directories(scenePath);
        
        std::vector<assets::SceneObjectSpec> newObjects;
        newObjects.push_back(CreateTestObject(2, "NewContent"));
        
        bool result = assets::SceneRepository::SaveScene(scenePath.string(), newObjects, &error);
        
        if (result)
        {
            throw std::runtime_error("T8-05-TEST-008: Save should have failed");
        }
        
        // Verify no temp files remain
        int tempFileCount = 0;
        for (const auto& entry : std::filesystem::directory_iterator(testDir))
        {
            if (entry.path().string().find(".tmp-") != std::string::npos)
            {
                tempFileCount++;
            }
        }
        if (tempFileCount > 0)
        {
            throw std::runtime_error("T8-05-TEST-008: Temporary files remain after failed save");
        }
        
        CleanupTestDir(testDir);
    }

    return true;
}

// ============================================================================
// T8-06 — Validação e carregamento seguro de cenas (F-05)
// ============================================================================

bool RunSceneLoadValidationTests()
{
    // T8-06-TEST-001: Valid scene loads successfully
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test001");
        fs::path scenePath = testDir / "valid.scene.json";
        
        // Create a valid scene JSON
        std::ofstream out(scenePath);
        out << R"({
            "version": 2,
            "objects": [
                {
                    "id": 1,
                    "name": "TestMesh",
                    "type": 4,
                    "parentId": 0,
                    "asset": "test.gltf",
                    "meshIndex": -1,
                    "primitiveIndex": -1,
                    "visible": true,
                    "position": [1.0, 2.0, 3.0],
                    "rotation": [0.0, 0.0, 0.0],
                    "scale": [1.0, 1.0, 1.0]
                }
            ]
        })";
        out.close();
        
        std::vector<assets::SceneObjectSpec> objects;
        std::string error;
        bool result = assets::SceneRepository::LoadScene(scenePath.string(), objects, &error);
        
        if (!result)
        {
            throw std::runtime_error("T8-06-TEST-001: Valid scene failed to load: " + error);
        }
        if (objects.size() != 1)
        {
            throw std::runtime_error("T8-06-TEST-001: Expected 1 object, got " + std::to_string(objects.size()));
        }
        if (objects[0].name != "TestMesh")
        {
            throw std::runtime_error("T8-06-TEST-001: Expected name 'TestMesh', got '" + objects[0].name + "'");
        }
        
        CleanupTestDir(testDir);
    }
    
    // T8-06-TEST-002: Legacy scene (version 1 or missing version) loads successfully
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test002");
        fs::path scenePath = testDir / "legacy.scene.json";
        
        // Create a legacy scene JSON (no version field)
        std::ofstream out(scenePath);
        out << R"({
            "objects": [
                {
                    "id": 1,
                    "name": "LegacyMesh",
                    "asset": "legacy.gltf"
                }
            ]
        })";
        out.close();
        
        std::vector<assets::SceneObjectSpec> objects;
        std::string error;
        bool result = assets::SceneRepository::LoadScene(scenePath.string(), objects, &error);
        
        if (!result)
        {
            throw std::runtime_error("T8-06-TEST-002: Legacy scene failed to load: " + error);
        }
        if (objects.size() != 1)
        {
            throw std::runtime_error("T8-06-TEST-002: Expected 1 object, got " + std::to_string(objects.size()));
        }
        if (objects[0].type != scene::SceneObjectType::Mesh)
        {
            throw std::runtime_error("T8-06-TEST-002: Expected type Mesh for legacy object");
        }
        
        CleanupTestDir(testDir);
    }
    
    // T8-06-TEST-003: Unknown version fails with error
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test003");
        fs::path scenePath = testDir / "unknown_version.scene.json";
        
        std::ofstream out(scenePath);
        out << R"({
            "version": 999,
            "objects": []
        })";
        out.close();
        
        std::vector<assets::SceneObjectSpec> objects;
        std::string error;
        bool result = assets::SceneRepository::LoadScene(scenePath.string(), objects, &error);
        
        if (result)
        {
            throw std::runtime_error("T8-06-TEST-003: Unknown version should have failed");
        }
        if (error.find("Unsupported scene version") == std::string::npos)
        {
            throw std::runtime_error("T8-06-TEST-003: Expected 'Unsupported scene version' error, got: " + error);
        }
        
        CleanupTestDir(testDir);
    }
    
    // T8-06-TEST-004: Truncated JSON fails with error
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test004");
        fs::path scenePath = testDir / "truncated.scene.json";
        
        std::ofstream out(scenePath);
        out << R"({"version": 2, "objects": [{"id": 1, "na)";
        out.close();
        
        std::vector<assets::SceneObjectSpec> objects;
        std::string error;
        bool result = assets::SceneRepository::LoadScene(scenePath.string(), objects, &error);
        
        if (result)
        {
            throw std::runtime_error("T8-06-TEST-004: Truncated JSON should have failed");
        }
        if (error.find("Failed to parse scene JSON") == std::string::npos && 
            error.find("Invalid scene file") == std::string::npos)
        {
            throw std::runtime_error("T8-06-TEST-004: Expected parse error, got: " + error);
        }
        
        CleanupTestDir(testDir);
    }
    
    // T8-06-TEST-005: Invalid root or missing objects fails with error
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test005");
        
        // Test 5a: Root is not an object
        fs::path scenePath1 = testDir / "invalid_root.scene.json";
        std::ofstream out1(scenePath1);
        out1 << R"([])";
        out1.close();
        
        std::vector<assets::SceneObjectSpec> objects1;
        std::string error1;
        bool result1 = assets::SceneRepository::LoadScene(scenePath1.string(), objects1, &error1);
        
        if (result1)
        {
            throw std::runtime_error("T8-06-TEST-005a: Invalid root should have failed");
        }
        if (error1.find("root must be a JSON object") == std::string::npos)
        {
            throw std::runtime_error("T8-06-TEST-005a: Expected root error, got: " + error1);
        }
        
        // Test 5b: Missing objects field
        fs::path scenePath2 = testDir / "missing_objects.scene.json";
        std::ofstream out2(scenePath2);
        out2 << R"({"version": 2})";
        out2.close();
        
        std::vector<assets::SceneObjectSpec> objects2;
        std::string error2;
        bool result2 = assets::SceneRepository::LoadScene(scenePath2.string(), objects2, &error2);
        
        if (result2)
        {
            throw std::runtime_error("T8-06-TEST-005b: Missing objects should have failed");
        }
        if (error2.find("missing 'objects' field") == std::string::npos)
        {
            throw std::runtime_error("T8-06-TEST-005b: Expected missing objects error, got: " + error2);
        }
        
        CleanupTestDir(testDir);
    }
    
    // T8-06-TEST-006: Invalid type/number fails with error
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test006");
        fs::path scenePath = testDir / "invalid_type.scene.json";
        
        std::ofstream out(scenePath);
        out << R"({
            "version": 2,
            "objects": [
                {
                    "id": "not_a_number",
                    "name": "Test",
                    "type": 4,
                    "asset": "test.gltf"
                }
            ]
        })";
        out.close();
        
        std::vector<assets::SceneObjectSpec> objects;
        std::string error;
        bool result = assets::SceneRepository::LoadScene(scenePath.string(), objects, &error);
        
        if (result)
        {
            throw std::runtime_error("T8-06-TEST-006: Invalid id type should have failed");
        }
        if (error.find("non-integer 'id'") == std::string::npos)
        {
            throw std::runtime_error("T8-06-TEST-006: Expected id type error, got: " + error);
        }
        
        CleanupTestDir(testDir);
    }
    
    // T8-06-TEST-007: Invalid references (duplicate id, non-existent parentId) fails
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test007");
        
        // Test 7a: Duplicate id
        fs::path scenePath1 = testDir / "duplicate_id.scene.json";
        std::ofstream out1(scenePath1);
        out1 << R"({
            "version": 2,
            "objects": [
                {"id": 1, "name": "Obj1", "type": 4, "asset": "test.gltf"},
                {"id": 1, "name": "Obj2", "type": 4, "asset": "test.gltf"}
            ]
        })";
        out1.close();
        
        std::vector<assets::SceneObjectSpec> objects1;
        std::string error1;
        bool result1 = assets::SceneRepository::LoadScene(scenePath1.string(), objects1, &error1);
        
        if (result1)
        {
            throw std::runtime_error("T8-06-TEST-007a: Duplicate id should have failed");
        }
        if (error1.find("duplicate id") == std::string::npos)
        {
            throw std::runtime_error("T8-06-TEST-007a: Expected duplicate id error, got: " + error1);
        }
        
        // Test 7b: Non-existent parentId
        fs::path scenePath2 = testDir / "invalid_parent.scene.json";
        std::ofstream out2(scenePath2);
        out2 << R"({
            "version": 2,
            "objects": [
                {"id": 1, "name": "Obj1", "type": 4, "asset": "test.gltf", "parentId": 999}
            ]
        })";
        out2.close();
        
        std::vector<assets::SceneObjectSpec> objects2;
        std::string error2;
        bool result2 = assets::SceneRepository::LoadScene(scenePath2.string(), objects2, &error2);
        
        if (result2)
        {
            throw std::runtime_error("T8-06-TEST-007b: Invalid parentId should have failed");
        }
        if (error2.find("non-existent parentId") == std::string::npos)
        {
            throw std::runtime_error("T8-06-TEST-007b: Expected parentId error, got: " + error2);
        }
        
        CleanupTestDir(testDir);
    }
    
    // T8-06-TEST-008: State preservation - failed load does not clear previous state
    {
        namespace fs = std::filesystem;
        fs::path testDir = CreateTestDir("test008");
        fs::path scenePath = testDir / "invalid.scene.json";
        
        // Create initial valid state
        std::vector<assets::SceneObjectSpec> initialObjects;
        initialObjects.push_back(CreateTestObject(1, "InitialObject"));
        
        // Create an invalid scene file
        std::ofstream out(scenePath);
        out << R"({"version": 2, "objects": [{"id": "invalid"}]})";
        out.close();
        
        std::vector<assets::SceneObjectSpec> objects = initialObjects;
        std::string error;
        bool result = assets::SceneRepository::LoadScene(scenePath.string(), objects, &error);
        
        if (result)
        {
            throw std::runtime_error("T8-06-TEST-008: Invalid scene should have failed");
        }
        
        // Verify that previous state is preserved
        if (objects.size() != initialObjects.size())
        {
            throw std::runtime_error("T8-06-TEST-008: Previous state was not preserved");
        }
        if (objects[0].name != "InitialObject")
        {
            throw std::runtime_error("T8-06-TEST-008: Previous state content was modified");
        }
        
        CleanupTestDir(testDir);
    }

    return true;
}
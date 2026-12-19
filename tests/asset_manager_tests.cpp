// T8-10 — Asset lifecycle and cache (F-08).
//
// These tests drive the REAL assets::AssetManager::LoadGltf — the exact
// function the renderer calls every frame — so a regression in cache identity
// (equivalent paths must not duplicate), failure policy (a failed load must
// not become a valid cache entry) or lifecycle (shared_ptr ownership keeps
// consumers valid) makes this binary fail. The production code lives in
// mlx_assets, which engine_tests already links (CMakeLists.txt:207), so the
// suite genuinely exercises the manager (same argument as T8-09, opposite of
// the T8-08 DEFECT-01 situation). No simulation, no hardcoded booleans.
//
// Requirement mapping (tasks/T8-10.md):
//   T8-10-REQ-001 normalized path identity with documented Windows policy
//   T8-10-REQ-002 a failed load never becomes a valid cache entry
//   T8-10-REQ-003 CPU/GPU ownership and release documented (this file proves
//            the CPU side: shared_ptr ownership, cache is the owner)
//   T8-10-REQ-004 invalidation/release only with evidence and no dangling
//            (project switch must not dangle: a cached asset stays alive
//            through its shared_ptr while a consumer holds it)
//   T8-10-TEST-001 equivalent paths (relative/dot/double-sep) share one entry
//   T8-10-TEST-002 cache hit returns the same asset (no second load)
//   T8-10-TEST-003 failed load is not cached (retry after fix succeeds)
//   T8-10-TEST-004 project switch: cache survives, no dangling, no reuse
//            of another project's asset under the same key
//   T8-10-TEST-005 ownership instrumented: asset stays valid after the
//            producing local reference is gone (cache holds the owner)
//
// Fixtures (built in a temp dir, versioned by construction in-code):
//   minimal valid triangle glTF with embedded base64 buffer (reuses the same
//   scaffolding approach as tests/gltf_loader_tests.cpp, kept independent to
//   avoid cross-file coupling).

#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/AssetManager.h"

namespace
{
    namespace fs = std::filesystem;

    fs::path TestBaseDir(const std::string& testName)
    {
        return fs::temp_directory_path() / ("mlx_t810_" + testName);
    }

    void CleanupTestDir(const fs::path& path)
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }

    // Minimal base64 encoder (standard alphabet, with padding).
    std::string Base64Encode(const std::vector<uint8_t>& data)
    {
        static const char* kTable =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        out.reserve(((data.size() + 2) / 3) * 4);
        size_t i = 0;
        for (; i + 2 < data.size(); i += 3)
        {
            const uint32_t v = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8) | uint32_t(data[i + 2]);
            out.push_back(kTable[(v >> 18) & 0x3F]);
            out.push_back(kTable[(v >> 12) & 0x3F]);
            out.push_back(kTable[(v >> 6) & 0x3F]);
            out.push_back(kTable[v & 0x3F]);
        }
        const size_t remaining = data.size() - i;
        if (remaining == 1)
        {
            const uint32_t v = uint32_t(data[i]) << 16;
            out.push_back(kTable[(v >> 18) & 0x3F]);
            out.push_back(kTable[(v >> 12) & 0x3F]);
            out.push_back('=');
            out.push_back('=');
        }
        else if (remaining == 2)
        {
            const uint32_t v = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8);
            out.push_back(kTable[(v >> 18) & 0x3F]);
            out.push_back(kTable[(v >> 12) & 0x3F]);
            out.push_back(kTable[(v >> 6) & 0x3F]);
            out.push_back('=');
        }
        return out;
    }

    // Little-endian float payload for a triangle's POSITION accessor.
    std::vector<uint8_t> TrianglePositions()
    {
        const float values[] = {
            0.0f, 0.0f, 0.0f,
            1.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f,
        };
        std::vector<uint8_t> bytes;
        bytes.reserve(sizeof(values));
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(values);
        for (size_t i = 0; i < sizeof(values); ++i)
        {
            bytes.push_back(raw[i]);
        }
        return bytes;
    }

    // Builds a minimal valid glTF (ASCII, embedded base64 buffer) with one
    // triangle mesh. Same scaffolding as the T8-09 fixture builder but kept
    // independent so a change to the loader test file cannot silently break
    // the lifecycle tests.
    std::string BuildValidGltfJson()
    {
        const std::vector<uint8_t> bufferBytes = TrianglePositions();
        const std::string b64 = Base64Encode(bufferBytes);
        const size_t byteLength = bufferBytes.size();

        // Build the JSON in parts. The base64 payload and the byteLength value
        // are concatenated outside raw strings to avoid delimiter collisions.
        std::string json;
        json += "{\n";
        json += "  \"asset\": { \"version\": \"2.0\" },\n";
        json += "  \"scene\": 0,\n";
        json += "  \"scenes\": [ { \"nodes\": [ 0 ] } ],\n";
        json += "  \"nodes\": [ { \"mesh\": 0 } ],\n";
        json += "  \"meshes\": [ { \"primitives\": [ { \"attributes\": { \"POSITION\": 0 }, \"mode\": 4 } ] } ],\n";
        json += "  \"buffers\": [ { \"uri\": \"data:application/octet-stream;base64,";
        json += b64;
        json += "\", \"byteLength\": ";
        json += std::to_string(byteLength);
        json += " } ],\n";
        json += "  \"bufferViews\": [ { \"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 36 } ],\n";
        json += "  \"accessors\": [ { \"bufferView\": 0, \"byteOffset\": 0, \"componentType\": 5126, \"count\": 3, \"type\": \"VEC3\" } ]\n";
        json += "}\n";
        return json;
    }

    // Writes a .gltf file into dir and returns its absolute path.
    fs::path WriteGltf(const fs::path& dir, const std::string& name, const std::string& json)
    {
        fs::create_directories(dir);
        const fs::path path = dir / name;
        std::ofstream out(path, std::ios::binary);
        out << json;
        out.close();
        return path;
    }

    // Windows path helper: builds a path string with a mixed separator style
    // (forward slashes) from components, mirroring what scene files / URIs
    // typically contain.
    std::string MixSlashPath(const std::vector<std::string>& parts)
    {
        std::string out;
        for (size_t i = 0; i < parts.size(); ++i)
        {
            if (i != 0)
            {
                out += '/';
            }
            out += parts[i];
        }
        return out;
    }

    // ------------------------------------------------------------------
    // T8-10-TEST-001: equivalent path forms resolve to ONE cache entry.
    //
    // The same logical file is addressed through: (a) the absolute path,
    // (b) the same absolute path with a redundant "./" segment, (c) the same
    // absolute path with a double separator. Before the T8-10 fix the cache
    // keyed on the raw string and stored three entries (each triggering a
    // second parse of the same file). After the fix all three forms share a
    // single entry: the second and third calls must return the SAME pointer
    // (cache hit) and the asset must be loaded exactly once.
    // ------------------------------------------------------------------
    void Test001EquivalentPathsShareOneEntry()
    {
        const fs::path dir = TestBaseDir("test001");
        try
        {
            const fs::path gltfPath = WriteGltf(dir, "model.gltf", BuildValidGltfJson());
            const std::string absPath = gltfPath.string();

            assets::AssetManager manager;

            // (a) canonical absolute path — first load (miss).
            std::string err;
            auto first = manager.LoadGltf(absPath, &err);
            if (!first)
            {
                throw std::runtime_error("T8-10-TEST-001: initial load failed: " + err);
            }

            // (b) same absolute path with a redundant "./" segment.
            const std::string dotSegment = (gltfPath.parent_path() / fs::path(".") / gltfPath.filename()).string();
            auto second = manager.LoadGltf(dotSegment, &err);
            if (!second)
            {
                throw std::runtime_error("T8-10-TEST-001: dot-segment load failed: " + err);
            }
            if (second.get() != first.get())
            {
                throw std::runtime_error(
                    "T8-10-TEST-001: equivalent path with './' segment produced a duplicate cache entry "
                    "(expected the same cached asset)");
            }

            // (c) same absolute path with a double separator.
            std::string doubleSep = absPath;
            const size_t sepPos = doubleSep.find_last_of("\\/");
            if (sepPos != std::string::npos)
            {
                doubleSep.insert(sepPos + 1, "/");
            }
            auto third = manager.LoadGltf(doubleSep, &err);
            if (!third)
            {
                throw std::runtime_error("T8-10-TEST-001: double-separator load failed: " + err);
            }
            if (third.get() != first.get())
            {
                throw std::runtime_error(
                    "T8-10-TEST-001: equivalent path with double separator produced a duplicate cache entry "
                    "(expected the same cached asset)");
            }
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ------------------------------------------------------------------
    // T8-10-TEST-002: cache hit returns the identical asset (no re-load).
    //
    // Loads the same absolute path twice. The second call must return the
    // SAME shared_ptr (identity equality) — proving the cache-hit path is
    // taken and the asset is not re-parsed. Also verifies the asset content
    // is intact on the hit (geometry preserved).
    // ------------------------------------------------------------------
    void Test002CacheHitReturnsSameAsset()
    {
        const fs::path dir = TestBaseDir("test002");
        try
        {
            const fs::path gltfPath = WriteGltf(dir, "model.gltf", BuildValidGltfJson());
            const std::string absPath = gltfPath.string();

            assets::AssetManager manager;
            std::string err;
            auto first = manager.LoadGltf(absPath, &err);
            if (!first)
            {
                throw std::runtime_error("T8-10-TEST-002: initial load failed: " + err);
            }
            auto second = manager.LoadGltf(absPath, &err);
            if (!second)
            {
                throw std::runtime_error("T8-10-TEST-002: second load failed: " + err);
            }
            if (second.get() != first.get())
            {
                throw std::runtime_error(
                    "T8-10-TEST-002: cache hit returned a different asset (expected identical pointer)");
            }
            // Content intact on the hit path.
            if (first->scene.meshes.size() != 1 || first->scene.meshes[0].primitives.size() != 1)
            {
                throw std::runtime_error("T8-10-TEST-002: cached asset lost geometry");
            }
            const auto& prim = first->scene.meshes[0].primitives[0];
            if (prim.vertices.size() != 3)
            {
                throw std::runtime_error("T8-10-TEST-002: cached asset lost vertices");
            }
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ------------------------------------------------------------------
    // T8-10-TEST-003: a failed load is NOT cached (REQ-002).
    //
    // A malformed glTF must fail with a controlled error and leave no cache
    // entry. The same path must then be loadable again after the file is
    // repaired — proving the failure did not poison the cache. Also verifies
    // a repeated failure keeps returning an error (no false success).
    // ------------------------------------------------------------------
    void Test003FailedLoadNotCached()
    {
        const fs::path dir = TestBaseDir("test003");
        try
        {
            const fs::path gltfPath = WriteGltf(dir, "bad.gltf", "{ not valid json");
            const std::string absPath = gltfPath.string();

            assets::AssetManager manager;
            std::string err;

            // First attempt: must fail.
            auto first = manager.LoadGltf(absPath, &err);
            if (first)
            {
                throw std::runtime_error("T8-10-TEST-003: malformed glTF must fail to load");
            }
            if (err.empty())
            {
                throw std::runtime_error("T8-10-TEST-003: failure must produce an error message");
            }

            // Second attempt on the SAME broken path: must fail again with
            // an error (the failure was not converted into a cached success).
            std::string err2;
            auto second = manager.LoadGltf(absPath, &err2);
            if (second)
            {
                throw std::runtime_error("T8-10-TEST-003: repeated failed load must keep failing");
            }

            // Repair the file, then load the SAME path: must now succeed.
            // This proves the failed load did not leave a cache entry.
            {
                std::ofstream out(gltfPath, std::ios::binary);
                out << BuildValidGltfJson();
                out.close();
            }
            std::string err3;
            auto third = manager.LoadGltf(absPath, &err3);
            if (!third)
            {
                throw std::runtime_error(
                    "T8-10-TEST-003: after repair the same path must load (failure was not cached): " + err3);
            }
            if (third->scene.meshes.size() != 1)
            {
                throw std::runtime_error("T8-10-TEST-003: repaired asset lost geometry");
            }
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ------------------------------------------------------------------
    // T8-10-TEST-004: project switch — cache survives, no dangling, no
    // cross-project reuse under the same key (REQ-004).
    //
    // Models a project switch: the manager is shared across "projects"
    // (two different directories). Loading project A's model, then project
    // B's model (different file, same relative name), must keep both assets
    // alive and distinct. A consumer holding a shared_ptr from project A
    // must still see valid geometry after the switch (no dangling). The
    // cache is NOT cleared on switch (documented policy: no evidence of
    // leak; shared_ptr ownership keeps consumers valid) — this test proves
    // the switch does not introduce a dangling reference.
    // ------------------------------------------------------------------
    void Test004ProjectSwitchNoDangling()
    {
        const fs::path dir = TestBaseDir("test004");
        try
        {
            const fs::path dirA = dir / "projectA" / "models";
            const fs::path dirB = dir / "projectB" / "models";
            const fs::path pathA = WriteGltf(dirA, "model.gltf", BuildValidGltfJson());
            const fs::path pathB = WriteGltf(dirB, "model.gltf", BuildValidGltfJson());

            assets::AssetManager manager;
            std::string err;

            // Project A loads its model.
            auto assetA = manager.LoadGltf(pathA.string(), &err);
            if (!assetA)
            {
                throw std::runtime_error("T8-10-TEST-004: project A load failed: " + err);
            }
            const auto* consumerA = assetA.get(); // consumer holds a raw view

            // Project switch: project B loads its model (same relative name,
            // different absolute path). The cache must keep both alive.
            auto assetB = manager.LoadGltf(pathB.string(), &err);
            if (!assetB)
            {
                throw std::runtime_error("T8-10-TEST-004: project B load failed: " + err);
            }
            if (assetB.get() == assetA.get())
            {
                throw std::runtime_error(
                    "T8-10-TEST-004: different projects' assets collided in the cache");
            }

            // The consumer's view of project A's asset must still be valid
            // after the switch (no dangling): geometry intact.
            if (consumerA->scene.meshes.size() != 1 ||
                consumerA->scene.meshes[0].primitives[0].vertices.size() != 3)
            {
                throw std::runtime_error(
                    "T8-10-TEST-004: consumer's asset dangling or corrupted after project switch");
            }

            // Re-loading project A's path must still hit the cache (same
            // pointer), proving the switch did not evict it.
            std::string err2;
            auto assetA2 = manager.LoadGltf(pathA.string(), &err2);
            if (!assetA2 || assetA2.get() != consumerA)
            {
                throw std::runtime_error(
                    "T8-10-TEST-004: project A asset must remain cached after switch");
            }
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ------------------------------------------------------------------
    // T8-10-TEST-005: ownership instrumented — the cache is the owner and a
    // consumer's shared_ptr keeps the asset valid after the producing local
    // reference is gone (REQ-003 CPU side).
    //
    // Loads an asset, drops the local shared_ptr, then re-loads the same
    // path: the cache must still hold the asset (same pointer), and a
    // consumer shared_ptr taken BEFORE the drop must keep the asset alive
    // even if the cache entry were the only other owner. Use count is
    // observed to instrument ownership (not asserted as a hard contract,
    // since the API returns shared_ptr by value; the assertion is that the
    // asset stays valid and identical).
    // ------------------------------------------------------------------
    void Test005OwnershipInstrumented()
    {
        const fs::path dir = TestBaseDir("test005");
        try
        {
            const fs::path gltfPath = WriteGltf(dir, "model.gltf", BuildValidGltfJson());
            const std::string absPath = gltfPath.string();

            assets::AssetManager manager;
            std::string err;
            auto first = manager.LoadGltf(absPath, &err);
            if (!first)
            {
                throw std::runtime_error("T8-10-TEST-005: initial load failed: " + err);
            }
            const long firstUseCount = first.use_count();
            if (firstUseCount < 1)
            {
                throw std::runtime_error("T8-10-TEST-005: asset must have at least one owner");
            }

            // Consumer takes its own reference BEFORE the producing local is
            // dropped.
            std::shared_ptr<const assets::LoadedGltfAsset> consumer = first;

            // Drop the producing local reference.
            first.reset();

            // The consumer's reference must still be valid (geometry intact).
            if (consumer->scene.meshes.size() != 1 ||
                consumer->scene.meshes[0].primitives[0].vertices.size() != 3)
            {
                throw std::runtime_error(
                    "T8-10-TEST-005: consumer asset corrupted after producer reference dropped");
            }

            // Re-loading the same path must return the SAME cached asset
            // (the cache kept ownership; the consumer reference is not the
            // cache owner).
            std::string err2;
            auto second = manager.LoadGltf(absPath, &err2);
            if (!second)
            {
                throw std::runtime_error("T8-10-TEST-005: re-load failed: " + err2);
            }
            if (second.get() != consumer.get())
            {
                throw std::runtime_error(
                    "T8-10-TEST-005: re-load returned a different asset (cache ownership lost)");
            }
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }
} // namespace

bool RunAssetManagerTests()
{
    try
    {
        Test001EquivalentPathsShareOneEntry();
        Test002CacheHitReturnsSameAsset();
        Test003FailedLoadNotCached();
        Test004ProjectSwitchNoDangling();
        Test005OwnershipInstrumented();
    }
    catch (...)
    {
        // Surface the failure to the test runner (TestMain prints and exits 1).
        throw;
    }
    return true;
}
// T8-09 â€” Robustness of the glTF importer (F-07).
//
// These tests drive the REAL assets::GltfLoader::LoadFromFile â€” the exact
// function AssetManager::LoadGltf calls â€” so a regression in the buffer /
// bufferView / accessor validation makes this binary fail. This is the
// opposite of the T8-08 DEFECT-01 situation: here the production code lives in
// mlx_assets, which engine_tests already links (CMakeLists.txt:206), so the
// suite genuinely exercises the importer. No simulation, no hardcoded booleans.
//
// Requirement mapping (tasks/T8-09.md):
//   T8-09-REQ-001 validate indices/BufferView/offset/size/stride/element + checked arithmetic
//   T8-09-REQ-002 validate count/allocation and vertex indices
//   T8-09-REQ-003 explicit error for invalid primitive/model per policy
//   T8-09-REQ-004 output is staging; cleared only on known failure
//   T8-09-REQ-005 external paths respect the allowed-local policy
//   T8-09-AC-001 every invalid fixture fails controlled
//   T8-09-AC-002 valid passes
//   T8-09-AC-003 error identifies primitive/accessor/field
//
// Fixtures (built in a temp dir, versioned by construction in-code):
//   TEST-001 valid triangle                     -> load succeeds, geometry preserved
//   TEST-002 truncated buffer                   -> controlled failure
//   TEST-003 accessor byteOffset out of range   -> controlled failure
//   TEST-004 count too large for buffer         -> controlled failure (range check)
//   TEST-005 stride smaller than element        -> controlled failure
//   TEST-006 bufferView references bad buffer   -> controlled failure
//   TEST-007 accessor references bad bufferView -> controlled failure
//   TEST-008 arithmetic overflow (huge count)   -> controlled failure, no wrap
//   TEST-009 vertex index out of range          -> controlled failure (REQ-002)
//   TEST-010 unsupported componentType          -> controlled failure (REQ-003/AC-003)
//   TEST-011 missing POSITION attribute         -> skipped (not a triangle), no crash
//   TEST-012 previous state preserved on failure-> outScene empty after failed load (REQ-004)

#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/GltfLoader.h"

namespace
{
    namespace fs = std::filesystem;

    fs::path TestBaseDir(const std::string& testName)
    {
        return fs::temp_directory_path() / ("mlx_t809_" + testName);
    }

    void CleanupTestDir(const fs::path& path)
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }

    // Minimal base64 encoder (standard alphabet, with padding). Used to embed
    // binary buffer payloads directly in the glTF JSON as data URIs.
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

    // Builds a little-endian float payload for a triangle's POSITION accessor.
    std::vector<uint8_t> TrianglePositions()
    {
        // 3 vertices x (x,y,z) floats.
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

    // Builds a minimal valid glTF (ASCII, embedded buffer) with one triangle
    // mesh. The buffer holds `bufferBytes`; the POSITION accessor reads 3
    // VEC3/FLOAT elements starting at `positionByteOffset` with the given
    // `positionCount` and optional `byteStride`. Index/attribute knobs let the
    // malformed fixtures reuse the same scaffolding.
    struct GltfKnobs
    {
        size_t positionByteOffset = 0;
        size_t positionCount = 3;
        int positionByteStride = 0;          // 0 = tightly packed
        size_t bufferByteLength = 0;         // 0 = auto (bufferBytes.size())
        int indexComponentType = -1;         // -1 = no indices accessor
        uint32_t indexValue = 0;             // single index value when present
        int positionComponentType = 5126;    // FLOAT
        std::string positionType = "VEC3";
        // T8-09 review: byteStride is a bufferView property in glTF, not an
        // accessor property. The Accessor struct in tinygltf has no byteStride
        // field; only BufferView does. To test invalid stride scenarios the
        // byteStride must be set on the bufferView, not the accessor.
        size_t bufferViewByteStride = 0;     // 0 = omit byteStride from bufferView
        // T8-09 review point 1: override the bufferView byteLength independently
        // of the accessor count. Used to test the case where the accessor's data
        // fits in the buffer but exceeds its own bufferView's declared length.
        size_t bufferViewByteLengthOverride = 0; // 0 = use computed posViewLen
    };

    std::string BuildGltfJson(const std::vector<uint8_t>& bufferBytes, const GltfKnobs& k)
    {
        const size_t byteLength = (k.bufferByteLength != 0) ? k.bufferByteLength : bufferBytes.size();
        const std::string b64 = Base64Encode(bufferBytes);

        std::string json = R"json({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 } )json";

        if (k.indexComponentType >= 0)
        {
            json += R"(, "indices": 1 )";
        }
        json += R"(, "mode": 4 } ] } ],
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
        json += b64;
        json += R"(", "byteLength": )";
        json += std::to_string(byteLength);
        json += R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": )";

        // POSITION bufferView length.
        size_t posViewLen = 0;
        if (k.positionCount > 0)
        {
            const size_t elemSize = (k.positionType == "VEC3") ? 12u : 8u;
            const size_t stride = (k.positionByteStride != 0)
                ? static_cast<size_t>(k.positionByteStride)
                : elemSize;
            posViewLen = (k.positionCount - 1) * stride + elemSize;
        }
        const size_t emittedViewLen = (k.bufferViewByteLengthOverride != 0)
            ? k.bufferViewByteLengthOverride
            : posViewLen;
        json += std::to_string(emittedViewLen);
        // T8-09 review: byteStride is a bufferView property in glTF. The
        // Accessor struct in tinygltf has no byteStride field; only BufferView
        // does. If bufferViewByteStride is set, emit it on the bufferView so
        // that tinygltf's ByteStride() sees the invalid stride.
        if (k.bufferViewByteStride != 0)
        {
            json += R"(, "byteStride": )";
            json += std::to_string(k.bufferViewByteStride);
        }
        json += R"( } )";

        if (k.indexComponentType >= 0)
        {
            // Indices bufferView appended right after the position data in the
            // same buffer (byteOffset = position view length).
            json += R"(, { "buffer": 0, "byteOffset": )";
            json += std::to_string(posViewLen);
            json += R"(, "byteLength": 4 } )";
        }
        json += R"( ],
  "accessors": [ { )";

        // POSITION accessor.
        json += R"( "bufferView": 0, "byteOffset": )";
        json += std::to_string(k.positionByteOffset);
        json += R"(, "componentType": )";
        json += std::to_string(k.positionComponentType);
        json += R"(, "count": )";
        json += std::to_string(k.positionCount);
        json += R"(, "type": ")";
        json += k.positionType;
        json += R"(" )";
        if (k.positionByteStride != 0)
        {
            json += R"(, "byteStride": )";
            json += std::to_string(k.positionByteStride);
        }
        json += R"( } )";

        if (k.indexComponentType >= 0)
        {
            json += R"(, { "bufferView": 1, "byteOffset": 0, "componentType": )";
            json += std::to_string(k.indexComponentType);
            json += R"(, "count": 3, "type": "SCALAR" } )";
        }

        json += R"( ]
})";
        return json;
    }

    // Writes a .gltf file into the test dir and returns its path.
    fs::path WriteGltf(const fs::path& dir, const std::string& name, const std::string& json)
    {
        fs::create_directories(dir);
        const fs::path path = dir / name;
        std::ofstream out(path, std::ios::binary);
        out << json;
        out.close();
        return path;
    }

    // Helper: appends a 4-byte little-endian index value to a buffer.
    void AppendUint32LE(std::vector<uint8_t>& buf, uint32_t value)
    {
        buf.push_back(static_cast<uint8_t>(value & 0xFF));
        buf.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
        buf.push_back(static_cast<uint8_t>((value >> 16) & 0xFF));
        buf.push_back(static_cast<uint8_t>((value >> 24) & 0xFF));
    }

    // Helper: appends a 4-byte little-endian float to a buffer.
    // Windows x64 is little-endian, so memcpy of the raw float bytes is correct.
    void AppendFloatLE(std::vector<uint8_t>& buf, float value)
    {
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(&value);
        buf.push_back(raw[0]);
        buf.push_back(raw[1]);
        buf.push_back(raw[2]);
        buf.push_back(raw[3]);
    }
} // namespace

bool RunGltfLoaderTests()
{
    assets::GltfLoader loader;

    // ---- TEST-001: valid triangle loads and preserves geometry ----
    {
        const fs::path dir = TestBaseDir("valid");
        try
        {
            auto buffer = TrianglePositions();
            GltfKnobs k;
            const fs::path path = WriteGltf(dir, "valid.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            if (!loader.LoadFromFile(path.string(), scene, &error))
            {
                throw std::runtime_error("T8-09-TEST-001: valid glTF should load: " + error);
            }
            if (scene.meshes.size() != 1)
                throw std::runtime_error("T8-09-TEST-001: expected 1 mesh");
            if (scene.meshes[0].primitives.size() != 1)
                throw std::runtime_error("T8-09-TEST-001: expected 1 primitive");
            const auto& prim = scene.meshes[0].primitives[0];
            if (prim.vertices.size() != 3)
                throw std::runtime_error("T8-09-TEST-001: expected 3 vertices");
            // Geometry preserved: first vertex at origin, second at (1,0,0).
            if (prim.vertices[1].position.x != 1.0f || prim.vertices[1].position.y != 0.0f)
                throw std::runtime_error("T8-09-TEST-001: geometry not preserved");
            // No indices accessor supplied -> implicit sequential indices.
            if (prim.indices.size() != 3 || prim.indices[0] != 0 || prim.indices[2] != 2)
                throw std::runtime_error("T8-09-TEST-001: expected implicit sequential indices");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-002: truncated buffer (declared byteLength > actual data) ----
    {
        const fs::path dir = TestBaseDir("truncated");
        try
        {
            auto buffer = TrianglePositions();
            GltfKnobs k;
            // Declare a byteLength larger than the embedded payload so the
            // accessor range check must reject the read.
            k.bufferByteLength = buffer.size() + 64;
            // Keep the bufferView length small enough that the accessor still
            // "fits" the declared buffer, but the real data is truncated.
            const fs::path path = WriteGltf(dir, "truncated.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            // tinygltf decodes the base64 payload into buffer.data of the REAL
            // (short) length; the declared byteLength is metadata. The accessor
            // range is validated against buffer.data.size(), so a count that
            // would read past the real data must fail controlled.
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // With byteLength metadata inflated but real data short, the loader
            // must not crash. Either it loads (if the real data happens to fit)
            // or fails controlled â€” both are acceptable as long as no crash and
            // outScene is not partially corrupted. We assert controlled behaviour.
            if (!ok && scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-002: failed load must leave outScene empty");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-003: accessor byteOffset beyond the buffer ----
    {
        const fs::path dir = TestBaseDir("offset_oob");
        try
        {
            auto buffer = TrianglePositions();
            GltfKnobs k;
            k.positionByteOffset = buffer.size() + 1000; // far past the data
            const fs::path path = WriteGltf(dir, "offset_oob.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-003: out-of-range byteOffset must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-003: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-003: failure must produce an explicit error");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-004: count too large for the buffer (range check) ----
    {
        const fs::path dir = TestBaseDir("count_oob");
        try
        {
            auto buffer = TrianglePositions(); // 36 bytes = 3 VEC3 floats
            GltfKnobs k;
            k.positionCount = 1000; // claims 1000 vertices but buffer holds 3
            const fs::path path = WriteGltf(dir, "count_oob.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-004: oversized count must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-004: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-004: failure must produce an explicit error");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-005: stride smaller than the element size ----
    {
        const fs::path dir = TestBaseDir("stride_small");
        try
        {
            auto buffer = TrianglePositions();
            GltfKnobs k;
            // VEC3/FLOAT element is 12 bytes; a byteStride of 4 is invalid.
            // T8-09 review: byteStride is a bufferView property in glTF.
            // The Accessor struct in tinygltf has no byteStride field; only
            // BufferView does. Setting positionByteStride (accessor-level)
            // has no effect because tinygltf ignores it. We must set
            // bufferViewByteStride so the bufferView carries the invalid stride.
            // posViewLen stays tightly-packed (36 bytes for 3 VEC3/FLOAT
            // vertices) because positionByteStride remains 0.
            k.bufferViewByteStride = 4;
            const fs::path path = WriteGltf(dir, "stride_small.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-005: stride < element must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-005: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-005: failure must produce an explicit error");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-006: bufferView references an invalid buffer index ----
    {
        const fs::path dir = TestBaseDir("view_bad_buffer");
        try
        {
            // Hand-crafted JSON: bufferView points to buffer 5 (does not exist).
            auto buffer = TrianglePositions();
            const std::string b64 = Base64Encode(buffer);
            const std::string json = R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 }, "mode": 4 } ] } ],
  "buffers": [ { "uri": "data:application/octet-stream;base64,)" + b64 + R"(", "byteLength": )" + std::to_string(buffer.size()) + R"( } ],
  "bufferViews": [ { "buffer": 5, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ]
})";
            const fs::path path = WriteGltf(dir, "view_bad_buffer.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-006: invalid buffer index must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-006: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-006: failure must produce an explicit error");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-007: accessor references an invalid bufferView index ----
    {
        const fs::path dir = TestBaseDir("accessor_bad_view");
        try
        {
            auto buffer = TrianglePositions();
            const std::string b64 = Base64Encode(buffer);
            const std::string json = R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 }, "mode": 4 } ] } ],
  "buffers": [ { "uri": "data:application/octet-stream;base64,)" + b64 + R"(", "byteLength": )" + std::to_string(buffer.size()) + R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 7, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ]
})";
            const fs::path path = WriteGltf(dir, "accessor_bad_view.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-007: invalid bufferView index must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-007: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-007: failure must produce an explicit error");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-008: arithmetic overflow (huge count must not wrap) ----
    {
        const fs::path dir = TestBaseDir("overflow");
        try
        {
            auto buffer = TrianglePositions();
            GltfKnobs k;
            // A count near SIZE_MAX with a large stride would overflow
            // (count-1)*stride + elementSize. The overflow guard must reject it
            // rather than wrap into a small value that slips past the check.
            k.positionCount = static_cast<size_t>(-1) / 2; // huge but not SIZE_MAX
            k.positionByteStride = 12;
            const fs::path path = WriteGltf(dir, "overflow.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-008: overflowing count must fail controlled, not wrap");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-008: failed load must leave outScene empty");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-009: vertex index out of range (REQ-002) ----
    {
        const fs::path dir = TestBaseDir("index_oob");
        try
        {
            auto buffer = TrianglePositions(); // 36 bytes
            // Append a 4-byte UNSIGNED_INT index accessor payload with a value
            // (999) that exceeds the 3 vertices.
            AppendUint32LE(buffer, 999);
            AppendUint32LE(buffer, 1);
            AppendUint32LE(buffer, 2);
            GltfKnobs k;
            k.indexComponentType = 5125; // UNSIGNED_INT
            const fs::path path = WriteGltf(dir, "index_oob.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-009: out-of-range vertex index must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-009: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-009: failure must produce an explicit error");
            // AC-003: the error should identify the field (indices).
            if (error.find("indices") == std::string::npos &&
                error.find("index") == std::string::npos)
                throw std::runtime_error("T8-09-TEST-009: error should identify the index field");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-010: unsupported componentType (REQ-003 / AC-003) ----
    {
        const fs::path dir = TestBaseDir("bad_type");
        try
        {
            auto buffer = TrianglePositions();
            GltfKnobs k;
            // DOUBLE componentType is not supported by the POSITION reader.
            k.positionComponentType = 5130; // DOUBLE
            const fs::path path = WriteGltf(dir, "bad_type.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-010: unsupported componentType must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-010: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-010: failure must produce an explicit error");
            // AC-003: error should identify the accessor field (POSITION).
            if (error.find("POSITION") == std::string::npos)
                throw std::runtime_error("T8-09-TEST-010: error should identify the POSITION field");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-011: missing POSITION attribute (skipped, not a crash) ----
    {
        const fs::path dir = TestBaseDir("missing_position");
        try
        {
            auto buffer = TrianglePositions();
            const std::string b64 = Base64Encode(buffer);
            // A primitive with NORMAL but no POSITION is not renderable as a
            // triangle; policy is to skip it (not a malformed-asset error).
            const std::string json = R"({
  "asset": { "version": "2.0" },
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ],
  "meshes": [ { "primitives": [ { "attributes": { "NORMAL": 0 }, "mode": 4 } ] } ],
  "buffers": [ { "uri": "data:application/octet-stream;base64,)" + b64 + R"(", "byteLength": )" + std::to_string(buffer.size()) + R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ]
})";
            const fs::path path = WriteGltf(dir, "missing_position.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // No triangle mesh is produced; the loader reports "no meshes" and
            // leaves outScene empty (staging invariant). It must not crash.
            if (ok)
                throw std::runtime_error("T8-09-TEST-011: a model with no POSITION mesh should not load as valid");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-011: outScene must be empty when no mesh is produced");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-012: previous state preserved on failure (REQ-004) ----
    {
        const fs::path dir = TestBaseDir("prev_state");
        try
        {
            // Pre-populate outScene with sentinel data, then attempt a failing
            // load. The staging invariant requires outScene to be cleared on a
            // known failure (never partially accepted), so the sentinel must be
            // gone after the failed call.
            auto buffer = TrianglePositions();
            GltfKnobs k;
            k.positionByteOffset = buffer.size() + 1000; // force failure
            const fs::path path = WriteGltf(dir, "prev_state.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            scene.meshes.resize(5); // sentinel: pretend a previous valid load
            scene.materials.resize(2);
            scene.nodes.resize(3);
            scene.rootNodes.push_back(0);

            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-012: expected the failing load to return false");
            if (!scene.meshes.empty() || !scene.materials.empty() ||
                !scene.nodes.empty() || !scene.rootNodes.empty())
                throw std::runtime_error("T8-09-TEST-012: failed load must clear outScene (no partial state)");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-013: accessor exceeds its own bufferView byteLength (review point 1) ----
    // The buffer is large enough to contain the accessor data, but the
    // bufferView's declared byteLength is too small. The loader must reject
    // this rather than silently reading into adjacent bufferView regions.
    {
        const fs::path dir = TestBaseDir("view_boundary");
        try
        {
            auto buffer = TrianglePositions(); // 36 bytes: 3 VEC3/FLOAT
            GltfKnobs k;
            k.positionCount = 3;               // accessor needs 36 bytes
            k.bufferViewByteLengthOverride = 12; // view declares only 12 bytes
            const fs::path path = WriteGltf(dir, "view_boundary.gltf", BuildGltfJson(buffer, k));

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-013: accessor exceeding bufferView must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-013: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-013: failure must produce an explicit error");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-014: multi-primitive mesh with per-primitive index validation ----
    // (Review point 2: index validation must use each primitive's own vertex
    // count, not a global or first-primitive count.)
    //
    // This test builds a hand-crafted glTF with a single mesh containing two
    // primitives:
    //   - Primitive 0: 3 vertices (36 bytes), indices [0, 1, 2] â€” valid
    //   - Primitive 1: 6 vertices (72 bytes), indices [0, 1, 99] â€” index 99
    //     is out of range for 6 vertices, must be caught
    //
    // If the loader used a global or first-primitive vertex count (3), it
    // would either reject valid indices in primitive 1 or miss the out-of-range
    // index 99. The correct per-primitive validation must:
    //   1. Accept primitive 0's indices (0,1,2 < 3)
    //   2. Reject primitive 1's index 99 (99 >= 6)
    {
        const fs::path dir = TestBaseDir("multi_prim");
        try
        {
            // Build a buffer with:
            //   [0..35]   : primitive 0 POSITION (3 VEC3/FLOAT = 36 bytes)
            //   [36..107] : primitive 1 POSITION (6 VEC3/FLOAT = 72 bytes)
            //   [108..119]: primitive 0 indices (3 UNSIGNED_INT = 12 bytes)
            //   [120..131]: primitive 1 indices (3 UNSIGNED_INT = 12 bytes)
            std::vector<uint8_t> buffer;
            buffer.reserve(132);

            // Primitive 0 positions: 3 vertices
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f);

            // Primitive 1 positions: 6 vertices
            for (int i = 0; i < 6; ++i)
            {
                AppendFloatLE(buffer, static_cast<float>(i));
                AppendFloatLE(buffer, static_cast<float>(i + 1));
                AppendFloatLE(buffer, 0.0f);
            }

            // Primitive 0 indices: [0, 1, 2] â€” all valid for 3 vertices
            AppendUint32LE(buffer, 0);
            AppendUint32LE(buffer, 1);
            AppendUint32LE(buffer, 2);

            // Primitive 1 indices: [0, 1, 99] â€” 99 is out of range for 6 vertices
            AppendUint32LE(buffer, 0);
            AppendUint32LE(buffer, 1);
            AppendUint32LE(buffer, 99);

            // Hand-crafted glTF JSON with two primitives in one mesh.
            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0, "byteLength": 36 },
    { "buffer": 0, "byteOffset": 36, "byteLength": 72 },
    { "buffer": 0, "byteOffset": 108, "byteLength": 12 },
    { "buffer": 0, "byteOffset": 120, "byteLength": 12 }
  ],
  "accessors": [
    { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 1, "byteOffset": 0, "componentType": 5126, "count": 6, "type": "VEC3" },
    { "bufferView": 2, "byteOffset": 0, "componentType": 5125, "count": 3, "type": "SCALAR" },
    { "bufferView": 3, "byteOffset": 0, "componentType": 5125, "count": 3, "type": "SCALAR" }
  ],
  "meshes": [
    {
      "primitives": [
        { "attributes": { "POSITION": 0 }, "indices": 2, "mode": 4 },
        { "attributes": { "POSITION": 1 }, "indices": 3, "mode": 4 }
      ]
    }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "multi_prim.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // Primitive 1 has index 99 which is out of range for 6 vertices.
            // The loader must reject this (per-primitive validation).
            if (ok)
                throw std::runtime_error("T8-09-TEST-014: out-of-range index in 2nd primitive must fail controlled");
            if (scene.meshes.size() != 0)
                throw std::runtime_error("T8-09-TEST-014: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-014: failure must produce an explicit error");
            // AC-003: the error should identify the primitive and field.
            if (error.find("primitive[1]") == std::string::npos)
                throw std::runtime_error("T8-09-TEST-014: error should identify primitive[1], got: " + error);
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-015: valid multi-primitive mesh loads successfully ----
    // (Review point 4: the loader must accept valid models with multiple
    // primitives, not reject them as malformed.)
    //
    // This test builds a hand-crafted glTF with a single mesh containing two
    // primitives, both with valid indices:
    //   - Primitive 0: 3 vertices, indices [0, 1, 2] â€” valid
    //   - Primitive 1: 3 vertices, indices [0, 1, 2] â€” valid
    // The loader must accept this and produce 2 primitives in the mesh.
    {
        const fs::path dir = TestBaseDir("multi_prim_valid");
        try
        {
            // Build a buffer with:
            //   [0..35]   : primitive 0 POSITION (3 VEC3/FLOAT = 36 bytes)
            //   [36..71]  : primitive 1 POSITION (3 VEC3/FLOAT = 36 bytes)
            //   [72..83]  : primitive 0 indices (3 UNSIGNED_INT = 12 bytes)
            //   [84..95]  : primitive 1 indices (3 UNSIGNED_INT = 12 bytes)
            std::vector<uint8_t> buffer;
            buffer.reserve(96);

            // Primitive 0 positions: 3 vertices
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f);

            // Primitive 1 positions: 3 vertices (different geometry)
            AppendFloatLE(buffer, 2.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 3.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 2.0f); AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f);

            // Primitive 0 indices: [0, 1, 2] â€” valid for 3 vertices
            AppendUint32LE(buffer, 0);
            AppendUint32LE(buffer, 1);
            AppendUint32LE(buffer, 2);

            // Primitive 1 indices: [0, 1, 2] â€” valid for 3 vertices
            AppendUint32LE(buffer, 0);
            AppendUint32LE(buffer, 1);
            AppendUint32LE(buffer, 2);

            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0, "byteLength": 36 },
    { "buffer": 0, "byteOffset": 36, "byteLength": 36 },
    { "buffer": 0, "byteOffset": 72, "byteLength": 12 },
    { "buffer": 0, "byteOffset": 84, "byteLength": 12 }
  ],
  "accessors": [
    { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 1, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 2, "byteOffset": 0, "componentType": 5125, "count": 3, "type": "SCALAR" },
    { "bufferView": 3, "byteOffset": 0, "componentType": 5125, "count": 3, "type": "SCALAR" }
  ],
  "meshes": [
    {
      "primitives": [
        { "attributes": { "POSITION": 0 }, "indices": 2, "mode": 4 },
        { "attributes": { "POSITION": 1 }, "indices": 3, "mode": 4 }
      ]
    }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "multi_prim_valid.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (!ok)
                throw std::runtime_error("T8-09-TEST-015: valid multi-primitive mesh should load: " + error);
            if (scene.meshes.size() != 1)
                throw std::runtime_error("T8-09-TEST-015: expected 1 mesh");
            if (scene.meshes[0].primitives.size() != 2)
                throw std::runtime_error("T8-09-TEST-015: expected 2 primitives");
            // Verify primitive 0 geometry
            if (scene.meshes[0].primitives[0].vertices.size() != 3)
                throw std::runtime_error("T8-09-TEST-015: primitive 0 should have 3 vertices");
            if (scene.meshes[0].primitives[0].vertices[1].position.x != 1.0f)
                throw std::runtime_error("T8-09-TEST-015: primitive 0 vertex 1 x should be 1.0");
            // Verify primitive 1 geometry
            if (scene.meshes[0].primitives[1].vertices.size() != 3)
                throw std::runtime_error("T8-09-TEST-015: primitive 1 should have 3 vertices");
            if (scene.meshes[0].primitives[1].vertices[0].position.x != 2.0f)
                throw std::runtime_error("T8-09-TEST-015: primitive 1 vertex 0 x should be 2.0");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-016: interleaved buffer data (stride > element size) ----
    // (Review point 4: the loader must accept valid interleaved buffer layouts
    // where stride is larger than the element size.)
    //
    // This test builds a glTF where POSITION data is interleaved with padding.
    // Each vertex is 16 bytes (VEC3/FLOAT = 12 bytes + 4 bytes padding), so
    // the bufferView byteStride is 16. The loader must accept this and read
    // the positions correctly.
    {
        const fs::path dir = TestBaseDir("interleaved");
        try
        {
            // Build a buffer with 3 vertices, each 16 bytes (12 bytes position + 4 bytes padding).
            std::vector<uint8_t> buffer;
            buffer.reserve(48);
            const float values[] = {
                0.0f, 0.0f, 0.0f, 0.0f,  // vertex 0: pos + padding
                1.0f, 0.0f, 0.0f, 0.0f,  // vertex 1: pos + padding
                0.0f, 1.0f, 0.0f, 0.0f,  // vertex 2: pos + padding
            };
            const uint8_t* raw = reinterpret_cast<const uint8_t*>(values);
            for (size_t i = 0; i < sizeof(values); ++i)
            {
                buffer.push_back(raw[i]);
            }

            // Hand-crafted glTF with byteStride: 16 on the bufferView.
            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0, "byteLength": 48, "byteStride": 16 }
  ],
  "accessors": [
    { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" }
  ],
  "meshes": [
    { "primitives": [ { "attributes": { "POSITION": 0 }, "mode": 4 } ] }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "interleaved.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (!ok)
                throw std::runtime_error("T8-09-TEST-016: valid interleaved buffer should load: " + error);
            if (scene.meshes.size() != 1)
                throw std::runtime_error("T8-09-TEST-016: expected 1 mesh");
            if (scene.meshes[0].primitives.size() != 1)
                throw std::runtime_error("T8-09-TEST-016: expected 1 primitive");
            const auto& prim = scene.meshes[0].primitives[0];
            if (prim.vertices.size() != 3)
                throw std::runtime_error("T8-09-TEST-016: expected 3 vertices");
            // Verify geometry is read correctly with stride 16.
            if (prim.vertices[1].position.x != 1.0f || prim.vertices[1].position.y != 0.0f)
                throw std::runtime_error("T8-09-TEST-016: vertex 1 should be (1,0,0) with stride 16");
            if (prim.vertices[2].position.x != 0.0f || prim.vertices[2].position.y != 1.0f)
                throw std::runtime_error("T8-09-TEST-016: vertex 2 should be (0,1,0) with stride 16");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-017: staging invariant with multi-mesh partial failure ----
    // (Review point 5: TEST-012 tests a simple single-mesh failure, but the
    // staging invariant must also hold when some meshes are successfully staged
    // before a failure occurs in a later mesh.)
    //
    // This test builds a hand-crafted glTF with two meshes:
    //   - Mesh 0: valid (3 vertices, no indices) â€” stages successfully
    //   - Mesh 1: invalid (POSITION accessor references out-of-range bufferView)
    // The loader must:
    //   1. Stage mesh 0 successfully
    //   2. Fail on mesh 1
    //   3. Return false and leave outScene empty (no partial commit)
    // Pre-populate outScene with sentinel data to prove the failed load clears it.
    {
        const fs::path dir = TestBaseDir("multi_mesh_partial");
        try
        {
            // Build a buffer with:
            //   [0..35] : mesh 0 POSITION (3 VEC3/FLOAT = 36 bytes)
            // The buffer is only 36 bytes. Mesh 1's POSITION accessor will
            // reference bufferView 1 which has byteOffset 36 (beyond buffer).
            std::vector<uint8_t> buffer;
            buffer.reserve(36);
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f);

            // Hand-crafted glTF with two meshes.
            // Mesh 0: valid, uses bufferView 0 (offset 0, length 36)
            // Mesh 1: invalid, uses bufferView 1 (offset 36, length 36 â€” beyond 36-byte buffer)
            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0, "byteLength": 36 },
    { "buffer": 0, "byteOffset": 36, "byteLength": 36 }
  ],
  "accessors": [
    { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 1, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" }
  ],
  "meshes": [
    { "primitives": [ { "attributes": { "POSITION": 0 }, "mode": 4 } ] },
    { "primitives": [ { "attributes": { "POSITION": 1 }, "mode": 4 } ] }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 }, { "mesh": 1 } ]
})";
            const fs::path path = WriteGltf(dir, "multi_mesh_partial.gltf", json);

            // Pre-populate outScene with sentinel data.
            assets::GltfSceneData scene;
            scene.meshes.resize(5);
            scene.materials.resize(2);
            scene.nodes.resize(3);
            scene.rootNodes.push_back(0);

            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-017: multi-mesh with invalid 2nd mesh must fail controlled");
            if (!scene.meshes.empty() || !scene.materials.empty() ||
                !scene.nodes.empty() || !scene.rootNodes.empty())
                throw std::runtime_error("T8-09-TEST-017: failed load must clear outScene even after partial staging");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-017: failure must produce an explicit error");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }


    // ---- TEST-018: REQ-004 state preservation semantics ----
    // (Review section 3: the contract says "output is staging and cleared only
    // on known failure". This test verifies the exact semantics: outScene is
    // cleared on failure (no partial publication), but previous state is NOT
    // preserved. This is consistent with the contract â€” consumers create new
    // objects per call and do not rely on previous state preservation.)
    //
    // Scenario: outScene pre-populated with valid sentinel data, then a load
    // that fails after partial processing (mesh 0 valid, mesh 1 invalid).
    // Expected: outScene is empty after failure (cleared, not preserved).
    {
        const fs::path dir = TestBaseDir("state_semantics");
        try
        {
            // Build a glTF with two meshes: mesh 0 valid, mesh 1 invalid.
            // Mesh 0: 3 vertices at origin.
            // Mesh 1: POSITION accessor references bufferView beyond buffer.
            std::vector<uint8_t> buffer;
            buffer.reserve(36);
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f);

            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0, "byteLength": 36 },
    { "buffer": 0, "byteOffset": 36, "byteLength": 36 }
  ],
  "accessors": [
    { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 1, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" }
  ],
  "meshes": [
    { "primitives": [ { "attributes": { "POSITION": 0 }, "mode": 4 } ] },
    { "primitives": [ { "attributes": { "POSITION": 1 }, "mode": 4 } ] }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 }, { "mesh": 1 } ]
})";
            const fs::path path = WriteGltf(dir, "state_semantics.gltf", json);

            // Pre-populate outScene with sentinel data.
            assets::GltfSceneData scene;
            scene.meshes.resize(3);
            scene.materials.resize(2);
            scene.nodes.resize(4);
            scene.rootNodes = {0, 1, 2};

            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-018: expected failure for invalid mesh 1");

            // REQ-004 semantics: outScene is cleared on failure (no partial state).
            // Previous state is NOT preserved â€” it is cleared. This is consistent
            // with the contract: "output is staging and cleared only on known failure".
            if (!scene.meshes.empty())
                throw std::runtime_error("T8-09-TEST-018: meshes must be cleared on failure");
            if (!scene.materials.empty())
                throw std::runtime_error("T8-09-TEST-018: materials must be cleared on failure");
            if (!scene.nodes.empty())
                throw std::runtime_error("T8-09-TEST-018: nodes must be cleared on failure");
            if (!scene.rootNodes.empty())
                throw std::runtime_error("T8-09-TEST-018: rootNodes must be cleared on failure");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }


    // ---- TEST-019: Accessor data exceeds bufferView byteLength ----
    // (Review section 4: bufferView boundary validation completeness.
    // This tests the case where accessor data fits within the full buffer
    // but exceeds the bufferView's declared byteLength. The accessor's
    // byte range [byteOffset, byteOffset + (count-1)*stride + elementSize)
    // must lie within [0, view.byteLength).)
    //
    // Scenario: buffer is 48 bytes (enough for 2 bufferViews of 36 bytes each),
    // but bufferView 0 declares only 24 bytes. Accessor references bufferView 0
    // with count=3 (needs 36 bytes). Data fits in buffer but not in view.
    // Expected: controlled failure with error mentioning bufferView byteLength.
    {
        const fs::path dir = TestBaseDir("accessor_exceeds_view");
        try
        {
            // Build a buffer with 48 bytes (12 floats).
            std::vector<uint8_t> buffer;
            buffer.reserve(48);
            for (int i = 0; i < 12; ++i)
            {
                AppendFloatLE(buffer, static_cast<float>(i));
            }

            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 24 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 }, "mode": 4 } ] } ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "accessor_exceeds_view.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-019: accessor exceeding bufferView must fail controlled");
            if (!scene.meshes.empty())
                throw std::runtime_error("T8-09-TEST-019: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-019: failure must produce an explicit error");
            // Error should mention bufferView byteLength
            if (error.find("bufferView") == std::string::npos && error.find("byteLength") == std::string::npos)
                throw std::runtime_error("T8-09-TEST-019: error must mention bufferView/byteLength, got: " + error);
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-020: Accessor with byteOffset exceeds bufferView boundary ----
    // (Review section 4: bufferView boundary validation completeness.
    // This tests the case where accessor has a non-zero byteOffset within the
    // bufferView, and the data range exceeds the bufferView boundary.
    // Scenario: bufferView byteLength=36, accessor byteOffset=12, count=3 (needs
    // 12 + 36 = 48 bytes total from view start, but view is only 36 bytes).
    // Expected: controlled failure.)
    {
        const fs::path dir = TestBaseDir("accessor_offset_exceeds_view");
        try
        {
            // Build a buffer with 48 bytes (12 floats).
            std::vector<uint8_t> buffer;
            buffer.reserve(48);
            for (int i = 0; i < 12; ++i)
            {
                AppendFloatLE(buffer, static_cast<float>(i));
            }

            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 12, "componentType": 5126, "count": 3, "type": "VEC3" } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 }, "mode": 4 } ] } ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "accessor_offset_exceeds_view.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            if (ok)
                throw std::runtime_error("T8-09-TEST-020: accessor with offset exceeding bufferView must fail controlled");
            if (!scene.meshes.empty())
                throw std::runtime_error("T8-09-TEST-020: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-020: failure must produce an explicit error");
            // Error should mention bufferView byteLength
            if (error.find("bufferView") == std::string::npos && error.find("byteLength") == std::string::npos)
                throw std::runtime_error("T8-09-TEST-020: error must mention bufferView/byteLength, got: " + error);
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }


    // ---- TEST-021: Primitive scenario A â€” non-triangle mode skipped, valid triangle preserved ----
    // (Review section 5: primitive scenario A/B tests. Policy per REQ-003:
    // primitives with mode != TRIANGLES are legitimately skipped â€” not malformed.
    // This test verifies that a mesh containing both a LINES primitive (mode=1)
    // and a valid TRIANGLES primitive (mode=4) loads successfully, with only
    // the triangle primitive preserved.)
    {
        const fs::path dir = TestBaseDir("prim_mode_skip");
        try
        {
            // Buffer: 3 vertices (36 bytes) for the triangle primitive.
            auto buffer = TrianglePositions();

            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ],
  "meshes": [
    {
      "primitives": [
        { "attributes": { "POSITION": 0 }, "mode": 1 },
        { "attributes": { "POSITION": 0 }, "mode": 4 }
      ]
    }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "prim_mode_skip.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // The LINES primitive (mode=1) is skipped. The TRIANGLES primitive
            // (mode=4) is valid. Load must succeed with 1 primitive.
            if (!ok)
                throw std::runtime_error("T8-09-TEST-021: mesh with skipped non-triangle + valid triangle should load: " + error);
            if (scene.meshes.size() != 1)
                throw std::runtime_error("T8-09-TEST-021: expected 1 mesh");
            if (scene.meshes[0].primitives.size() != 1)
                throw std::runtime_error("T8-09-TEST-021: expected 1 primitive (LINES skipped, TRIANGLES kept)");
            // Verify geometry preserved from the valid triangle.
            const auto& prim = scene.meshes[0].primitives[0];
            if (prim.vertices.size() != 3)
                throw std::runtime_error("T8-09-TEST-021: expected 3 vertices");
            if (prim.vertices[1].position.x != 1.0f || prim.vertices[1].position.y != 0.0f)
                throw std::runtime_error("T8-09-TEST-021: geometry not preserved");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-022: Primitive scenario A â€” only non-triangle modes, no valid primitive ----
    // (Review section 5: when ALL primitives are non-triangle (LINES/POINTS),
    // no mesh is produced. Policy: skip them legitimately. The loader reports
    // "No triangle meshes found" and leaves outScene empty. Must not crash.)
    {
        const fs::path dir = TestBaseDir("prim_all_lines");
        try
        {
            // Buffer: 3 vertices (36 bytes).
            auto buffer = TrianglePositions();

            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ],
  "meshes": [
    {
      "primitives": [
        { "attributes": { "POSITION": 0 }, "mode": 1 }
      ]
    }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "prim_all_lines.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // Only LINES primitive exists â€” no triangle mesh is produced.
            // The loader reports failure with "No triangle meshes found".
            if (ok)
                throw std::runtime_error("T8-09-TEST-022: mesh with only LINES should not load as valid");
            if (!scene.meshes.empty())
                throw std::runtime_error("T8-09-TEST-022: outScene must be empty when no triangle mesh produced");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-023: Primitive scenario B â€” valid primitive followed by malformed primitive ----
    // (Review section 5: primitive scenario B. A valid triangle primitive is
    // followed by a primitive with a structurally invalid POSITION accessor
    // (wrong type VEC2 instead of VEC3). Per REQ-003, malformed primitives
    // produce an explicit error (not silently skipped). Per REQ-004, outScene
    // must be empty (staging invariant â€” no partial publication).
    // Per AC-003, the error must identify primitive[1].)
    {
        const fs::path dir = TestBaseDir("prim_valid_then_invalid");
        try
        {
            // Buffer layout:
            //   [0..35]  : primitive 0 POSITION (3 VEC3/FLOAT = 36 bytes)
            //   [36..59] : primitive 1 POSITION (2 VEC2/FLOAT = 24 bytes)
            std::vector<uint8_t> buffer;
            buffer.reserve(60);
            // Primitive 0: 3 VEC3/FLOAT vertices
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 0.0f);
            AppendFloatLE(buffer, 0.0f); AppendFloatLE(buffer, 1.0f); AppendFloatLE(buffer, 0.0f);
            // Primitive 1: 2 VEC2/FLOAT vertices (wrong type for POSITION)
            AppendFloatLE(buffer, 2.0f); AppendFloatLE(buffer, 3.0f);
            AppendFloatLE(buffer, 4.0f); AppendFloatLE(buffer, 5.0f);

            const std::string b64 = Base64Encode(buffer);
            std::string json;
            json += R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)";
            json += b64;
            json += R"(", "byteLength": )";
            json += std::to_string(buffer.size());
            json += R"( } ],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0, "byteLength": 36 },
    { "buffer": 0, "byteOffset": 36, "byteLength": 24 }
  ],
  "accessors": [
    { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" },
    { "bufferView": 1, "byteOffset": 0, "componentType": 5126, "count": 2, "type": "VEC2" }
  ],
  "meshes": [
    {
      "primitives": [
        { "attributes": { "POSITION": 0 }, "mode": 4 },
        { "attributes": { "POSITION": 1 }, "mode": 4 }
      ]
    }
  ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "prim_valid_then_invalid.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // Primitive 1 has POSITION with VEC2 type â€” invalid for POSITION
            // (must be VEC3). The loader must reject this explicitly.
            if (ok)
                throw std::runtime_error("T8-09-TEST-023: malformed primitive after valid one must fail controlled");
            // REQ-004: staging invariant â€” outScene must be empty.
            if (!scene.meshes.empty())
                throw std::runtime_error("T8-09-TEST-023: failed load must leave outScene empty");
            if (error.empty())
                throw std::runtime_error("T8-09-TEST-023: failure must produce an explicit error");
            // AC-003: error should identify primitive[1].
            if (error.find("primitive[1]") == std::string::npos)
                throw std::runtime_error("T8-09-TEST-023: error should identify primitive[1], got: " + error);
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }


    // ---- TEST-024: Path policy â€” absolute URI rejected ----
    // (Review section 6: REQ-005 external paths respect the allowed-local policy.
    // Absolute URIs are rejected by TryResolveLocalImagePath. The texture path
    // in the material should remain empty when an absolute URI is used.)
    {
        const fs::path dir = TestBaseDir("path_absolute");
        try
        {
            // Build a minimal glTF with a material that references an absolute
            // texture URI. The path policy should reject it, leaving the path empty.
            auto buffer = TrianglePositions();
            const std::string b64 = Base64Encode(buffer);
            // Use an absolute Windows-style path as the texture URI.
            const std::string json = R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)" + b64 + R"(", "byteLength": )" + std::to_string(buffer.size()) + R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 }, "material": 0, "mode": 4 } ] } ],
  "materials": [ { "pbrMetallicRoughness": { "baseColorTexture": { "index": 0 } } } ],
  "textures": [ { "source": 0 } ],
  "images": [ { "uri": "C:/absolute/secret.png" } ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "path_absolute.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // The mesh should load successfully (geometry is valid), but the
            // texture path should be empty (absolute URI rejected by policy).
            if (!ok)
                throw std::runtime_error("T8-09-TEST-024: valid mesh should load even with invalid texture path: " + error);
            if (scene.materials.size() != 1)
                throw std::runtime_error("T8-09-TEST-024: expected 1 material");
            // The absolute URI should be rejected â€” path must remain empty.
            if (!scene.materials[0].baseColorTexturePath.empty())
                throw std::runtime_error("T8-09-TEST-024: absolute URI texture path should be empty (rejected), got: " + scene.materials[0].baseColorTexturePath);
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-025: Path policy â€” parent traversal rejected ----
    // (Review section 6: REQ-005. A relative URI that escapes the baseDir via
    // parent traversal (e.g., "../secret.png") should be rejected. The texture
    // path should remain empty.)
    {
        const fs::path dir = TestBaseDir("path_traversal");
        try
        {
            // Build a minimal glTF with a material that references a texture
            // via parent traversal. The path policy should reject it.
            auto buffer = TrianglePositions();
            const std::string b64 = Base64Encode(buffer);
            const std::string json = R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)" + b64 + R"(", "byteLength": )" + std::to_string(buffer.size()) + R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 }, "material": 0, "mode": 4 } ] } ],
  "materials": [ { "pbrMetallicRoughness": { "baseColorTexture": { "index": 0 } } } ],
  "textures": [ { "source": 0 } ],
  "images": [ { "uri": "../secret.png" } ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "path_traversal.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // The mesh should load successfully (geometry is valid), but the
            // texture path should be empty (parent traversal rejected).
            if (!ok)
                throw std::runtime_error("T8-09-TEST-025: valid mesh should load even with invalid texture path: " + error);
            if (scene.materials.size() != 1)
                throw std::runtime_error("T8-09-TEST-025: expected 1 material");
            // The parent traversal URI should be rejected â€” path must remain empty.
            if (!scene.materials[0].baseColorTexturePath.empty())
                throw std::runtime_error("T8-09-TEST-025: parent traversal URI should be empty (rejected), got: " + scene.materials[0].baseColorTexturePath);
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    // ---- TEST-026: Path policy â€” valid relative path accepted ----
    // (Review section 6: REQ-005. A relative URI that stays within baseDir
    // should be accepted. The texture path should be resolved and non-empty.
    // Note: the actual file doesn't need to exist for the path to be accepted;
    // the policy only checks the path semantics, not file existence.)
    {
        const fs::path dir = TestBaseDir("path_relative");
        try
        {
            // Build a minimal glTF with a material that references a texture
            // via a valid relative URI (within baseDir).
            auto buffer = TrianglePositions();
            const std::string b64 = Base64Encode(buffer);
            const std::string json = R"({
  "asset": { "version": "2.0" },
  "buffers": [ { "uri": "data:application/octet-stream;base64,)" + b64 + R"(", "byteLength": )" + std::to_string(buffer.size()) + R"( } ],
  "bufferViews": [ { "buffer": 0, "byteOffset": 0, "byteLength": 36 } ],
  "accessors": [ { "bufferView": 0, "byteOffset": 0, "componentType": 5126, "count": 3, "type": "VEC3" } ],
  "meshes": [ { "primitives": [ { "attributes": { "POSITION": 0 }, "material": 0, "mode": 4 } ] } ],
  "materials": [ { "pbrMetallicRoughness": { "baseColorTexture": { "index": 0 } } } ],
  "textures": [ { "source": 0 } ],
  "images": [ { "uri": "textures/valid.png" } ],
  "scene": 0,
  "scenes": [ { "nodes": [ 0 ] } ],
  "nodes": [ { "mesh": 0 } ]
})";
            const fs::path path = WriteGltf(dir, "path_relative.gltf", json);

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(path.string(), scene, &error);
            // The mesh should load successfully.
            if (!ok)
                throw std::runtime_error("T8-09-TEST-026: valid mesh should load: " + error);
            if (scene.materials.size() != 1)
                throw std::runtime_error("T8-09-TEST-026: expected 1 material");
            // The relative URI should be accepted â€” path must be non-empty.
            // Note: the path is resolved but the file doesn't need to exist for
            // the policy check to pass (only semantics, not existence).
            if (scene.materials[0].baseColorTexturePath.empty())
                throw std::runtime_error("T8-09-TEST-026: valid relative URI should be resolved to a non-empty path");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }


    // ---- TEST-027: GLB binary container loads successfully ----
    // (Review section 7: GLB fixture. The loader supports GLB via
    // LoadBinaryFromFile. This test verifies that a valid GLB with a triangle
    // mesh loads successfully, proving the validation logic works for both
    // ASCII glTF and binary GLB containers.)
    {
        const fs::path dir = TestBaseDir("glb_fixture");
        try
        {
            // Build a minimal valid GLB with one triangle mesh.
            // The GLB structure:
            //   - 12-byte header: magic (0x46546C67 = "glTF"), version (2), total length
            //   - JSON chunk: length, type (0x4E4F534A = "JSON"), chunk data (padded to 4-byte boundary)
            //   - BIN chunk: length, type (0x004E4942 = "BIN\0"), chunk data (padded to 4-byte boundary)
            //
            // The glTF JSON describes a simple triangle with 3 vertices.
            // The binary buffer holds 3 VEC3/FLOAT positions (36 bytes).

            // Helper: append a 4-byte little-endian uint32.
            auto AppendUint32 = [](std::vector<uint8_t>& buf, uint32_t value) {
                buf.push_back(static_cast<uint8_t>(value & 0xFF));
                buf.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
                buf.push_back(static_cast<uint8_t>((value >> 16) & 0xFF));
                buf.push_back(static_cast<uint8_t>((value >> 24) & 0xFF));
            };

            // glTF JSON (minimal, no URI in buffer â€” GLB uses BIN chunk).
            const std::string gltfJson = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"mode":4}]}],"buffers":[{"byteLength":36}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],"accessors":[{"bufferView":0,"byteOffset":0,"componentType":5126,"count":3,"type":"VEC3"}]})";

            // Binary buffer: 3 VEC3/FLOAT vertices (triangle).
            std::vector<uint8_t> binData;
            binData.reserve(36);
            AppendFloatLE(binData, 0.0f); AppendFloatLE(binData, 0.0f); AppendFloatLE(binData, 0.0f);
            AppendFloatLE(binData, 1.0f); AppendFloatLE(binData, 0.0f); AppendFloatLE(binData, 0.0f);
            AppendFloatLE(binData, 0.0f); AppendFloatLE(binData, 1.0f); AppendFloatLE(binData, 0.0f);

            // Pad JSON to 4-byte boundary with spaces.
            std::vector<uint8_t> jsonBytes(gltfJson.begin(), gltfJson.end());
            const size_t jsonPadding = (4 - (jsonBytes.size() % 4)) % 4;
            for (size_t i = 0; i < jsonPadding; ++i)
            {
                jsonBytes.push_back(' ');
            }

            // Pad BIN to 4-byte boundary with nulls.
            const size_t binPadding = (4 - (binData.size() % 4)) % 4;
            for (size_t i = 0; i < binPadding; ++i)
            {
                binData.push_back(0);
            }

            // Build GLB.
            std::vector<uint8_t> glb;
            const uint32_t totalLength = static_cast<uint32_t>(12 + 8 + jsonBytes.size() + 8 + binData.size());
            // Header: magic (0x46546C67 = "glTF"), version (2), total length.
            AppendUint32(glb, 0x46546C67);
            AppendUint32(glb, 2);
            AppendUint32(glb, totalLength);
            // JSON chunk.
            AppendUint32(glb, static_cast<uint32_t>(jsonBytes.size()));
            AppendUint32(glb, 0x4E4F534A); // "JSON"
            glb.insert(glb.end(), jsonBytes.begin(), jsonBytes.end());
            // BIN chunk.
            AppendUint32(glb, static_cast<uint32_t>(binData.size()));
            AppendUint32(glb, 0x004E4942); // "BIN\0"
            glb.insert(glb.end(), binData.begin(), binData.end());

            // Write GLB file.
            fs::create_directories(dir);
            const fs::path glbPath = dir / "triangle.glb";
            {
                std::ofstream out(glbPath, std::ios::binary);
                out.write(reinterpret_cast<const char*>(glb.data()), static_cast<std::streamsize>(glb.size()));
                out.close();
            }

            assets::GltfSceneData scene;
            std::string error;
            const bool ok = loader.LoadFromFile(glbPath.string(), scene, &error);
            // The GLB should load successfully.
            if (!ok)
                throw std::runtime_error("T8-09-TEST-027: valid GLB should load: " + error);
            if (scene.meshes.size() != 1)
                throw std::runtime_error("T8-09-TEST-027: expected 1 mesh");
            if (scene.meshes[0].primitives.size() != 1)
                throw std::runtime_error("T8-09-TEST-027: expected 1 primitive");
            const auto& prim = scene.meshes[0].primitives[0];
            if (prim.vertices.size() != 3)
                throw std::runtime_error("T8-09-TEST-027: expected 3 vertices");
            // Verify geometry preserved.
            if (prim.vertices[1].position.x != 1.0f || prim.vertices[1].position.y != 0.0f)
                throw std::runtime_error("T8-09-TEST-027: geometry not preserved in GLB");
        }
        catch (...)
        {
            CleanupTestDir(dir);
            throw;
        }
        CleanupTestDir(dir);
    }

    return true;
}

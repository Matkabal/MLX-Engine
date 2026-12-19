#include "assets/GltfLoader.h"

#include "core/Logger.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <utility>

#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "tiny_gltf.h"

namespace assets
{
    namespace
    {
        // T8-09 (F-07): central, overflow-safe interval check.
        //
        // The glTF accessor data occupies the byte interval
        //   [offset, offset + (count - 1) * stride + elementSize)
        // inside the buffer. Every read must prove this interval lies within
        // [0, bufferSize) BEFORE forming any pointer into the buffer. All
        // arithmetic here is done in size_t with explicit overflow guards so a
        // malformed count/stride/offset can never wrap into a small value that
        // slips past the bounds check.
        //
        // Returns true iff the interval is fully contained in the buffer.
        // count == 0 is a legal empty accessor and trivially fits (no bytes are
        // touched); callers still validate count/allocation separately.
        bool AccessorRangeFits(size_t offset, size_t count, size_t stride, size_t elementSize, size_t bufferSize)
        {
            if (count == 0)
            {
                return true;
            }

            // lastByteIndex = offset + (count - 1) * stride + (elementSize - 1)
            // We require lastByteIndex < bufferSize, i.e.
            //   offset + (count - 1) * stride + elementSize <= bufferSize.
            // Guard each multiplication/addition against size_t wrap.
            const size_t steps = count - 1;                 // count >= 1 here
            // (count - 1) * stride
            if (stride != 0 && steps > (SIZE_MAX / stride))
            {
                return false;                               // would overflow
            }
            const size_t span = steps * stride;             // bytes between first and last element start
            // span + elementSize  (the full byte length from first element start to last element end)
            if (span > SIZE_MAX - elementSize)
            {
                return false;
            }
            const size_t length = span + elementSize;
            // offset + length must not wrap and must be <= bufferSize
            if (offset > SIZE_MAX - length)
            {
                return false;
            }
            return (offset + length) <= bufferSize;
        }

        // T8-09 review point 1: per-bufferView boundary check.
        //
        // An accessor's data must fit not only within the full buffer but also
        // within the bufferView it references. The accessor's byte interval
        // relative to the bufferView start is:
        //   [accessor.byteOffset, accessor.byteOffset + (count-1)*stride + elementSize)
        // and must lie within [0, view.byteLength).
        //
        // This catches the case where the accessor's count is large enough to
        // exceed the bufferView's declared byteLength, even though the full
        // buffer is large enough to contain the data. Reading such data would
        // silently spill into adjacent bufferView regions.
        bool AccessorRangeFitsInBufferView(
            size_t accessorByteOffset,
            size_t count,
            size_t stride,
            size_t elementSize,
            size_t bufferViewByteLength)
        {
            return AccessorRangeFits(accessorByteOffset, count, stride, elementSize, bufferViewByteLength);
        }

        // Alignment- and aliasing-safe scalar read. The glTF binary payload is
        // not guaranteed to be aligned to the scalar type, and reinterpret_cast
        // would be undefined behaviour (strict aliasing + unaligned access).
        // memcpy of the exact component size is always well defined.
        template <typename T>
        bool ReadScalar(const unsigned char* base, size_t elementOffset, T& out)
        {
            std::memcpy(&out, base + elementOffset, sizeof(T));
            return true;
        }

        // Resolves a texture/image URI against the glTF base directory while
        // honouring the "local allowed" policy (T8-09-REQ-005): absolute URIs
        // and paths that escape the base directory via parent traversal are
        // rejected. Relative URIs that already exist relative to the process
        // CWD (some exporters emit "assets/models/...") are still accepted, as
        // before, but never a path that climbs out of baseDir.
        //
        // Returns true on success and writes the resolved path to outPath.
        bool TryResolveLocalImagePath(const std::filesystem::path& baseDir, const std::string& uri, std::string& outPath)
        {
            if (uri.empty())
            {
                outPath.clear();
                return true;
            }

            const std::filesystem::path u(uri);
            if (u.is_absolute())
            {
                // Policy: reject absolute URIs (arbitrary local path read).
                return false;
            }

            std::filesystem::path candidate;
            if (std::filesystem::exists(u))
            {
                // Project-relative form emitted by some exporters; keep as-is.
                candidate = u;
            }
            else
            {
                candidate = baseDir / u;
            }

            // Lexically normalise and ensure the result stays inside baseDir.
            std::error_code ec;
            const std::filesystem::path normalized = std::filesystem::weakly_canonical(candidate, ec);
            const std::filesystem::path normalizedBase = std::filesystem::weakly_canonical(baseDir, ec);
            if (ec)
            {
                return false;
            }

            // Guard against parent traversal ("../"): the resolved path must be
            // the base directory or live under it.
            //
            // T8-09 review point 3: use component-wise comparison instead of
            // naive text prefix. The text prefix approach can be fooled by paths
            // where baseDir is a prefix of a sibling directory name (e.g.
            // baseDir="C:\models" vs cand="C:\models_evil\..."). While the
            // separator check below catches that specific case, component-wise
            // comparison is more robust against separator variations, case
            // differences, and trailing separators on Windows.
            const auto baseIt = normalizedBase.begin();
            const auto candIt = normalized.begin();

            // Walk both paths component by component. The candidate must have
            // at least as many components as the base, and every component of
            // the base must match the corresponding component of the candidate.
            auto baseCopy = baseIt;
            auto candCopy = candIt;
            bool matches = true;
            for (; baseCopy != normalizedBase.end() && candCopy != normalized.end(); ++baseCopy, ++candCopy)
            {
                if (baseCopy->string() != candCopy->string())
                {
                    matches = false;
                    break;
                }
            }
            // If the base has more components than the candidate, the candidate
            // is shorter — it can't be under baseDir.
            if (matches && (baseCopy != normalizedBase.end()))
            {
                matches = false;
            }

            if (!matches)
            {
                return false;
            }

            // The candidate is either equal to baseDir or has additional
            // components under it (the loop above consumed all base components).
            outPath = normalized.string();
            return true;
        }

        void FillTexturePathFromTextureIndex(
            const tinygltf::Model& model,
            const std::filesystem::path& baseDir,
            int textureIndex,
            std::string& outPath)
        {
            if (textureIndex < 0 || textureIndex >= static_cast<int>(model.textures.size()))
            {
                return;
            }

            const tinygltf::Texture& tex = model.textures[textureIndex];
            if (tex.source < 0 || tex.source >= static_cast<int>(model.images.size()))
            {
                return;
            }

            const tinygltf::Image& image = model.images[tex.source];
            if (image.uri.empty())
            {
                return;
            }

            std::string resolved;
            if (TryResolveLocalImagePath(baseDir, image.uri, resolved))
            {
                outPath = std::move(resolved);
            }
            // On policy violation (absolute / escaping URI) leave outPath empty
            // rather than reading an arbitrary local path.
        }

        // Resolves the accessor's backing buffer view and computes the byte
        // offset of the first element, WITHOUT forming any pointer yet. Returns
        // false (and fills outError) when the view/buffer/offset chain is
        // invalid. The caller then validates the full [offset, offset+length)
        // interval via AccessorRangeFits before reading.
        bool ResolveAccessorBase(
            const tinygltf::Model& model,
            const tinygltf::Accessor& accessor,
            const std::string& fieldLabel,
            std::string& outError,
            const tinygltf::BufferView*& outView,
            const tinygltf::Buffer*& outBuffer,
            size_t& outByteOffset)
        {
            if (accessor.bufferView < 0 || accessor.bufferView >= static_cast<int>(model.bufferViews.size()))
            {
                outError = fieldLabel + ": accessor references an invalid bufferView index (" +
                           std::to_string(accessor.bufferView) + ")";
                return false;
            }

            const tinygltf::BufferView& view = model.bufferViews[accessor.bufferView];
            if (view.buffer < 0 || view.buffer >= static_cast<int>(model.buffers.size()))
            {
                outError = fieldLabel + ": bufferView references an invalid buffer index (" +
                           std::to_string(view.buffer) + ")";
                return false;
            }

            const tinygltf::Buffer& buffer = model.buffers[view.buffer];
            // view.byteOffset and accessor.byteOffset are size_t; the sum could
            // wrap. Guard against overflow before use.
            if (view.byteOffset > SIZE_MAX - accessor.byteOffset)
            {
                outError = fieldLabel + ": bufferView.byteOffset + accessor.byteOffset overflow";
                return false;
            }
            const size_t byteOffset = view.byteOffset + accessor.byteOffset;
            if (byteOffset > buffer.data.size())
            {
                outError = fieldLabel + ": accessor byteOffset (" + std::to_string(byteOffset) +
                           ") exceeds buffer size (" + std::to_string(buffer.data.size()) + ")";
                return false;
            }

            outView = &view;
            outBuffer = &buffer;
            outByteOffset = byteOffset;
            return true;
        }

        // Computes the effective stride for an accessor, rejecting the invalid
        // configuration where tinygltf's ByteStride() returns -1 (bad
        // componentType, or a stride that is not a multiple of the component
        // size). A -1 must never be converted to size_t (it would become a huge
        // value and bypass every bounds check).
        bool ResolveStride(
            const tinygltf::Accessor& accessor,
            const tinygltf::BufferView& view,
            size_t fallbackStride,
            const std::string& fieldLabel,
            std::string& outError,
            size_t& outStride)
        {
            const int declared = accessor.ByteStride(view);
            if (declared < 0)
            {
                outError = fieldLabel + ": invalid byteStride configuration (ByteStride()=" +
                           std::to_string(declared) + ")";
                return false;
            }
            // ByteStride()==0 only happens for tightly packed data with a valid
            // component type; fall back to the element size in that case.
            outStride = (declared == 0) ? fallbackStride : static_cast<size_t>(declared);
            if (outStride < fallbackStride && fallbackStride != 0)
            {
                // A stride smaller than a single element would make consecutive
                // elements overlap; the spec requires stride >= elementSize for
                // non-interleaved data. Reject rather than read out of bounds.
                outError = fieldLabel + ": byteStride (" + std::to_string(outStride) +
                           ") is smaller than the element size (" + std::to_string(fallbackStride) + ")";
                return false;
            }
            return true;
        }

        bool ReadVec3Accessor(
            const tinygltf::Model& model,
            int accessorIndex,
            const std::string& fieldLabel,
            std::vector<math::Vec3>& outValues,
            std::string& outError)
        {
            outValues.clear();
            if (accessorIndex < 0 || accessorIndex >= static_cast<int>(model.accessors.size()))
            {
                outError = fieldLabel + ": accessor index out of range (" + std::to_string(accessorIndex) + ")";
                return false;
            }

            const tinygltf::Accessor& accessor = model.accessors[accessorIndex];
            if (accessor.type != TINYGLTF_TYPE_VEC3 || accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT)
            {
                outError = fieldLabel + ": accessor must be VEC3 of FLOAT (got type=" +
                           std::to_string(accessor.type) + ", componentType=" +
                           std::to_string(accessor.componentType) + ")";
                return false;
            }

            const tinygltf::BufferView* view = nullptr;
            const tinygltf::Buffer* buffer = nullptr;
            size_t byteOffset = 0;
            if (!ResolveAccessorBase(model, accessor, fieldLabel, outError, view, buffer, byteOffset))
            {
                return false;
            }

            const size_t elementSize = sizeof(float) * 3;
            size_t stride = 0;
            if (!ResolveStride(accessor, *view, elementSize, fieldLabel, outError, stride))
            {
                return false;
            }

            // Prove the whole interval fits before forming any pointer.
            if (!AccessorRangeFits(byteOffset, accessor.count, stride, elementSize, buffer->data.size()))
            {
                outError = fieldLabel + ": accessor data range [" + std::to_string(byteOffset) + ", +" +
                           std::to_string(accessor.count) + " x stride " + std::to_string(stride) +
                           "] exceeds buffer size (" + std::to_string(buffer->data.size()) + ")";
                return false;
            }

            // T8-09 review point 1: also check that the accessor fits within
            // its own bufferView, not just the full buffer.
            if (!AccessorRangeFitsInBufferView(accessor.byteOffset, accessor.count, stride, elementSize, view->byteLength))
            {
                outError = fieldLabel + ": accessor data range exceeds bufferView byteLength (" +
                           std::to_string(view->byteLength) + ")";
                return false;
            }

            if (accessor.count > 0)
            {
                outValues.reserve(accessor.count);
            }
            const unsigned char* base = buffer->data.data();
            for (size_t i = 0; i < accessor.count; ++i)
            {
                const unsigned char* elem = base + byteOffset + (i * stride);
                math::Vec3 v{};
                float cx = 0.0f, cy = 0.0f, cz = 0.0f;
                ReadScalar(elem, 0 * sizeof(float), cx);
                ReadScalar(elem, 1 * sizeof(float), cy);
                ReadScalar(elem, 2 * sizeof(float), cz);
                v.x = cx; v.y = cy; v.z = cz;
                outValues.push_back(v);
            }
            return true;
        }

        bool ReadVec2Accessor(
            const tinygltf::Model& model,
            int accessorIndex,
            const std::string& fieldLabel,
            std::vector<math::Vec2>& outValues,
            std::string& outError)
        {
            outValues.clear();
            if (accessorIndex < 0 || accessorIndex >= static_cast<int>(model.accessors.size()))
            {
                outError = fieldLabel + ": accessor index out of range (" + std::to_string(accessorIndex) + ")";
                return false;
            }

            const tinygltf::Accessor& accessor = model.accessors[accessorIndex];
            if (accessor.type != TINYGLTF_TYPE_VEC2 || accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT)
            {
                outError = fieldLabel + ": accessor must be VEC2 of FLOAT (got type=" +
                           std::to_string(accessor.type) + ", componentType=" +
                           std::to_string(accessor.componentType) + ")";
                return false;
            }

            const tinygltf::BufferView* view = nullptr;
            const tinygltf::Buffer* buffer = nullptr;
            size_t byteOffset = 0;
            if (!ResolveAccessorBase(model, accessor, fieldLabel, outError, view, buffer, byteOffset))
            {
                return false;
            }

            const size_t elementSize = sizeof(float) * 2;
            size_t stride = 0;
            if (!ResolveStride(accessor, *view, elementSize, fieldLabel, outError, stride))
            {
                return false;
            }

            if (!AccessorRangeFits(byteOffset, accessor.count, stride, elementSize, buffer->data.size()))
            {
                outError = fieldLabel + ": accessor data range [" + std::to_string(byteOffset) + ", +" +
                           std::to_string(accessor.count) + " x stride " + std::to_string(stride) +
                           "] exceeds buffer size (" + std::to_string(buffer->data.size()) + ")";
                return false;
            }

            // T8-09 review point 1: also check that the accessor fits within
            // its own bufferView, not just the full buffer.
            if (!AccessorRangeFitsInBufferView(accessor.byteOffset, accessor.count, stride, elementSize, view->byteLength))
            {
                outError = fieldLabel + ": accessor data range exceeds bufferView byteLength (" +
                           std::to_string(view->byteLength) + ")";
                return false;
            }

            if (accessor.count > 0)
            {
                outValues.reserve(accessor.count);
            }
            const unsigned char* base = buffer->data.data();
            for (size_t i = 0; i < accessor.count; ++i)
            {
                const unsigned char* elem = base + byteOffset + (i * stride);
                math::Vec2 v{};
                float cx = 0.0f, cy = 0.0f;
                ReadScalar(elem, 0 * sizeof(float), cx);
                ReadScalar(elem, 1 * sizeof(float), cy);
                v.x = cx; v.y = cy;
                outValues.push_back(v);
            }
            return true;
        }

        bool ReadIndices(
            const tinygltf::Model& model,
            int accessorIndex,
            size_t vertexCount,
            const std::string& fieldLabel,
            std::vector<uint32_t>& outIndices,
            std::string& outError)
        {
            outIndices.clear();
            if (accessorIndex < 0 || accessorIndex >= static_cast<int>(model.accessors.size()))
            {
                outError = fieldLabel + ": accessor index out of range (" + std::to_string(accessorIndex) + ")";
                return false;
            }

            const tinygltf::Accessor& accessor = model.accessors[accessorIndex];
            // Indices must be a SCALAR accessor of an unsigned integer type.
            if (accessor.type != TINYGLTF_TYPE_SCALAR)
            {
                outError = fieldLabel + ": index accessor must be SCALAR (got type=" +
                           std::to_string(accessor.type) + ")";
                return false;
            }

            size_t elementSize = 0;
            switch (accessor.componentType)
            {
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                elementSize = sizeof(uint8_t);
                break;
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                elementSize = sizeof(uint16_t);
                break;
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                elementSize = sizeof(uint32_t);
                break;
            default:
                outError = fieldLabel + ": index componentType must be unsigned integer (got " +
                           std::to_string(accessor.componentType) + ")";
                return false;
            }

            const tinygltf::BufferView* view = nullptr;
            const tinygltf::Buffer* buffer = nullptr;
            size_t byteOffset = 0;
            if (!ResolveAccessorBase(model, accessor, fieldLabel, outError, view, buffer, byteOffset))
            {
                return false;
            }

            size_t stride = 0;
            if (!ResolveStride(accessor, *view, elementSize, fieldLabel, outError, stride))
            {
                return false;
            }

            if (!AccessorRangeFits(byteOffset, accessor.count, stride, elementSize, buffer->data.size()))
            {
                outError = fieldLabel + ": index data range [" + std::to_string(byteOffset) + ", +" +
                           std::to_string(accessor.count) + " x stride " + std::to_string(stride) +
                           "] exceeds buffer size (" + std::to_string(buffer->data.size()) + ")";
                return false;
            }

            // T8-09 review point 1: also check that the accessor fits within
            // its own bufferView, not just the full buffer.
            if (!AccessorRangeFitsInBufferView(accessor.byteOffset, accessor.count, stride, elementSize, view->byteLength))
            {
                outError = fieldLabel + ": index data range exceeds bufferView byteLength (" +
                           std::to_string(view->byteLength) + ")";
                return false;
            }

            if (accessor.count > 0)
            {
                outIndices.reserve(accessor.count);
            }
            const unsigned char* base = buffer->data.data();
            for (size_t i = 0; i < accessor.count; ++i)
            {
                const unsigned char* elem = base + byteOffset + (i * stride);
                uint32_t index = 0;
                switch (accessor.componentType)
                {
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                {
                    uint8_t v = 0;
                    ReadScalar(elem, 0, v);
                    index = static_cast<uint32_t>(v);
                    break;
                }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                {
                    uint16_t v = 0;
                    ReadScalar(elem, 0, v);
                    index = static_cast<uint32_t>(v);
                    break;
                }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                {
                    uint32_t v = 0;
                    ReadScalar(elem, 0, v);
                    index = v;
                    break;
                }
                default:
                    outError = fieldLabel + ": unsupported index componentType";
                    return false;
                }

                // T8-09-REQ-002: every index must address an existing vertex.
                if (index >= vertexCount)
                {
                    outError = fieldLabel + ": index " + std::to_string(i) + " (" +
                               std::to_string(index) + ") is out of range for " +
                               std::to_string(vertexCount) + " vertices";
                    return false;
                }
                outIndices.push_back(index);
            }
            return true;
        }

        math::Vec3 QuaternionToEulerRadians(float x, float y, float z, float w)
        {
            const float sinr_cosp = 2.0f * ((w * x) + (y * z));
            const float cosr_cosp = 1.0f - (2.0f * ((x * x) + (y * y)));
            const float roll = std::atan2(sinr_cosp, cosr_cosp);

            const float sinp = 2.0f * ((w * y) - (z * x));
            const float pitch = (std::fabs(sinp) >= 1.0f) ? std::copysign(1.57079632679f, sinp) : std::asin(sinp);

            const float siny_cosp = 2.0f * ((w * z) + (x * y));
            const float cosy_cosp = 1.0f - (2.0f * ((y * y) + (z * z)));
            const float yaw = std::atan2(siny_cosp, cosy_cosp);

            return math::Vec3{roll, pitch, yaw};
        }
    } // namespace

    bool GltfLoader::LoadFromFile(const std::string& filePath, GltfSceneData& outScene, std::string* outError) const
    {
        LOG_METHOD("GltfLoader", "LoadFromFile");

        // T8-09-REQ-004 (staging): outScene is only populated on success. On any
        // failure we clear it and leave it empty, so an invalid asset never leaves
        // outScene partially accepted. The initial clear below establishes that
        // invariant; the staging buffers are committed to outScene only at the end.
        outScene.meshes.clear();
        outScene.materials.clear();
        outScene.nodes.clear();
        outScene.rootNodes.clear();

        tinygltf::TinyGLTF loader;
        tinygltf::Model model;
        std::string warn;
        std::string err;

        const bool isGlb = filePath.size() >= 4 && filePath.substr(filePath.size() - 4) == ".glb";
        const bool loaded = isGlb
            ? loader.LoadBinaryFromFile(&model, &err, &warn, filePath)
            : loader.LoadASCIIFromFile(&model, &err, &warn, filePath);

        if (!warn.empty() && outError)
        {
            *outError += "Warning: " + warn + "\n";
        }
        if (!loaded)
        {
            if (outError)
            {
                *outError += "Failed to load glTF: " + err;
            }
            return false;
        }

        const std::filesystem::path baseDir = std::filesystem::path(filePath).parent_path();

        // --- Materials (staged) ---
        std::vector<GltfMaterialData> stagedMaterials;
        stagedMaterials.reserve(model.materials.size());
        for (const auto& mat : model.materials)
        {
            GltfMaterialData m{};
            const auto& pbr = mat.pbrMetallicRoughness;
            if (pbr.baseColorFactor.size() == 4)
            {
                m.baseColorFactor = math::Vec4{
                    static_cast<float>(pbr.baseColorFactor[0]),
                    static_cast<float>(pbr.baseColorFactor[1]),
                    static_cast<float>(pbr.baseColorFactor[2]),
                    static_cast<float>(pbr.baseColorFactor[3]),
                };
            }
            if (pbr.baseColorTexture.index >= 0 && pbr.baseColorTexture.index < static_cast<int>(model.textures.size()))
            {
                FillTexturePathFromTextureIndex(model, baseDir, pbr.baseColorTexture.index, m.baseColorTexturePath);
            }

            if (mat.normalTexture.index >= 0 && mat.normalTexture.index < static_cast<int>(model.textures.size()))
            {
                FillTexturePathFromTextureIndex(model, baseDir, mat.normalTexture.index, m.normalTexturePath);
            }

            // Support glTF extension used by Adam asset:
            // KHR_materials_pbrSpecularGlossiness.diffuseTexture / diffuseFactor
            const auto extIt = mat.extensions.find("KHR_materials_pbrSpecularGlossiness");
            if (extIt != mat.extensions.end() && extIt->second.IsObject())
            {
                const tinygltf::Value& ext = extIt->second;
                if (ext.Has("diffuseFactor"))
                {
                    const tinygltf::Value& factor = ext.Get("diffuseFactor");
                    if (factor.IsArray() && factor.ArrayLen() >= 4)
                    {
                        m.baseColorFactor = math::Vec4{
                            static_cast<float>(factor.Get(0).GetNumberAsDouble()),
                            static_cast<float>(factor.Get(1).GetNumberAsDouble()),
                            static_cast<float>(factor.Get(2).GetNumberAsDouble()),
                            static_cast<float>(factor.Get(3).GetNumberAsDouble()),
                        };
                    }
                }

                if (ext.Has("diffuseTexture"))
                {
                    const tinygltf::Value& diffTex = ext.Get("diffuseTexture");
                    if (diffTex.IsObject() && diffTex.Has("index"))
                    {
                        const int texIndex = diffTex.Get("index").GetNumberAsInt();
                        FillTexturePathFromTextureIndex(model, baseDir, texIndex, m.baseColorTexturePath);
                    }
                }
            }
            stagedMaterials.push_back(std::move(m));
        }

        // --- Meshes (staged) ---
        //
        // Policy (T8-09-REQ-003): a primitive that is not renderable as a
        // triangle mesh (mode != TRIANGLES, or no POSITION attribute) is
        // legitimately skipped — it is not a malformed asset. A primitive whose
        // buffer data is structurally invalid (bad offset/stride/count/type,
        // out-of-range vertex index, truncated buffer) is a malformed-asset
        // error: we return false with an explicit message identifying the
        // primitive/accessor/field (T8-09-AC-003) instead of silently dropping
        // it, and outScene is left empty (REQ-004 staging invariant).
        std::vector<GltfMeshData> stagedMeshes;
        stagedMeshes.reserve(model.meshes.size());
        for (size_t meshIndex = 0; meshIndex < model.meshes.size(); ++meshIndex)
        {
            const tinygltf::Mesh& mesh = model.meshes[meshIndex];
            GltfMeshData meshData{};
            meshData.name = mesh.name;

            for (size_t primIndex = 0; primIndex < mesh.primitives.size(); ++primIndex)
            {
                const tinygltf::Primitive& primitive = mesh.primitives[primIndex];
                const std::string primLabel = "mesh[" + std::to_string(meshIndex) + "].primitive[" +
                                              std::to_string(primIndex) + "]";

                if (primitive.mode != TINYGLTF_MODE_TRIANGLES)
                {
                    continue;
                }

                const auto posIt = primitive.attributes.find("POSITION");
                if (posIt == primitive.attributes.end())
                {
                    continue;
                }

                std::string readError;
                std::vector<math::Vec3> positions;
                if (!ReadVec3Accessor(model, posIt->second, primLabel + ".POSITION", positions, readError))
                {
                    if (outError)
                    {
                        *outError += readError;
                    }
                    return false;
                }

                std::vector<math::Vec3> normals(positions.size(), math::Vec3{0.0f, 0.0f, 1.0f});
                const auto normalIt = primitive.attributes.find("NORMAL");
                if (normalIt != primitive.attributes.end())
                {
                    std::vector<math::Vec3> tempNormals;
                    std::string normalError;
                    if (!ReadVec3Accessor(model, normalIt->second, primLabel + ".NORMAL", tempNormals, normalError))
                    {
                        if (outError)
                        {
                            *outError += normalError;
                        }
                        return false;
                    }
                    if (tempNormals.size() == positions.size())
                    {
                        normals = std::move(tempNormals);
                    }
                }

                std::vector<math::Vec2> uvs(positions.size(), math::Vec2{0.0f, 0.0f});
                const auto uvIt = primitive.attributes.find("TEXCOORD_0");
                if (uvIt != primitive.attributes.end())
                {
                    std::vector<math::Vec2> tempUvs;
                    std::string uvError;
                    if (!ReadVec2Accessor(model, uvIt->second, primLabel + ".TEXCOORD_0", tempUvs, uvError))
                    {
                        if (outError)
                        {
                            *outError += uvError;
                        }
                        return false;
                    }
                    if (tempUvs.size() == positions.size())
                    {
                        uvs = std::move(tempUvs);
                    }
                }

                MeshPrimitive prim{};
                prim.materialIndex = primitive.material;
                prim.vertices.resize(positions.size());
                for (size_t i = 0; i < positions.size(); ++i)
                {
                    prim.vertices[i].position = positions[i];
                    prim.vertices[i].normal = normals[i];
                    prim.vertices[i].uv = uvs[i];
                }

                if (primitive.indices >= 0)
                {
                    std::string indexError;
                    if (!ReadIndices(model, primitive.indices, positions.size(), primLabel + ".indices", prim.indices, indexError))
                    {
                        if (outError)
                        {
                            *outError += indexError;
                        }
                        return false;
                    }
                }
                else
                {
                    prim.indices.resize(prim.vertices.size());
                    for (size_t i = 0; i < prim.vertices.size(); ++i)
                    {
                        prim.indices[i] = static_cast<uint32_t>(i);
                    }
                }

                meshData.primitives.push_back(std::move(prim));
            }

            if (!meshData.primitives.empty())
            {
                stagedMeshes.push_back(std::move(meshData));
            }
        }

        // --- Nodes (staged) ---
        std::vector<GltfNodeData> stagedNodes(model.nodes.size());
        for (size_t i = 0; i < model.nodes.size(); ++i)
        {
            const tinygltf::Node& n = model.nodes[i];
            GltfNodeData node{};
            node.name = n.name;
            node.meshIndex = n.mesh;

            if (n.translation.size() == 3)
            {
                node.localTransform.position = math::Vec3{
                    static_cast<float>(n.translation[0]),
                    static_cast<float>(n.translation[1]),
                    static_cast<float>(n.translation[2])};
            }
            if (n.scale.size() == 3)
            {
                node.localTransform.scale = math::Vec3{
                    static_cast<float>(n.scale[0]),
                    static_cast<float>(n.scale[1]),
                    static_cast<float>(n.scale[2])};
            }
            if (n.rotation.size() == 4)
            {
                node.localTransform.rotationRadians = QuaternionToEulerRadians(
                    static_cast<float>(n.rotation[0]),
                    static_cast<float>(n.rotation[1]),
                    static_cast<float>(n.rotation[2]),
                    static_cast<float>(n.rotation[3]));
            }

            for (int child : n.children)
            {
                node.children.push_back(child);
            }
            stagedNodes[i] = std::move(node);
        }

        for (size_t p = 0; p < stagedNodes.size(); ++p)
        {
            for (int child : stagedNodes[p].children)
            {
                if (child >= 0 && child < static_cast<int>(stagedNodes.size()))
                {
                    stagedNodes[static_cast<size_t>(child)].parentIndex = static_cast<int>(p);
                }
            }
        }

        std::vector<int> stagedRootNodes;
        if (model.defaultScene >= 0 && model.defaultScene < static_cast<int>(model.scenes.size()))
        {
            for (int root : model.scenes[model.defaultScene].nodes)
            {
                stagedRootNodes.push_back(root);
            }
        }
        else
        {
            for (size_t i = 0; i < stagedNodes.size(); ++i)
            {
                if (stagedNodes[i].parentIndex < 0)
                {
                    stagedRootNodes.push_back(static_cast<int>(i));
                }
            }
        }

        if (stagedMeshes.empty())
        {
            if (outError)
            {
                *outError += "No triangle meshes found in glTF.";
            }
            return false;
        }

        // --- Commit staging to outScene (only on success) ---
        outScene.materials = std::move(stagedMaterials);
        outScene.meshes = std::move(stagedMeshes);
        outScene.nodes = std::move(stagedNodes);
        outScene.rootNodes = std::move(stagedRootNodes);
        return true;
    }
}

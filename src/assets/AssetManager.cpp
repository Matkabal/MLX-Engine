#include "assets/AssetManager.h"

#include <filesystem>

#include "core/Logger.h"

namespace assets
{
    namespace
    {
        // T8-10 (F-08): normalize a path string into a canonical cache key.
        //
        // Policy (documented in handoffs/T8-10.md):
        //   - Lexical canonicalization via weakly_canonical: resolves "." and
        //     ".." segments and collapses duplicate separators WITHOUT
        //     requiring the file to exist (unlike canonical(), which also
        //     resolves symlinks and needs the file present). This keeps the
        //     cache working for not-yet-created assets and avoids surprising
        //     symlink resolution.
        //   - Windows path separators are normalized to '\' so that "a/b" and
        //     "a\b" map to the same key. The filesystem is case-insensitive
        //     on Windows, but the cache key stays case-sensitive: two
        //     differently-cased paths are treated as distinct entries. This
        //     is deliberate — case-folding would require a heuristic and
        //     could collide distinct assets on case-sensitive filesystems
        //     (e.g. when the project is later moved to a case-sensitive
        //     volume). The path string always originates from the same
        //     resolver (Dx11Renderer::ResolveModelPath / core::Paths), so
        //     case differences do not occur in practice.
        //   - The ORIGINAL path (as received) is stored in sourcePath for
        //     diagnostics; only the cache key is normalized.
        //
        // Returns the normalized key. On canonicalization failure (should
        // not happen for valid paths), falls back to the input string.
        std::string CanonicalCacheKey(const std::string& path)
        {
            if (path.empty())
            {
                return path;
            }

            std::error_code ec;
            const std::filesystem::path normalized = std::filesystem::weakly_canonical(
                std::filesystem::path(path), ec);
            if (ec)
            {
                // Fallback: use the input unchanged. Canonicalization failure
                // is non-fatal; the load will proceed and the cache will key
                // on the raw string (same behavior as before T8-10).
                return path;
            }

            return normalized.string();
        }
    } // namespace

    std::shared_ptr<const LoadedGltfAsset> AssetManager::LoadGltf(const std::string& assetPath, std::string* outError)
    {
        const std::string cacheKey = CanonicalCacheKey(assetPath);

        const auto it = gltfCache_.find(cacheKey);
        if (it != gltfCache_.end())
        {
            return it->second;
        }

        LOG_METHOD("AssetManager", "LoadGltf");
        auto loaded = std::make_shared<LoadedGltfAsset>();
        loaded->sourcePath = assetPath;

        std::string loadError;
        if (!gltfLoader_.LoadFromFile(assetPath, loaded->scene, &loadError))
        {
            // T8-10-REQ-002: a failed load is NOT cached. The caller may
            // retry (e.g. after fixing the file) and must get a fresh load
            // attempt, not a poisoned cache entry.
            if (outError)
            {
                *outError = loadError;
            }
            return nullptr;
        }

        gltfCache_[cacheKey] = loaded;
        return loaded;
    }
}
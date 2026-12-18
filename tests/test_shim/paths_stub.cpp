// Native test shim: replaces the Windows-only src/core/Paths.cpp for the
// Linux test binary. Paths are only used by MaterialLibrary to anchor shader
// file locations; tests never render, so a deterministic relative path is
// sufficient.
#include "core/Paths.h"

namespace core
{
    std::string Paths::ResolveDataPath(const std::string& relativePath)
    {
        return "data/" + relativePath;
    }
}
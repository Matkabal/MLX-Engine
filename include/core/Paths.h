#pragma once

#include <filesystem>
#include <string>

namespace core
{
    class Paths
    {
    public:
        // Directory that contains the running executable. Empty string when
        // the module path cannot be determined (e.g. GetModuleFileNameW failure).
        static std::string ExeDirectory();

        // Converts a data-relative path (e.g. "assets/models", "projects",
        // "shaders/triangle_vs.hlsl") into one anchored on the executable.
        // Candidate order: ExeDirectory()/<relative>, ExeDirectory()/../<relative>,
        // then the input path unchanged (process CWD-relative). The first
        // candidate that exists wins; if none exists, the input is returned
        // unchanged so error messages keep the original path.
        // Absolute inputs and inputs that already exist as-is are returned
        // unchanged.
        static std::string ResolveDataPath(const std::string& relativePath);

        // UTF-8 / UTF-16 conversions used by call sites that feed wide APIs
        // (e.g. D3DCompileFromFile) with resolved paths.
        static std::wstring ToWideUtf8(const std::string& text);

    private:
        static std::string ToUtf8(const std::wstring& text);
    };
}

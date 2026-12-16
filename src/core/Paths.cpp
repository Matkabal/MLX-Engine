#include "core/Paths.h"

#include <windows.h>

#include <filesystem>

namespace core
{
    namespace
    {
        // Cached executable directory; resolved lazily on first use because
        // GetModuleFileNameW requires the module handle that is only valid
        // once the process is fully loaded.
        const std::string& CachedExeDirectory()
        {
            static const std::string cached = []()
            {
                wchar_t buffer[MAX_PATH + 1]{};
                const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
                if (length == 0 || length > MAX_PATH)
                {
                    return std::string();
                }
                // Local UTF-16 -> UTF-8 conversion (Paths::ToUtf8 is private).
                const int count = WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
                if (count <= 0)
                {
                    return std::string();
                }
                std::string out(static_cast<size_t>(count), '\0');
                WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length), out.data(), count, nullptr, nullptr);
                if (!out.empty() && out.back() == '\0')
                {
                    out.pop_back();
                }
                return out;
            }();
            return cached;
        }
    } // namespace

    std::string Paths::ExeDirectory()
    {
        const std::string exePath = CachedExeDirectory();
        if (exePath.empty())
        {
            return std::string();
        }
        return std::filesystem::path(exePath).parent_path().string();
    }

    std::string Paths::ResolveDataPath(const std::string& relativePath)
    {
        if (relativePath.empty())
        {
            return relativePath;
        }

        const std::filesystem::path input(relativePath);
        if (input.is_absolute())
        {
            return relativePath;
        }
        if (std::filesystem::exists(input))
        {
            return relativePath;
        }

        const std::string exeDir = ExeDirectory();
        if (exeDir.empty())
        {
            return relativePath;
        }

        const std::filesystem::path exeDirPath(exeDir);
        const std::filesystem::path nearest = exeDirPath / input;
        if (std::filesystem::exists(nearest))
        {
            return nearest.string();
        }

        std::error_code ec;
        const std::filesystem::path parent = std::filesystem::weakly_canonical(exeDirPath / L"..", ec);
        if (!ec)
        {
            const std::filesystem::path parentCandidate = parent / input;
            if (std::filesystem::exists(parentCandidate))
            {
                return parentCandidate.string();
            }
        }

        return relativePath;
    }

    std::string Paths::ToUtf8(const std::wstring& text)
    {
        if (text.empty())
        {
            return std::string();
        }

        const int count = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
        if (count <= 1)
        {
            return std::string();
        }

        std::string out(static_cast<size_t>(count), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), count, nullptr, nullptr);
        if (!out.empty() && out.back() == '\0')
        {
            out.pop_back();
        }
        return out;
    }

    std::wstring Paths::ToWideUtf8(const std::string& text)
    {
        if (text.empty())
        {
            return std::wstring();
        }

        const int count = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
        if (count <= 1)
        {
            return std::wstring();
        }

        std::wstring out(static_cast<size_t>(count), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), count);
        if (!out.empty() && out.back() == L'\0')
        {
            out.pop_back();
        }
        return out;
    }
}

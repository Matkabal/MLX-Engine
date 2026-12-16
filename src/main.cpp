#include <windows.h>

#include <excpt.h>
#include <stdio.h>

#include <stdexcept>

#include "core/Logger.h"
#include "core/Paths.h"
#include "editor/core/EditorApplication.h"

namespace
{
    // Converts silent terminations (unhandled C++ exceptions, access
    // violations) into a logged error + visible message box so the failure
    // reason survives in log/engine.log instead of dying without a trace.
    LONG WINAPIUnhandledExceptionFilter(EXCEPTION_POINTERS* info)
    {
        char buffer[512];
        snprintf(
            buffer, sizeof(buffer),
            "Unhandled exception 0x%08lX at address %p",
            static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode),
            info->ExceptionRecord->ExceptionAddress);

        core::Logger::Instance().Log(
            core::LogLevel::Error, "WinMain", "UnhandledException", buffer);
        MessageBoxA(
            nullptr, buffer, "MLX Editor Error", MB_ICONERROR | MB_OK);
        return EXCEPTION_EXECUTE_HANDLER;
    }
}

int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR lpCmdLine, int)
{
    const LPTOP_LEVEL_EXCEPTION_FILTER previousFilter = SetUnhandledExceptionFilter(&UnhandledExceptionFilter);

    editor::EditorApplication app{};
    int result = -1;
    try
    {
        // Allow passing project path as first command-line argument to skip project browser
        std::string projectPath;
        if (lpCmdLine && *lpCmdLine)
        {
            // Convert LPSTR (char*) to std::string directly
            projectPath = lpCmdLine;
        }
        
        if (app.Initialize(hInstance, projectPath.empty() ? nullptr : &projectPath))
        {
            result = app.Run();
        }
    }
    catch (const std::exception& e)
    {
        core::Logger::Instance().Log(
            core::LogLevel::Error, "WinMain", "UnhandledException", e.what());
        MessageBoxA(
            nullptr, e.what(), "MLX Editor Error", MB_ICONERROR | MB_OK);
        result = -1;
    }
    catch (...)
    {
        core::Logger::Instance().Log(
            core::LogLevel::Error, "WinMain", "UnhandledException", "unknown C++ exception");
        MessageBoxA(
            nullptr, "Unknown exception", "MLX Editor Error", MB_ICONERROR | MB_OK);
        result = -1;
    }

    SetUnhandledExceptionFilter(previousFilter);
    return result;
}
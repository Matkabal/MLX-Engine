// T8-11: DX11 Structured Error Handling — tests integrated into engine_tests.
// Validates that HRESULT failures are propagated gracefully without ExitProcess.
// Exercises production Dx11Context code paths directly (no simulation).

#include <windows.h>
#include <d3d11.h>
#include <string>
#include <vector>
#include <stdexcept>

#include "core/Logger.h"
#include "renderer/Dx11Context.h"

namespace
{
    bool Require(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
        return true;
    }

    // T8-11-TEST-001: Resize with zero dimensions must fail without crashing.
    void TestResizeZeroDimensions()
    {
        renderer::Dx11Context ctx;
        Require(!ctx.Resize(0, 0), "T8-11: Resize(0,0) must return false (zero dims rejected).");
        Require(!ctx.Resize(800, 0), "T8-11: Resize(800,0) must return false.");
        Require(!ctx.Resize(0, 600), "T8-11: Resize(0,600) must return false.");
    }

    // T8-11-TEST-002: Resize before initialization must fail gracefully.
    void TestResizeBeforeInitialize()
    {
        renderer::Dx11Context ctx;
        Require(!ctx.Resize(800, 600), "T8-11: Resize before Initialize must return false.");
    }

    // T8-11-TEST-003: BeginFrame before initialization must fail.
    void TestBeginFrameBeforeInitialize()
    {
        renderer::Dx11Context ctx;
        const float clearColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        Require(!ctx.BeginFrame(clearColor), "T8-11: BeginFrame before Initialize must return false.");
    }

    // T8-11-TEST-004: EndFrame before initialization must not crash (Present guarded).
    void TestEndFrameBeforeInitialize()
    {
        renderer::Dx11Context ctx;
        ctx.EndFrame();  // No swap chain — must be a no-op, not a crash.
    }

    // T8-11-TEST-005: CreateSceneRenderTarget with zero dimensions must fail.
    void TestSceneRenderTargetZeroDimensions()
    {
        renderer::Dx11Context ctx;
        Require(!ctx.CreateSceneRenderTarget(0, 600),
            "T8-11: CreateSceneRenderTarget(0,600) must return false (zero width).");
        Require(!ctx.CreateSceneRenderTarget(800, 0),
            "T8-11: CreateSceneRenderTarget(800,0) must return false (zero height).");
    }

    // T8-11-TEST-006: Logger captures error messages (validates LOG_ERROR path
    // used by all structured error handling).
    void TestLoggerErrorCapture()
    {
        core::Logger::Instance().Clear();
        core::Logger::Instance().Log(core::LogLevel::Error, "T811", "Test", "T811 test error message");

        std::vector<core::LogEntry> entries;
        core::Logger::Instance().GetLogRingSnapshot(entries);

        bool found = false;
        for (const auto& entry : entries)
        {
            if (entry.level == core::LogLevel::Error &&
                entry.message.find("T811 test error message") != std::string::npos)
            {
                found = true;
                break;
            }
        }
        Require(found, "T8-11: Logger did not capture the T811 error message.");
    }

    // T8-11-TEST-007: Scene render target resize with invalid dimensions must
    // fail gracefully (device not initialized path).
    void TestResizeSceneRenderTargetInvalidDims()
    {
        renderer::Dx11Context ctx;
        Require(!ctx.ResizeSceneRenderTarget(0, 600),
            "T8-11: ResizeSceneRenderTarget(0,600) must return false (zero width).");
        Require(!ctx.ResizeSceneRenderTarget(800, 0),
            "T8-11: ResizeSceneRenderTarget(800,0) must return false (zero height).");
    }
}

bool RunT811Dx11ErrorHandlingTests()
{
    core::Logger::Instance().Log(core::LogLevel::Info, "T811", "main",
        "Starting T8-11 DX11 error handling tests");

    const std::vector<std::pair<const char*, void(*)()>> tests = {
        {"ResizeZeroDimensions", TestResizeZeroDimensions},
        {"ResizeBeforeInitialize", TestResizeBeforeInitialize},
        {"BeginFrameBeforeInitialize", TestBeginFrameBeforeInitialize},
        {"EndFrameBeforeInitialize", TestEndFrameBeforeInitialize},
        {"SceneRenderTargetZeroDimensions", TestSceneRenderTargetZeroDimensions},
        {"LoggerErrorCapture", TestLoggerErrorCapture},
        {"ResizeSceneRenderTargetInvalidDims", TestResizeSceneRenderTargetInvalidDims},
    };

    int failures = 0;
    for (const auto& [name, func] : tests)
    {
        core::Logger::Instance().Log(core::LogLevel::Info, "T811", "main",
            std::string("Running test: ") + name);
        try
        {
            func();
            core::Logger::Instance().Log(core::LogLevel::Info, "T811", "main",
                std::string("Test PASSED: ") + name);
        }
        catch (const std::exception& ex)
        {
            ++failures;
            core::Logger::Instance().Log(core::LogLevel::Error, "T811", "main",
                std::string("Test FAILED: ") + name + " — " + ex.what());
        }
        catch (...)
        {
            ++failures;
            core::Logger::Instance().Log(core::LogLevel::Error, "T811", "main",
                std::string("Test CRASHED: ") + name);
        }
    }

    core::Logger::Instance().Log(core::LogLevel::Info, "T811", "main",
        "Completed: " + std::to_string(tests.size()) + " tests, " +
        std::to_string(failures) + " failures");

    if (failures > 0)
    {
        throw std::runtime_error("T8-11: " + std::to_string(failures) + " test(s) failed.");
    }
    return true;
}
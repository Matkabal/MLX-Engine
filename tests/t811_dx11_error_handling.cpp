// T8-11: DX11 Structured Error Handling
// Validates that HRESULT failures are propagated gracefully without ExitProcess

#include <windows.h>
#include <d3d11.h>
#include <string>
#include <vector>

#include "core/Logger.h"
#include "renderer/Dx11Context.h"
#include "renderer/Dx11Renderer.h"

// Simple test framework - no external dependencies
struct TestCase
{
    std::string name;
    bool (*func)();
};

static std::vector<TestCase> g_tests;
static int g_failures = 0;

#define TEST(name) \
    static bool test_##name(); \
    struct Register_##name { \
        Register_##name() { \
            g_tests.push_back({#name, test_##name}); \
        } \
    } register_##name; \
    static bool test_##name()

#define ASSERT_TRUE(cond) do { \
    if (!(cond)) { \
        ++g_failures; \
        Logger::Instance().Log(LogLevel::Error, "T811", "Test", \
            "FAILED: " #cond " at line " + std::to_string(__LINE__)); \
        return false; \
    } \
} while(0)

#define ASSERT_FALSE(cond) ASSERT_TRUE(!(cond))

// Test 1: Resize with zero dimensions should fail gracefully
TEST(ResizeZeroDimensions)
{
    renderer::Dx11Context ctx;
    // Don't initialize - just test the guard
    bool result = ctx.Resize(0, 0);
    ASSERT_FALSE(result);
    return true;
}

// Test 2: Resize before initialization should fail
TEST(ResizeBeforeInitialize)
{
    renderer::Dx11Context ctx;
    bool result = ctx.Resize(800, 600);
    ASSERT_FALSE(result);
    return true;
}

// Test 3: BeginFrame before initialization should fail
TEST(BeginFrameBeforeInitialize)
{
    renderer::Dx11Context ctx;
    const float clearColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    bool result = ctx.BeginFrame(clearColor);
    ASSERT_FALSE(result);
    return true;
}

// Test 4: EndFrame before initialization should not crash (Present guarded)
TEST(EndFrameBeforeInitialize)
{
    renderer::Dx11Context ctx;
    // Should not crash even though swapChain_ is null
    ctx.EndFrame();
    return true;
}

// Test 5: CreateSceneRenderTarget with zero dimensions should fail
TEST(SceneRenderTargetZeroDimensions)
{
    renderer::Dx11Context ctx;
    bool result = ctx.CreateSceneRenderTarget(0, 600);
    ASSERT_FALSE(result);
    result = ctx.CreateSceneRenderTarget(800, 0);
    ASSERT_FALSE(result);
    return true;
}

// Test 6: Logger captures error messages (validation that LOG_ERROR works)
TEST(LoggerErrorCapture)
{
    core::Logger::Instance().Clear();
    core::Logger::Instance().Log(core::LogLevel::Error, "Test", "Test", "T811 test error message");
    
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
    ASSERT_TRUE(found);
    return true;
}

// Test 7: Dx11Renderer Initialize with null HWND should fail gracefully
TEST(RendererInitializeNullHwnd)
{
    renderer::Dx11Renderer renderer;
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    
    // Initialize with null window should fail
    bool result = renderer.Initialize(nullptr, device, context, 800, 600);
    ASSERT_FALSE(result);
    return true;
}

int main()
{
    Logger::Instance().Log(LogLevel::Info, "T811", "main", "Starting T8-11 DX11 error handling tests");
    
    for (const auto& test : g_tests)
    {
        Logger::Instance().Log(LogLevel::Info, "T811", "main", 
            "Running test: " + test.name);
        
        try
        {
            if (!test.func())
            {
                Logger::Instance().Log(LogLevel::Error, "T811", "main",
                    "Test FAILED: " + test.name);
                ++g_failures;
            }
            else
            {
                Logger::Instance().Log(LogLevel::Info, "T811", "main",
                    "Test PASSED: " + test.name);
            }
        }
        catch (...)
        {
            Logger::Instance().Log(LogLevel::Error, "T811", "main",
                "Test CRASHED: " + test.name);
            ++g_failures;
        }
    }
    
    Logger::Instance().Log(LogLevel::Info, "T811", "main",
        "Completed: " + std::to_string(g_tests.size()) + " tests, " +
        std::to_string(g_failures) + " failures");
    
    return g_failures > 0 ? 1 : 0;
}
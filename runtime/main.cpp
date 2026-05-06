#include <windows.h>

#include "runtime/RuntimeApplication.h"

int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int)
{
    runtime::RuntimeApplication app{};
    if (!app.Initialize(hInstance))
    {
        return -1;
    }
    return app.Run();
}

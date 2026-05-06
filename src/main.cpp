#include <windows.h>

#include "editor/core/EditorApplication.h"

int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int)
{
    editor::EditorApplication app{};
    if (!app.Initialize(hInstance))
    {
        return -1;
    }
    return app.Run();
}

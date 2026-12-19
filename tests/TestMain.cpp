#include <exception>
#include <iostream>

bool RunEcsWorldTests();
bool RunSceneAssetTests();
bool RunLegacyEcsTests();
bool RunSceneRepositoryTests();
bool RunSceneLoadValidationTests();
bool RunDirtyStateTests();
bool RunProjectSwitchTests();
bool RunGltfLoaderTests();
bool RunAssetManagerTests();
bool RunT811Dx11ErrorHandlingTests();
bool RunT813LoggerTests();

int main()
{
    try
    {
        if (!RunEcsWorldTests())
        {
            return 1;
        }
        if (!RunSceneAssetTests())
        {
            return 1;
        }
        if (!RunLegacyEcsTests())
        {
            return 1;
        }
        if (!RunSceneRepositoryTests())
        {
            return 1;
        }
        if (!RunSceneLoadValidationTests())
        {
            return 1;
        }
        if (!RunDirtyStateTests())
        {
            return 1;
        }
        if (!RunProjectSwitchTests())
        {
            return 1;
        }
        if (!RunGltfLoaderTests())
        {
            return 1;
        }
        if (!RunAssetManagerTests())
        {
            return 1;
        }
        if (!RunT811Dx11ErrorHandlingTests())
        {
            return 1;
        }
        if (!RunT813LoggerTests())
        {
            return 1;
        }
    }
    catch (const std::exception& ex)
    {
        std::cerr << ex.what() << '\n';
        return 1;
    }
    return 0;
}
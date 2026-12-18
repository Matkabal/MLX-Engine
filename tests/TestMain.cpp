#include <exception>
#include <iostream>

bool RunEcsWorldTests();
bool RunSceneAssetTests();
bool RunLegacyEcsTests();
bool RunSceneRepositoryTests();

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
    }
    catch (const std::exception& ex)
    {
        std::cerr << ex.what() << '\n';
        return 1;
    }
    return 0;
}

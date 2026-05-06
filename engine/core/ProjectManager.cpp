#include "engine/core/ProjectManager.h"

#include "assets/SceneRepository.h"

namespace core
{
    bool ProjectManager::OpenProject(const std::string& projectPath, std::string* outError)
    {
        if (projectPath.empty())
        {
            if (outError)
            {
                *outError = "Project path is empty.";
            }
            return false;
        }

        activeProjectPath_ = projectPath;
        return EnsureDefaultScene(outError);
    }

    bool ProjectManager::EnsureDefaultScene(std::string* outError)
    {
        if (activeProjectPath_.empty())
        {
            if (outError)
            {
                *outError = "No active project selected.";
            }
            return false;
        }

        return assets::SceneRepository::EnsureDefaultScene(activeProjectPath_, activeScenePath_, outError);
    }
}

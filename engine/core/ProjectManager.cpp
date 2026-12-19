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

    // T8-08 (DEFECT-T8-08-03): infallible adoption of an already-prepared project.
    // Pure assignment by design — no I/O, no validation that could fail. The
    // prepare phase (ProjectSwitchCoordinator) guarantees the destination project
    // directory exists and its default scene file is present before commit runs,
    // so re-running EnsureDefaultScene here would be redundant fallible I/O. By
    // adopting only the resolved paths, the commit phase stays free of operations
    // that could leave the editor half-switched after the live scene was swapped.
    void ProjectManager::AdoptPreparedProject(const std::string& projectPath, const std::string& scenePath)
    {
        activeProjectPath_ = projectPath;
        activeScenePath_ = scenePath;
    }
}

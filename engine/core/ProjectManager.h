#pragma once

#include <string>

namespace core
{
    class ProjectManager
    {
    public:
        bool OpenProject(const std::string& projectPath, std::string* outError = nullptr);
        bool EnsureDefaultScene(std::string* outError = nullptr);

        const std::string& ActiveProjectPath() const { return activeProjectPath_; }
        const std::string& ActiveScenePath() const { return activeScenePath_; }
        bool HasProject() const { return !activeProjectPath_.empty(); }

    private:
        std::string activeProjectPath_{};
        std::string activeScenePath_{};
    };
}

#pragma once

#include <string>

namespace core
{
    class ProjectManager
    {
    public:
        bool OpenProject(const std::string& projectPath, std::string* outError = nullptr);
        bool EnsureDefaultScene(std::string* outError = nullptr);

        // T8-08 (DEFECT-T8-08-03): infallible adoption of an already-prepared
        // project state. All fallible I/O (ensure project directory, ensure the
        // default scene file) is performed during the prepare phase; the commit
        // phase only assigns the resolved paths. This keeps the commit free of
        // fallible operations that could leave the editor half-switched after
        // the live scene was already swapped. Pure assignment: cannot fail.
        void AdoptPreparedProject(const std::string& projectPath, const std::string& scenePath);

        const std::string& ActiveProjectPath() const { return activeProjectPath_; }
        const std::string& ActiveScenePath() const { return activeScenePath_; }
        bool HasProject() const { return !activeProjectPath_.empty(); }

    private:
        std::string activeProjectPath_{};
        std::string activeScenePath_{};
    };
}

#pragma once

// T8-08 — Transactional project switching.
//
// Extracted from EditorApplication so the prepare/commit decision logic lives
// in a library that engine_tests can link (mlx_editor, which owns the previous
// home of this logic, pulls in Win32/ImGui/DX11 and is not testable headless).
//
// The coordinator owns the *decision* logic only: which fallible operations run,
// in which order, and when the destructive commit may happen. The editor supplies
// the concrete work through ProjectSwitchPorts, so production and tests execute
// the exact same code path — the logic is never duplicated inside a test.
//
// Invariant (T8-08-AC-001): while Prepare is running, nothing observable in the
// active project changes. Commit runs only after every fallible step succeeded.

#include <functional>
#include <string>

namespace core
{
    // Which phase of a switch reported the failure. Reported back to the caller
    // so the UI can tell "save failed" from "destination is broken".
    enum class ProjectSwitchPhase
    {
        None = 0,
        SaveCurrent,   // Persisting unsaved work before switching.
        Prepare,       // Opening/validating the destination project.
        Commit,        // Applying the switch after preparation succeeded.
    };

    struct ProjectSwitchRequest
    {
        std::string targetProjectPath{};
        // True when the caller demands a save even if the scene is clean.
        bool forceSave = false;
        // True when unsaved changes exist. The coordinator refuses to discard
        // them: a failed save aborts the switch (T8-08-REQ-002).
        bool sceneDirty = false;
    };

    struct ProjectSwitchResult
    {
        bool success = false;
        bool committed = false;      // True only if the switch was applied.
        ProjectSwitchPhase failedPhase = ProjectSwitchPhase::None;
        std::string error{};
        // Project path the editor should adopt when committed. Empty otherwise.
        std::string preparedProjectPath{};
        // True when the coordinator decided the switch should not proceed and
        // the caller must keep the current project without an error message
        // (e.g. the user cancelled).
        bool aborted = false;
    };

    // Concrete work supplied by the host application. Every function maps to a
    // real operation the editor already performs. Returning false aborts the
    // switch; the outError string explains why.
    struct ProjectSwitchPorts
    {
        // Persist unsaved work. Return false to abort (REQ-002).
        std::function<bool(bool force, std::string* outError)> saveCurrentScene;
        // Validate the destination directory before touching any state.
        std::function<bool(const std::string& projectPath, std::string* outError)> validateProjectDirectory;
        // Open the destination project in isolation and resolve its scene path.
        // Must NOT mutate the currently active project.
        std::function<bool(const std::string& projectPath, std::string& outScenePath, std::string* outError)> openProjectStaged;
        // Parse and validate the destination scene without touching the live scene.
        std::function<bool(const std::string& scenePath, std::string* outError)> validateScene;
        // Load the destination material library in isolation.
        std::function<bool(const std::string& projectPath, std::string* outError)> prepareMaterials;
        // Apply the switch. Called only after every step above succeeded.
        // Returning false reports a commit-phase failure.
        std::function<bool(const std::string& projectPath, const std::string& scenePath, std::string* outError)> commitSwitch;
    };

    class ProjectSwitchCoordinator
    {
    public:
        // Runs prepare, then commit if prepare fully succeeded.
        // Never destructive on the prepare path.
        static ProjectSwitchResult Execute(const ProjectSwitchRequest& request, const ProjectSwitchPorts& ports);

    private:
        static ProjectSwitchResult Fail(ProjectSwitchPhase phase, const std::string& error);
        static bool InvokePrepare(const ProjectSwitchRequest& request, const ProjectSwitchPorts& ports,
                                  std::string& outScenePath, std::string* outError);
    };
}
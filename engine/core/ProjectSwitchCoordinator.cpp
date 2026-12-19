#include "engine/core/ProjectSwitchCoordinator.h"

#include "core/Logger.h"

namespace core
{
    ProjectSwitchResult ProjectSwitchCoordinator::Fail(ProjectSwitchPhase phase, const std::string& error)
    {
        ProjectSwitchResult result{};
        result.success = false;
        result.committed = false;
        result.failedPhase = phase;
        result.error = error;
        return result;
    }

    bool ProjectSwitchCoordinator::InvokePrepare(const ProjectSwitchRequest& request, const ProjectSwitchPorts& ports,
                                                 std::string& outScenePath, std::string* outError)
    {
        // Reports a prepare-phase failure: prefers the port's own error text and
        // falls back to a generic message when the port gave none, logs it and
        // yields false. Keeps the port message from being clobbered.
        auto reject = [&](const std::string& fallback) {
            std::string message = (outError && !outError->empty()) ? *outError : fallback;
            if (outError)
            {
                *outError = message;
            }
            LOG_ERROR("ProjectSwitchCoordinator", "InvokePrepare", message);
            return false;
        };
        // Clears any stale text left by a prior check so a later reject cannot
        // report the wrong port's message.
        auto clearError = [&]() { if (outError) outError->clear(); };

        clearError();
        if (ports.validateProjectDirectory && !ports.validateProjectDirectory(request.targetProjectPath, outError))
        {
            return reject("Destination project directory is invalid.");
        }

        clearError();
        if (ports.openProjectStaged &&
            !ports.openProjectStaged(request.targetProjectPath, outScenePath, outError))
        {
            return reject("Failed to open destination project.");
        }

        if (outScenePath.empty())
        {
            return reject("Destination project did not resolve a scene path.");
        }

        clearError();
        if (ports.validateScene && !ports.validateScene(outScenePath, outError))
        {
            return reject("Failed to validate destination scene.");
        }

        clearError();
        if (ports.prepareMaterials && !ports.prepareMaterials(request.targetProjectPath, outError))
        {
            return reject("Failed to prepare destination materials.");
        }

        return true;
    }

    ProjectSwitchResult ProjectSwitchCoordinator::Execute(const ProjectSwitchRequest& request,
                                                          const ProjectSwitchPorts& ports)
    {
        LOG_METHOD("ProjectSwitchCoordinator", "Execute");

        if (request.targetProjectPath.empty())
        {
            return Fail(ProjectSwitchPhase::Prepare, "Target project path is empty.");
        }

        // Phase 0 — persist unsaved work before anything else can discard it.
        // A failed save must abort the switch so unsaved changes survive.
        if (request.sceneDirty)
        {
            std::string saveError;
            if (ports.saveCurrentScene && !ports.saveCurrentScene(request.forceSave, &saveError))
            {
                return Fail(ProjectSwitchPhase::SaveCurrent,
                            saveError.empty() ? "Saving the current scene failed." : saveError);
            }
        }

        // Phase 1 — prepare. Non-destructive: the active project stays intact.
        std::string scenePath{};
        std::string prepareError{};
        if (!InvokePrepare(request, ports, scenePath, &prepareError))
        {
            return Fail(ProjectSwitchPhase::Prepare,
                        prepareError.empty() ? "Preparing the destination project failed." : prepareError);
        }

        // Phase 2 — commit. Reached only when every fallible step succeeded.
        std::string commitError{};
        if (ports.commitSwitch && !ports.commitSwitch(request.targetProjectPath, scenePath, &commitError))
        {
            ProjectSwitchResult result = Fail(ProjectSwitchPhase::Commit,
                                              commitError.empty() ? "Applying the project switch failed." : commitError);
            // The switch was not applied; the previous project remains active.
            result.committed = false;
            return result;
        }

        ProjectSwitchResult result{};
        result.success = true;
        result.committed = true;
        result.failedPhase = ProjectSwitchPhase::None;
        result.preparedProjectPath = request.targetProjectPath;
        return result;
    }
}
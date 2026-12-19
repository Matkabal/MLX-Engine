#pragma once

// T8-08 (DEFECT-T8-08-03) — Commit-phase state transition for project switching.
//
// This header holds the ONE real implementation of the commit step: how the live
// scene is swapped and how the destination project is adopted. Both the editor's
// commit port (EditorApplication::BuildProjectSwitchPorts) and the engine_tests
// regression suite call this same function, so the tests exercise the exact
// production code path rather than a stand-in (the coordinator tests only prove
// the decision logic; they cannot prove the real state-preserving transition).
//
// Why the commit is safe (structural fix, not a reordering trick):
//   1. scene::SceneManager::LoadScene parses the destination scene into a local
//      list BEFORE it clears the live scene (engine/scene/SceneManager.cpp). It
//      is therefore non-destructive on failure: a destination scene that cannot
//      be loaded leaves the previous scene fully intact.
//   2. core::ProjectManager::AdoptPreparedProject is pure assignment — infallible.
//      All fallible I/O (ensure project directory, ensure default scene file)
//      already happened during the prepare phase, so the commit performs no
//      fallible operation after the destructive scene swap.
//
// Consequence: there is no ordering in which a fallible operation can run after
// the previous scene was destroyed. If LoadScene fails, the previous scene and
// the previous project identity are both preserved. If LoadScene succeeds, the
// infallible adoption always completes.
//
// Layering note: this is a header-only inline function. mlx_core does not
// compile a translation unit for it, so the library itself gains no dependency
// on mlx_scene; only the translation units that include it (the editor and the
// test binary) pull in scene/SceneManager.h, and both already link mlx_scene.

#include <string>

#include "engine/core/ProjectManager.h"
#include "engine/scene/SceneManager.h"

namespace core
{
    // Applies a prepared project switch to the live editor state.
    //
    // projectPath / scenePath are the values resolved during the prepare phase
    // (the coordinator only calls this after every fallible prepare step passed).
    //
    // Returns true on success. Returns false ONLY when the destination scene
    // could not be loaded; in that case the previous scene and project identity
    // are left untouched (LoadScene is non-destructive on failure and the
    // project is not adopted). On success the live scene holds the destination
    // scene and the project manager points at the destination project.
    inline bool CommitProjectSwitchState(core::ProjectManager& projectManager,
                                         scene::SceneManager& sceneManager,
                                         const std::string& projectPath,
                                         const std::string& scenePath,
                                         std::string* outError)
    {
        // Step 1 — load the destination scene first. LoadScene parses before
        // clearing, so a failure here leaves the previous scene untouched and we
        // must NOT adopt the project (the editor would be left half-switched).
        if (!sceneManager.LoadScene(scenePath, outError))
        {
            return false;
        }

        // Step 2 — adopt the destination project. Infallible pure assignment;
        // the live scene was already swapped safely in step 1.
        projectManager.AdoptPreparedProject(projectPath, scenePath);
        return true;
    }
}
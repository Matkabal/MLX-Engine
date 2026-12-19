cmake_minimum_required(VERSION 3.20)

project(DX11Study LANGUAGES CXX)

enable_testing()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

function(mlx_target_defaults target_name)
    get_target_property(target_type ${target_name} TYPE)
    if (target_type STREQUAL "INTERFACE_LIBRARY")
        target_include_directories(${target_name} INTERFACE
            ${CMAKE_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/third_party/tinygltf
            ${CMAKE_SOURCE_DIR}/third_party/stb
            ${CMAKE_SOURCE_DIR}/third_party/imgui
            ${CMAKE_SOURCE_DIR}/third_party/imgui/backends
            ${CMAKE_SOURCE_DIR}/third_party/ImGuizmo
            ${CMAKE_SOURCE_DIR}/third_party/ImGuizmo/src
        )
    else()
        target_include_directories(${target_name} PUBLIC
            ${CMAKE_SOURCE_DIR}
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/third_party/tinygltf
            ${CMAKE_SOURCE_DIR}/third_party/stb
            ${CMAKE_SOURCE_DIR}/third_party/imgui
            ${CMAKE_SOURCE_DIR}/third_party/imgui/backends
            ${CMAKE_SOURCE_DIR}/third_party/ImGuizmo
            ${CMAKE_SOURCE_DIR}/third_party/ImGuizmo/src
        )
    endif()

    if (MSVC AND NOT target_type STREQUAL "INTERFACE_LIBRARY")
        target_compile_options(${target_name} PRIVATE /W4 /permissive- /Zm300)
        target_compile_options(${target_name} PRIVATE /FS)
    endif()
endfunction()

function(mlx_copy_runtime_content target_name)
    add_custom_command(TARGET ${target_name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/shaders"
            "$<TARGET_FILE_DIR:${target_name}>/shaders"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:${target_name}>/assets"
        # Editor UI font (ED-01 refinement): the editor loads the bundled
        # DejaVu Sans at runtime; ship it next to the executable (its own
        # directory is resolved relative to the exe path, not the CWD).
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/third_party/fonts/DejaVuSans.ttf"
            "$<TARGET_FILE_DIR:${target_name}>/DejaVuSans.ttf"
    )
endfunction()

add_library(third_party_imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp
    third_party/imgui/backends/imgui_impl_dx11.cpp
)
mlx_target_defaults(third_party_imgui)
target_link_libraries(third_party_imgui PUBLIC d3d11 d3dcompiler)
if (MINGW)
    # MinGW ignores the MSVC #pragma comment(lib, "dwmapi") in imgui_impl_win32.cpp.
    target_link_libraries(third_party_imgui PUBLIC dwmapi)
endif()

add_library(third_party_imguizmo STATIC
    third_party/ImGuizmo/src/ImGuizmo.cpp
)
mlx_target_defaults(third_party_imguizmo)
target_link_libraries(third_party_imguizmo PUBLIC third_party_imgui)

add_library(mlx_math INTERFACE)
mlx_target_defaults(mlx_math)

add_library(mlx_core STATIC
    engine/core/Application.cpp
    engine/core/EngineContext.cpp
    engine/core/ProjectManager.cpp
    # T8-08: transactional project switching. Lives in mlx_core (not mlx_editor)
    # so engine_tests can link and exercise the same logic the editor runs.
    engine/core/ProjectSwitchCoordinator.cpp
    src/core/Logger.cpp
    src/core/Paths.cpp
    src/core/Window.cpp
    src/core/InputController.cpp
    src/core/CameraController.cpp
)
mlx_target_defaults(mlx_core)
target_link_libraries(mlx_core PUBLIC mlx_math comctl32)

add_library(mlx_input STATIC
    src/input/InputSystem.cpp
)
mlx_target_defaults(mlx_input)
target_link_libraries(mlx_input PUBLIC mlx_core mlx_math)

add_library(mlx_reflection INTERFACE)
mlx_target_defaults(mlx_reflection)

add_library(mlx_ecs STATIC
    engine/ecs/World.cpp
)
mlx_target_defaults(mlx_ecs)
target_link_libraries(mlx_ecs PUBLIC mlx_core mlx_math)

add_library(mlx_assets STATIC
    src/assets/AssetManager.cpp
    src/assets/AssetCatalog.cpp
    src/assets/GltfLoader.cpp
    src/assets/MaterialLibrary.cpp
    src/assets/AssetRegistry.cpp
    src/assets/SceneRepository.cpp
)
mlx_target_defaults(mlx_assets)
target_link_libraries(mlx_assets PUBLIC mlx_core mlx_math mlx_reflection)

add_library(mlx_scene STATIC
    engine/scene/SceneManager.cpp
    src/ecs/EntityManager.cpp
    src/scene/Scene.cpp
    src/scene/SceneRenderer.cpp
    src/scene/systems/TransformSystem.cpp
    src/camera/CameraSystem.cpp
    engine/scene/SceneAsset.cpp
    engine/scene/SceneAssetSerialization.cpp
)
mlx_target_defaults(mlx_scene)
target_link_libraries(mlx_scene PUBLIC mlx_assets mlx_core mlx_math mlx_reflection)

add_library(mlx_renderer_dx11 STATIC
    src/renderer/Dx11Context.cpp
    src/renderer/ShaderLibrary.cpp
    src/renderer/Dx11ShaderProgram.cpp
    src/renderer/Dx11Renderer.cpp
)
mlx_target_defaults(mlx_renderer_dx11)
target_link_libraries(mlx_renderer_dx11 PUBLIC mlx_assets mlx_core mlx_math mlx_scene d3d11 dxgi dxguid d3dcompiler)

add_library(mlx_editor STATIC
    editor/viewport/ViewportController.cpp
    editor/core/EditorApplication.cpp
    src/editor/ProjectBrowserWindow.cpp
    src/editor/SceneHubWindow.cpp
    src/editor/AssetPickerWindow.cpp
    src/editor/MaterialEditorWindow.cpp
    src/editor/ModelImport.cpp
    src/editor/EditorUI.cpp
    src/editor/SceneView.cpp
    src/editor/SceneCamera.cpp
    src/editor/HierarchyPanel.cpp
    src/editor/InspectorPanel.cpp
    src/editor/GizmoSystem.cpp
    src/editor/CameraGizmo.cpp
    src/editor/ProjectPanel.cpp
    src/editor/ConsolePanel.cpp
)
mlx_target_defaults(mlx_editor)
target_link_libraries(mlx_editor PUBLIC
    mlx_assets
    mlx_core
    mlx_input
    mlx_math
    mlx_renderer_dx11
    mlx_scene
    third_party_imgui
    third_party_imguizmo
    comdlg32
    comctl32
    shell32
    ole32
)

add_executable(mlx_launcher WIN32
    src/main.cpp
)
mlx_target_defaults(mlx_launcher)
target_link_libraries(mlx_launcher PRIVATE mlx_editor mlx_assets mlx_core mlx_input mlx_renderer_dx11 mlx_scene)
mlx_copy_runtime_content(mlx_launcher)

add_executable(mlx_runtime WIN32
    runtime/main.cpp
    runtime/RuntimeApplication.cpp
)
mlx_target_defaults(mlx_runtime)
target_link_libraries(mlx_runtime PRIVATE mlx_assets mlx_core mlx_renderer_dx11 mlx_scene)
mlx_copy_runtime_content(mlx_runtime)

add_executable(engine_tests
    tests/TestMain.cpp
    tests/ecs_world_tests.cpp
    tests/scene_asset_tests.cpp
    tests/legacy_ecs_tests.cpp
    tests/scene_repository_tests.cpp
    tests/dirty_state_tests.cpp
    tests/project_switch_tests.cpp
    tests/gltf_loader_tests.cpp
    tests/asset_manager_tests.cpp
    tests/t811_dx11_error_handling.cpp
    tests/t813_logger_tests.cpp
)
mlx_target_defaults(engine_tests)
target_link_libraries(engine_tests PRIVATE mlx_assets mlx_core mlx_ecs mlx_math mlx_reflection mlx_scene mlx_renderer_dx11)
add_test(NAME engine_tests COMMAND engine_tests)

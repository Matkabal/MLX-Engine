cmake_minimum_required(VERSION 3.20)

project(DX11Study LANGUAGES CXX)

enable_testing()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

function(dx11study_target_defaults target_name)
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
    endif()
endfunction()

function(dx11study_copy_runtime_content target_name)
    add_custom_command(TARGET ${target_name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/shaders"
            "$<TARGET_FILE_DIR:${target_name}>/shaders"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:${target_name}>/assets"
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
dx11study_target_defaults(third_party_imgui)
target_link_libraries(third_party_imgui PUBLIC d3d11 d3dcompiler)

add_library(third_party_imguizmo STATIC
    third_party/ImGuizmo/src/ImGuizmo.cpp
)
dx11study_target_defaults(third_party_imguizmo)
target_link_libraries(third_party_imguizmo PUBLIC third_party_imgui)

add_library(engine_math INTERFACE)
dx11study_target_defaults(engine_math)

add_library(engine_core STATIC
    src/core/Logger.cpp
    src/core/Window.cpp
    src/core/InputController.cpp
    src/core/CameraController.cpp
)
dx11study_target_defaults(engine_core)
target_link_libraries(engine_core PUBLIC engine_math comctl32)

add_library(engine_input STATIC
    src/input/InputSystem.cpp
)
dx11study_target_defaults(engine_input)
target_link_libraries(engine_input PUBLIC engine_core engine_math)

add_library(engine_reflection INTERFACE)
dx11study_target_defaults(engine_reflection)

add_library(engine_ecs STATIC
    engine/ecs/World.cpp
)
dx11study_target_defaults(engine_ecs)
target_link_libraries(engine_ecs PUBLIC engine_core engine_math)

add_library(engine_assets STATIC
    src/assets/AssetManager.cpp
    src/assets/AssetCatalog.cpp
    src/assets/GltfLoader.cpp
    src/assets/MaterialLibrary.cpp
    src/assets/AssetRegistry.cpp
    src/assets/SceneRepository.cpp
)
dx11study_target_defaults(engine_assets)
target_link_libraries(engine_assets PUBLIC engine_core engine_math engine_reflection)

add_library(engine_scene STATIC
    src/ecs/EntityManager.cpp
    src/scene/Scene.cpp
    src/scene/SceneRenderer.cpp
    src/scene/systems/TransformSystem.cpp
    src/camera/CameraSystem.cpp
    engine/scene/SceneAsset.cpp
    engine/scene/SceneAssetSerialization.cpp
)
dx11study_target_defaults(engine_scene)
target_link_libraries(engine_scene PUBLIC engine_assets engine_core engine_math engine_reflection)

add_library(engine_renderer STATIC
    src/renderer/Dx11Context.cpp
    src/renderer/ShaderLibrary.cpp
    src/renderer/Dx11ShaderProgram.cpp
    src/renderer/Dx11Renderer.cpp
)
dx11study_target_defaults(engine_renderer)
target_link_libraries(engine_renderer PUBLIC engine_assets engine_core engine_math engine_scene d3d11 dxgi dxguid d3dcompiler)

add_library(editor_support STATIC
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
)
dx11study_target_defaults(editor_support)
target_link_libraries(editor_support PUBLIC
    engine_assets
    engine_core
    engine_input
    engine_math
    engine_renderer
    engine_scene
    third_party_imgui
    third_party_imguizmo
    comdlg32
    comctl32
)

add_executable(editor_app WIN32
    src/main.cpp
)
dx11study_target_defaults(editor_app)
target_link_libraries(editor_app PRIVATE editor_support engine_assets engine_core engine_input engine_renderer engine_scene)
dx11study_copy_runtime_content(editor_app)

add_executable(runtime_app WIN32
    runtime/main.cpp
)
dx11study_target_defaults(runtime_app)
target_link_libraries(runtime_app PRIVATE engine_assets engine_core engine_renderer engine_scene)
dx11study_copy_runtime_content(runtime_app)

add_executable(engine_tests
    tests/TestMain.cpp
    tests/ecs_world_tests.cpp
    tests/scene_asset_tests.cpp
)
dx11study_target_defaults(engine_tests)
target_link_libraries(engine_tests PRIVATE engine_assets engine_core engine_ecs engine_math engine_reflection engine_scene)
add_test(NAME engine_tests COMMAND engine_tests)

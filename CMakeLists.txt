cmake_minimum_required(VERSION 3.24)
project(VeyraEngine VERSION 0.4.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(VEYRA_SIM_ONLY "Build the standalone world simulation without graphics or asset dependencies" OFF)
option(VEYRA_GRAPHICS "Build SDL3/Vulkan application" ON)
option(VEYRA_HEADLESS_GPU_TESTS "Enable Vulkan headless CTest (requires suitable ICD and validation layer)" OFF)
include(CTest)
add_library(veyra_life STATIC
    src/life/simulation.cpp
    src/life/agents/agent.cpp
    src/life/planning/utility.cpp
    src/life/planning/htn.cpp
    src/life/world/scenario.cpp
    src/life/world/economy.cpp
    src/life/persistence/snapshot.cpp)
target_include_directories(veyra_life PUBLIC src)
add_executable(veyra_simulate src/tools/sim_main.cpp)
target_link_libraries(veyra_simulate PRIVATE veyra_life)
if(BUILD_TESTING)
    add_executable(veyra_life_tests tests/test_life.cpp)
    target_link_libraries(veyra_life_tests PRIVATE veyra_life)
    add_test(NAME life_simulation COMMAND veyra_life_tests)
endif()
if(VEYRA_SIM_ONLY)
    return()
endif()
find_package(glm CONFIG REQUIRED)
find_package(assimp CONFIG REQUIRED)
find_path(STB_INCLUDE_DIR stb_image.h PATH_SUFFIXES stb REQUIRED)
add_library(veyra_assets STATIC src/assets/asset_store.cpp src/assets/assimp_importer.cpp src/assets/image_loader.cpp)
target_include_directories(veyra_assets PUBLIC src PRIVATE "${STB_INCLUDE_DIR}")
target_link_libraries(veyra_assets PUBLIC glm::glm PRIVATE assimp::assimp)
add_library(veyra_sim STATIC src/simulation/world.cpp src/simulation/navigation.cpp)
target_include_directories(veyra_sim PUBLIC src)
target_link_libraries(veyra_sim PUBLIC glm::glm veyra_life)
add_library(veyra_render_core STATIC src/render/visibility.cpp src/render/hud.cpp)
target_include_directories(veyra_render_core PUBLIC src)
target_link_libraries(veyra_render_core PUBLIC veyra_assets)
add_library(veyra_game STATIC src/game/house.cpp src/game/district.cpp src/game/game.cpp src/game/checkpoint.cpp)
target_include_directories(veyra_game PUBLIC src)
target_link_libraries(veyra_game PUBLIC veyra_assets veyra_sim veyra_render_core)
if(VEYRA_GRAPHICS)
    find_package(SDL3 3.2 CONFIG REQUIRED)
    find_package(Vulkan 1.4 REQUIRED)
    find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)
    # Vulkan 1.4 supports SPIR-V 1.6. Older glslang binaries do not expose
    # the vulkan1.4 spelling, but their Vulkan 1.3 SPIR-V is valid on 1.4.
    execute_process(COMMAND "${GLSLANG_VALIDATOR}" --help OUTPUT_VARIABLE GLSLANG_HELP ERROR_VARIABLE GLSLANG_ERRORS)
    if(GLSLANG_HELP MATCHES "vulkan1\.4" OR GLSLANG_ERRORS MATCHES "vulkan1\.4")
        set(VEYRA_SHADER_ENV vulkan1.4)
    else()
        set(VEYRA_SHADER_ENV vulkan1.3)
        message(STATUS "glslang lacks vulkan1.4 target spelling; compiling SPIR-V 1.6 for the Vulkan 1.4 runtime")
    endif()
    add_library(veyra_platform STATIC src/platform/window.cpp)
    target_include_directories(veyra_platform PUBLIC src)
    target_link_libraries(veyra_platform PUBLIC SDL3::SDL3 Vulkan::Vulkan)
    add_library(veyra_vulkan STATIC
        src/render/vulkan/context.cpp
        src/render/vulkan/swapchain.cpp
        src/render/vulkan/gpu_resources.cpp
        src/render/vulkan/pipeline.cpp
        src/render/vulkan/renderer.cpp
        src/render/vulkan/vma_impl.cpp)
    target_include_directories(veyra_vulkan PUBLIC src PRIVATE third_party/vma)
    target_link_libraries(veyra_vulkan PUBLIC veyra_platform veyra_render_core)
    foreach(SHADER scene.vert scene.frag shadow.vert hud.vert hud.frag)
        add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shaders/${SHADER}.spv"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
            COMMAND "${GLSLANG_VALIDATOR}" --target-env "${VEYRA_SHADER_ENV}" -V "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}" -o "${CMAKE_CURRENT_BINARY_DIR}/shaders/${SHADER}.spv"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}" VERBATIM)
        list(APPEND SHADER_OUTPUTS "${CMAKE_CURRENT_BINARY_DIR}/shaders/${SHADER}.spv")
    endforeach()
    add_custom_target(veyra_shaders ALL DEPENDS ${SHADER_OUTPUTS})
    add_executable(veyra src/main.cpp)
    target_include_directories(veyra PRIVATE third_party/vma)
    target_link_libraries(veyra PRIVATE veyra_game veyra_vulkan)
    add_dependencies(veyra veyra_shaders)
    add_custom_target(veyra_scene_assets ALL COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:veyra>/assets" VERBATIM)
    add_dependencies(veyra veyra_scene_assets)
endif()
if(BUILD_TESTING)
    add_executable(veyra_tests tests/test_main.cpp)
    target_link_libraries(veyra_tests PRIVATE veyra_game)
    add_test(NAME engine_core COMMAND veyra_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    if(VEYRA_GRAPHICS AND VEYRA_HEADLESS_GPU_TESTS)
        add_test(NAME vulkan_headless COMMAND veyra --headless --validation --frames 30)
        set_tests_properties(vulkan_headless PROPERTIES TIMEOUT 60)
    endif()
endif()

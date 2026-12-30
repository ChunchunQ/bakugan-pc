# bakugan - Bakugan Battle Brawlers (Xbox 360, USA) on ReXGlue. SDK boilerplate lives in generated/rexglue.cmake.
# Public (offline) build. The ReGPU plugin (rexgpu-regpu.dll, Direct3D 12) is built from .\regpu by tools\windows\build_regpu.ps1.
cmake_minimum_required(VERSION 3.25)
project(bakugan LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(generated/rexglue.cmake)

# vpkd3d128 FLOAT16 sign fix, after every codegen run and before the generated code compiles
if(WIN32)
    add_custom_command(TARGET bakugan_codegen POST_BUILD
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/tools/windows/fix_vpkd3d.ps1"
        VERBATIM)
endif()

add_executable(bakugan WIN32 src/main.cpp src/bakugan_fixes.cpp src/bakugan_text_patch.cpp src/nobk_fps_hooks.cpp src/offline/offline_setup.cpp)
rexglue_setup_target(bakugan GPU_PLUGINS xenos)
target_link_libraries(bakugan PRIVATE ole32 uuid)

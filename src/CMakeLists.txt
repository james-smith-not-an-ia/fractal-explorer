# The application: the engine in modules, the window and its page in an ordinary unit.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The window of FractalExplorer is implemented for Linux (Wayland or X11) for now. The core and its tests build "
        "everywhere: -DFRACTAL_BUILD_APP=OFF.")
endif()

find_program(FRACTAL_GLSLC glslc HINTS "$ENV{VULKAN_SDK}/bin" REQUIRED)

# The headers of Vulkan only: the loader is opened when the program starts (engine/VulkanApi.hpp).
find_path(FRACTAL_VULKAN_HEADERS vulkan/vulkan_core.h HINTS "$ENV{VULKAN_SDK}/include")
if(NOT FRACTAL_VULKAN_HEADERS)
    CPMAddPackage(NAME VulkanHeaders GITHUB_REPOSITORY KhronosGroup/Vulkan-Headers GIT_TAG v1.4.309 DOWNLOAD_ONLY YES)
    set(FRACTAL_VULKAN_HEADERS "${VulkanHeaders_SOURCE_DIR}/include" CACHE PATH "The headers of Vulkan" FORCE)
endif()

# WebFront, with the web engine of the system: nothing of a browser is downloaded, whatever is missing.
# -DCPM_WebFront_SOURCE=/path/to/WebFront builds against a local checkout.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(FRACTAL_WEBKITGTK QUIET webkitgtk-6.0)
endif()
if(NOT FRACTAL_WEBKITGTK_FOUND)
    message(FATAL_ERROR "The interface is drawn by WebKitGTK 6, the web engine of the system, which was not found. Install it:\n"
        "  Ubuntu, Debian:  sudo apt install pkg-config libwebkitgtk-6.0-dev\n"
        "  Fedora:          sudo dnf install pkgconf-pkg-config webkitgtk6.0-devel\n"
        "  Arch Linux:      sudo pacman -S pkgconf webkitgtk-6.0\n"
        "The core and its tests do not need it: -DFRACTAL_BUILD_APP=OFF.")
endif()
set(FRACTAL_WEBFRONT_TAG 5417b64bb504bf804446577d80a2eaa4d48364f9 CACHE STRING "Commit or tag of WebFront")
CPMAddPackage(
    NAME WebFront
    GITHUB_REPOSITORY BareNative/WebFront
    GIT_TAG ${FRACTAL_WEBFRONT_TAG}
    OPTIONS "WEBFRONT_EMBED_WEBKITGTK ON" "WEBFRONT_BUILD_EXAMPLES OFF")

# The shaders, compiled to SPIR-V and put in the program as arrays of words.
set(shader_sources ${PROJECT_SOURCE_DIR}/shaders)
set(shader_output ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${shader_output})
set(shader_words "")
set(shader_header "#pragma once\n#include <cstdint>\nnamespace fractal::engine::shaders {\n")
function(fractal_shader name source)
    add_custom_command(
        OUTPUT ${shader_output}/${name}.inc
        COMMAND ${FRACTAL_GLSLC} --target-env=vulkan1.1 -O ${ARGN} -mfmt=num -o ${shader_output}/${name}.inc ${shader_sources}/${source}
        DEPENDS ${shader_sources}/${source} ${shader_sources}/frame.glsl
        COMMENT "Compiling ${source} (${name})" VERBATIM)
    set(shader_words ${shader_words} ${shader_output}/${name}.inc PARENT_SCOPE)
    set(shader_header "${shader_header}inline constexpr std::uint32_t ${name}[] = {\n#include \"${shader_output}/${name}.inc\"\n};\n" PARENT_SCOPE)
endfunction()
fractal_shader(plane32 plane.comp)
fractal_shader(plane64 plane.comp -DDOUBLE)
fractal_shader(solid solid.comp)
fractal_shader(blur blur.comp)
fractal_shader(composeVertex compose.vert)
fractal_shader(composeFragment compose.frag)
file(CONFIGURE OUTPUT ${shader_output}/Shaders.hpp CONTENT "${shader_header}}\n" @ONLY)
add_custom_target(fractal_shaders DEPENDS ${shader_words})

# The engine: the module `fractal.engine` and its partitions.
add_library(fractal_engine STATIC)
target_sources(fractal_engine
    PUBLIC
        FILE_SET CXX_MODULES BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/engine FILES
            engine/Engine.cppm
            engine/Renderer.cppm
            engine/Explorer.cppm
    PRIVATE
        engine/Renderer.cpp
        app/Backend.cpp)
set_target_properties(fractal_engine PROPERTIES CXX_SCAN_FOR_MODULES ON CXX_MODULE_STD ON)
set_source_files_properties(engine/Renderer.cpp PROPERTIES OBJECT_DEPENDS "${shader_words}")
add_dependencies(fractal_engine fractal_shaders)
target_include_directories(fractal_engine PRIVATE engine ${shader_output})
target_include_directories(fractal_engine SYSTEM PRIVATE ${FRACTAL_VULKAN_HEADERS})
target_link_libraries(fractal_engine PUBLIC FractalExplorer::core Threads::Threads PRIVATE fractal_warnings ${CMAKE_DL_LIBS})
# Vulkan's structures are filled by naming the members that are not zero.
target_compile_options(fractal_engine PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wno-missing-field-initializers>)

add_executable(fractal-explorer app/main.cpp app/Host.cpp)
target_compile_definitions(fractal-explorer PRIVATE FRACTAL_VERSION="${PROJECT_VERSION}")
target_link_libraries(fractal-explorer PRIVATE WebFront::WebFront fractal_engine)
webfront_embed_directory(fractal-explorer ${PROJECT_SOURCE_DIR}/ui CLASS ExplorerUI NAMESPACE fractal::app EXCLUDE "(^|/)[.]")
webfront_link_graphics(fractal-explorer)
webfront_setup_frontends_for_target(fractal-explorer)

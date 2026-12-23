cmake_minimum_required(VERSION 4.2)

include("${CMAKE_CURRENT_LIST_DIR}/cmake/ImportStd.cmake")
# The std module is built with the dialect in force here.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

project(
    FractalExplorer
    VERSION 0.1.0
    DESCRIPTION "Explore 2D and 3D fractals: Vulkan compute engines under a WebFront interface, in C++23 modules"
    HOMEPAGE_URL "https://github.com/james-smith-not-an-ia/fractal-explorer"
    LANGUAGES CXX
)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Build out of the sources: cmake -S . -B build -G Ninja")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Below these the failure would come late, from a header or from CMake itself.
if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    message(FATAL_ERROR "FractalExplorer does not build with the Clang of Xcode: use the LLVM of Homebrew.")
elseif((CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS "16.1")
        OR (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS "20"))
    message(FATAL_ERROR "FractalExplorer needs GCC 16.1 or Clang 20 or later; this is ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}.")
endif()

# CMake 4.5 no longer lists the dialects that have `import std;`: it records where the standard library describes its modules.
if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.5")
    if(CMAKE_GENERATOR MATCHES "Ninja" AND EXISTS "${CMAKE_CXX_STDLIB_MODULES_JSON}")
        set(FRACTAL_HAS_IMPORT_STD TRUE)
    endif()
elseif(23 IN_LIST CMAKE_CXX_COMPILER_IMPORT_STD)
    set(FRACTAL_HAS_IMPORT_STD TRUE)
endif()
if(NOT FRACTAL_HAS_IMPORT_STD)
    message(FATAL_ERROR
        "FractalExplorer is written with C++ modules and `import std;`, which this configuration does not provide "
        "(compiler ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}, CMake ${CMAKE_VERSION}, generator ${CMAKE_GENERATOR}). "
        "It needs the Ninja generator and GCC 16.1, Clang 20 with libc++ or MSVC 19.50, or later.")
endif()

if(MSVC)
    string(APPEND CMAKE_CXX_FLAGS " /utf-8")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Cppmcache)
include(Warnings)
include(CPM)

# Only the targets written with modules are scanned for them: the dependencies are not.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

add_library(fractal_warnings INTERFACE)
fractal_set_warnings(fractal_warnings)

option(FRACTAL_BUILD_APP "Build the application: the Vulkan engine in a native window under a WebFront interface" ON)
option(FRACTAL_NATIVE_ARCH "Compile the CPU side (reference orbits, tests) for the processor of this machine" OFF)
if(FRACTAL_NATIVE_ARCH AND NOT MSVC)
    add_compile_options(-march=native)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

find_package(Threads REQUIRED)

add_subdirectory(src/core)
if(FRACTAL_BUILD_APP)
    add_subdirectory(src)
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# The core: the module `fractal` and its partitions. It depends on nothing but the standard library.
add_library(fractal_core STATIC)
add_library(FractalExplorer::core ALIAS fractal_core)
target_sources(fractal_core
    PUBLIC
        FILE_SET CXX_MODULES BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR} FILES
            Fractal.cppm
            Math.cppm
            Catalog.cppm
            Palette.cppm
            Orbit.cppm
            Scene.cppm
            Png.cppm)
set_target_properties(fractal_core PROPERTIES CXX_SCAN_FOR_MODULES ON CXX_MODULE_STD ON)
target_compile_features(fractal_core PUBLIC cxx_std_23)
target_link_libraries(fractal_core PRIVATE $<BUILD_INTERFACE:fractal_warnings>)
if(NOT MSVC)
    # Double-double arithmetic relies on each operation being rounded once: nothing may be contracted or reordered.
    target_compile_options(fractal_core PUBLIC -ffp-contract=off)
endif()

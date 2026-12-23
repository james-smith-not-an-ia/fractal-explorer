# The tests of the core: one program without a framework, and without a GPU.
add_executable(fractalTests tests.cpp)
target_link_libraries(fractalTests PRIVATE FractalExplorer::core fractal_warnings)
set_target_properties(fractalTests PROPERTIES CXX_SCAN_FOR_MODULES ON CXX_MODULE_STD ON)
add_test(NAME core COMMAND fractalTests)

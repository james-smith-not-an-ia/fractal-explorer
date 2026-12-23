#pragma once
// The application: the window, the page over it, the engine under it.
#include <cstdint>
#include <filesystem>
#include <string>

namespace fractal::app {

struct Options {
    std::uint32_t width{1440}, height{900};
    std::string device{};              ///< A part of the name of the Vulkan device to use.
    std::filesystem::path ui{};        ///< Serve the page from this folder instead of the one embedded (development).
    std::string open{};                ///< "mandelbrot" or "mandelbrot/seahorse".
    std::filesystem::path shot{};      ///< Write the window as a PNG once the image is complete, then leave.
    int samples{0};                    ///< Samples per pixel at most; 0: as many as the image needs.
    bool page{true};                   ///< False: the interface starts hidden; with `shot`, there is no window at all.
    double seconds{0};                 ///< Leave after that long; 0: when the window closes.
};

/// Runs until the window closes. Returns the status of the program.
int run(const Options& options);

}  // namespace fractal::app

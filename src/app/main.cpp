#include "Host.hpp"

#include <webfront/frontend/CEF.hpp>

#include <charconv>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view usage = R"(FractalExplorer: explore the fractals of the plane and of space.

  fractal-explorer [options]

  --open <fractal>[/<place>]   start on a fractal, for instance mandelbrot/seahorse or mandelbox
  --size <width>x<height>      size of the window (1440x900)
  --device <name>              use the Vulkan device whose name contains this
  --shot <file.png>            write the window as a PNG once the image is complete, then leave
  --samples <n>                samples per pixel, at most
  --no-ui                      show the fractal alone
  --seconds <n>                leave after that long
  --ui <folder>                serve the page from this folder (development)
  --version, --help
)";

fractal::app::Options parse(int argc, char** argv) {
    fractal::app::Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        const auto value = [&]() -> std::string {
            if (++i >= argc) throw std::invalid_argument(std::string(argument) + " needs a value");
            return argv[i];
        };
        if (argument == "--open") {
            options.open = value();
        } else if (argument == "--size") {
            const auto text = value();
            const char* end = text.data() + text.size();
            const auto first = std::from_chars(text.data(), end, options.width);
            if (first.ec != std::errc{} || first.ptr == end || *first.ptr != 'x') throw std::invalid_argument("--size is written 1440x900");
            const auto second = std::from_chars(first.ptr + 1, end, options.height);
            if (second.ec != std::errc{} || second.ptr != end || options.width < 64 || options.height < 64 || options.width > 16384 || options.height > 16384)
                throw std::invalid_argument("--size is written 1440x900");
        } else if (argument == "--device") {
            options.device = value();
        } else if (argument == "--shot") {
            options.shot = value();
        } else if (argument == "--samples") {
            options.samples = std::stoi(value());
        } else if (argument == "--no-ui") {
            options.page = false;
        } else if (argument == "--seconds") {
            options.seconds = std::stod(value());
        } else if (argument == "--ui") {
            options.ui = value();
        } else {
            throw std::invalid_argument("unknown option " + std::string(argument));
        }
    }
    return options;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        webfront::cef::initialize();  // first: the browser's subprocesses are this program started again
        for (int i = 1; i < argc; ++i) {
            const std::string_view argument = argv[i];
            if (argument == "--help" || argument == "-h") {
                std::cout << usage;
                return 0;
            }
            if (argument == "--version") {
                std::cout << "FractalExplorer " FRACTAL_VERSION "\n";
                return 0;
            }
        }
        return fractal::app::run(parse(argc, argv));
    } catch (const webfront::cef::CEFSubprocessExit& exit) {
        return exit.exit_code();
    } catch (const std::invalid_argument& error) {
        std::cerr << "FractalExplorer: " << error.what() << "\n\n" << usage;
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "FractalExplorer: " << error.what() << '\n';
        return 1;
    }
}

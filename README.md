# FractalExplorer

[![CI](https://github.com/james-smith-not-an-ia/fractal-explorer/actions/workflows/ci.yml/badge.svg)](https://github.com/james-smith-not-an-ia/fractal-explorer/actions/workflows/ci.yml)

Explore the fractals of the plane and of space, computed by Vulkan as you move, under an interface of glass.

![The Mandelbulb, with the panels of the interface over it](docs/images/mandelbulb.jpg)
![The seahorse valley of the Mandelbrot set, blurred under the panels](docs/images/seahorse.jpg)
![Six other fractals](docs/images/gallery.jpg)

- **Twelve fractals.** In the plane: Mandelbrot, Julia, Burning Ship, Tricorn, Phoenix, Newton. In space: Mandelbulb,
  Mandelbox, quaternion Julia, Menger sponge, Sierpiński tetrahedron, kaleidoscopic IFS. Every parameter is a live control.
- **Deep zooms.** The Mandelbrot set and the quadratic Julia sets go down to a magnification of 10²⁷.
- **Real glass.** The panels blur and bend the moving fractal behind them. They are drawn by the engine, in the frame of the
  fractal, from an interface written in plain HTML, CSS and JavaScript.
- **One native window, and the web engine of your system.** The interface is
  [WebFront](https://github.com/BareNative/WebFront)'s: a transparent page that WebKitGTK draws over the fractal, in a GTK
  window. No browser is downloaded, shipped or opened.
- **C++23 modules throughout**, `import std;` included, compiled through
  [cppmcache](https://github.com/ambroise-leclerc/cppmcache).

## Build

FractalExplorer runs on Linux, under Wayland or X11, with any Vulkan 1.1 driver. You need:

- GCC 16.1 or later, CMake 4.2 or later, Ninja;
- `glslc`, the headers of Vulkan, and WebKitGTK 6, which draws the interface. On Ubuntu 24.04 or later and Debian 13 or later:

```sh
sudo apt install ninja-build glslc libvulkan-dev pkg-config libwebkitgtk-6.0-dev
```

```sh
cmake -S . -B build -G Ninja
cmake --build build
build/bin/fractal-explorer
```

The first configuration downloads the sources of WebFront and its own dependencies, and cppmcache. Set `CPM_SOURCE_CACHE` to a
folder to keep them between builds. When WebKitGTK is missing, the configuration stops and says what to install.

| Option of CMake | |
|---|---|
| `-DFRACTAL_BUILD_APP=OFF` | the mathematical core and its tests only: no Vulkan, no WebFront |
| `-DFRACTAL_ENABLE_CACHE=OFF` | compile without cppmcache |
| `-DFRACTAL_NATIVE_ARCH=ON` | optimise the CPU side for this machine |
| `-DCPM_WebFront_SOURCE=<path>` | use a local checkout of WebFront |

## Use

| | |
|---|---|
| Drag | move the plane, turn a solid |
| Right drag, or Shift and drag | move the camera of a solid |
| Wheel | zoom about the pointer; with Ctrl, four times finer |
| Arrows, `+`, `-` | move or turn, zoom |
| Page Up, Page Down | previous or next fractal |
| `R` | the whole view |
| `S` | save a PNG, without the interface, in `Pictures/FractalExplorer` |
| `H` | hide the interface |
| `F` or F11 | full screen |

A slider is caught anywhere on its row. Shift makes it ten times finer and a double click gives its first value back. The
coordinates at the lower left can be typed. The interface is in English and in French.

`fractal-explorer --help` lists the options of the command line. This writes a picture and leaves, without a window nor a
display:

```sh
fractal-explorer --open mandelbrot/abyss --no-ui --size 3840x2160 --shot abyss.png
```

## How it is fast

**Each frame has a budget.** While something moves, the engine draws a draft whose size follows what the device affords. At
rest it draws the full image in bands of rows, then adds samples until it is smooth. A gesture never waits for an image.

**Each depth has its arithmetic.** Floats draw the whole set. Below a half height of 10⁻³ the refined image is iterated in
doubles, where the device has them. Below 2·10⁻¹³, pixels are iterated as offsets from one reference orbit, computed on the CPU
with 31 digits. Tables of linear steps then skip most of the iterations: at 10²⁴, about 2,900 turns of the loop per pixel
instead of 12,500, measured on the *Abyss* view. Drafts use the same method in floats.

**Each fractal has its pipeline.** The choices are specialization constants, so the inner loops hold no branch for another
fractal. The interior of the Mandelbrot set is recognised by its equation, and other interiors by the cycle they fall into.

**Solids are sphere traced** to the size of a pixel, with soft shadows, ambient occlusion and depth of field accumulated over
the samples.

**Images stay on the graphics card.** The engine hands each one to the window as a DMA-BUF, without a copy, once the window has
proved that it reads one right. Otherwise the processor copies them, and the program says why when it starts.

**Gestures skip the page.** An input that starts outside the panels goes straight to the engine. A slider sends its newest value
only, and never leaves a queue behind it.

## Layout

| | |
|---|---|
| `src/core` | the module `fractal`: double-double numbers, orbits, catalogue, palettes, scene. No dependency; tested |
| `src/engine` | the module `fractal.engine`: the Vulkan renderer, and the thread that decides what each frame is made of |
| `src/app` | the window and its page, with WebFront. Compiled without modules; `Backend.hpp` is its only view of the engine |
| `shaders` | `plane.comp`, `solid.comp`, and the blur and composition of the glass |
| `ui` | the interface, embedded in the program |

To work on the interface without compiling, start the program with `--ui ui`: it serves the page from that folder.

## Tests

```sh
ctest --test-dir build --output-on-failure
```

They cover the core. Among others, they compare the perturbation and its linear steps, pixel by pixel, with a direct iteration
in double-double.

## Limits

- The engine has been run on Mesa's software driver only, with the Khronos validation layers silent. Reports from graphics cards
  are welcome.
- The window is implemented for Linux only. WebFront has the equivalent for WKWebView on macOS and WebView2 on Windows; the
  engine and the host are still to be adapted to them.
- Perturbation covers z² + c. The other fractals of the plane stop where doubles do, near 10¹³.

## Licence

MIT. See `THIRD_PARTY.md` for what the program uses.

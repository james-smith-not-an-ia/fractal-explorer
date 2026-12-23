# Third-party software

FractalExplorer is under the MIT licence (`LICENSE`). It uses the following, none of which is modified:

| Software | Licence | How it is used |
|---|---|---|
| [WebFront](https://github.com/BareNative/WebFront) | Apache-2.0 or CeCILL-B | Linked: the interface, its server and its bridge to C++ |
| [Chromium Embedded Framework](https://bitbucket.org/chromiumembedded/cef) | BSD-3-Clause, and those of Chromium | Shipped next to the program: paints the interface |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) | Apache-2.0 or MIT | Compiled against; the loader is the system's |
| libX11 | MIT | Linked: the window |
| [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) | MIT | `cmake/CPM.cmake`: fetches the dependencies |
| [cppmcache](https://github.com/ambroise-leclerc/cppmcache) | GPL-3.0-or-later | A build tool, downloaded when configuring; no part of it is in the program |

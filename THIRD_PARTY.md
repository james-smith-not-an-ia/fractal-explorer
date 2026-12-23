# Third-party software

FractalExplorer is under the MIT licence (`LICENSE`). It uses the following, none of which is modified:

| Software | Licence | How it is used |
|---|---|---|
| [WebFront](https://github.com/BareNative/WebFront) | Apache-2.0 or CeCILL-B | Linked: the interface, its server and its bridge to C++ |
| [WebKitGTK](https://webkitgtk.org) 6 and [GTK](https://www.gtk.org) 4 | LGPL-2.1-or-later, and BSD for parts of WebKit | The system's, loaded when the program starts: the window and the drawing of the interface |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) | Apache-2.0 or MIT | Compiled against; the loader is the system's |
| [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) | MIT | `cmake/CPM.cmake`: fetches the dependencies |
| [cppmcache](https://github.com/ambroise-leclerc/cppmcache) | GPL-3.0-or-later | A build tool, downloaded when configuring; no part of it is in the program |

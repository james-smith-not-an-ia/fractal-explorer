#include "Window.hpp"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <map>

namespace fractal::app {

// Inside this namespace Window and Cursor are the application's; Xlib's are written ::Window and ::Cursor.
namespace {

Modifiers modifiersOf(unsigned state) {
    return {.shift = (state & ShiftMask) != 0, .control = (state & ControlMask) != 0, .alt = (state & Mod1Mask) != 0, .meta = (state & Mod4Mask) != 0,
            .altGraph = (state & Mod5Mask) != 0};
}

/// The Windows virtual key code of a key, 0 for one that has none here.
int virtualKey(KeySym symbol) {
    if (symbol >= XK_a && symbol <= XK_z) return static_cast<int>(symbol - XK_a) + 'A';
    if (symbol >= XK_A && symbol <= XK_Z) return static_cast<int>(symbol);
    if (symbol >= XK_0 && symbol <= XK_9) return static_cast<int>(symbol);
    if (symbol >= XK_KP_0 && symbol <= XK_KP_9) return static_cast<int>(symbol - XK_KP_0) + 0x60;
    if (symbol >= XK_F1 && symbol <= XK_F12) return static_cast<int>(symbol - XK_F1) + 0x70;
    switch (symbol) {
        case XK_BackSpace: return 0x08;
        case XK_Tab:
        case XK_ISO_Left_Tab: return 0x09;
        case XK_Return:
        case XK_KP_Enter: return 0x0d;
        case XK_Shift_L:
        case XK_Shift_R: return 0x10;
        case XK_Control_L:
        case XK_Control_R: return 0x11;
        case XK_Alt_L:
        case XK_Alt_R: return 0x12;
        case XK_Escape: return 0x1b;
        case XK_space: return 0x20;
        case XK_Page_Up: return 0x21;
        case XK_Page_Down: return 0x22;
        case XK_End: return 0x23;
        case XK_Home: return 0x24;
        case XK_Left: return 0x25;
        case XK_Up: return 0x26;
        case XK_Right: return 0x27;
        case XK_Down: return 0x28;
        case XK_Insert: return 0x2d;
        case XK_Delete: return 0x2e;
        case XK_KP_Multiply: return 0x6a;
        case XK_KP_Add: return 0x6b;
        case XK_KP_Subtract: return 0x6d;
        case XK_KP_Decimal: return 0x6e;
        case XK_KP_Divide: return 0x6f;
        case XK_semicolon: return 0xba;
        case XK_equal:
        case XK_plus: return 0xbb;
        case XK_comma: return 0xbc;
        case XK_minus: return 0xbd;
        case XK_period: return 0xbe;
        case XK_slash: return 0xbf;
        default: return 0;
    }
}

/// The first character of a UTF-8 text.
char32_t firstCharacter(const char* text, int length) {
    if (length <= 0) return 0;
    const auto byte = [&](int i) { return static_cast<char32_t>(static_cast<unsigned char>(text[i])); };
    const char32_t lead = byte(0);
    if (lead < 0x80) return lead;
    if (lead < 0xe0 && length >= 2) return ((lead & 0x1fU) << 6U) | (byte(1) & 0x3fU);
    if (lead < 0xf0 && length >= 3) return ((lead & 0x0fU) << 12U) | ((byte(1) & 0x3fU) << 6U) | (byte(2) & 0x3fU);
    if (length >= 4) return ((lead & 0x07U) << 18U) | ((byte(1) & 0x3fU) << 12U) | ((byte(2) & 0x3fU) << 6U) | (byte(3) & 0x3fU);
    return 0;
}

class X11Window final : public Window {
   public:
    bool open(std::uint32_t width, std::uint32_t height, const std::string& title, std::string& why) {
        display = XOpenDisplay(nullptr);
        rendering = XOpenDisplay(nullptr);
        if (display == nullptr || rendering == nullptr) {
            why = "no X11 display (is DISPLAY set? on Wayland, XWayland provides one)";
            return false;
        }
        if (pipe2(wakeup.data(), O_CLOEXEC | O_NONBLOCK) != 0) {
            why = "no pipe";
            return false;
        }
        const auto root = DefaultRootWindow(display);
        const auto screenWidth = static_cast<std::uint32_t>(DisplayWidth(display, DefaultScreen(display)));
        const auto screenHeight = static_cast<std::uint32_t>(DisplayHeight(display, DefaultScreen(display)));
        width = std::min(width, screenWidth);
        height = std::min(height, screenHeight);
        window = XCreateSimpleWindow(display, root, 0, 0, width, height, 0, 0, BlackPixel(display, DefaultScreen(display)));
        // The engine paints the whole window: the server is not to clear it at each new size.
        XSetWindowBackgroundPixmap(display, window, None);
        XSelectInput(display, window,
                     KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | LeaveWindowMask | FocusChangeMask | StructureNotifyMask |
                         VisibilityChangeMask);
        closing = XInternAtom(display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(display, window, &closing, 1);
        XStoreName(display, window, title.c_str());
        XChangeProperty(display, window, XInternAtom(display, "_NET_WM_NAME", False), XInternAtom(display, "UTF8_STRING", False), 8, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(title.data()), static_cast<int>(title.size()));
        std::string name = "fractal-explorer", group = "FractalExplorer";
        XClassHint hint{name.data(), group.data()};
        XSetClassHint(display, window, &hint);
        XSizeHints sizes{};
        sizes.flags = PMinSize;
        sizes.min_width = 640;
        sizes.min_height = 420;
        XSetWMNormalHints(display, window, &sizes);
        input = XOpenIM(display, nullptr, nullptr, nullptr);
        if (input != nullptr)
            context = XCreateIC(input, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, window, XNFocusWindow, window, nullptr);
        XMapWindow(display, window);
        XFlush(display);
        currentWidth = width;
        currentHeight = height;
        return true;
    }

    ~X11Window() override {
        if (display != nullptr) {
            if (context != nullptr) XDestroyIC(context);
            if (input != nullptr) XCloseIM(input);
            for (const auto& [shape, made] : cursors) XFreeCursor(display, made);
            if (window != 0) XDestroyWindow(display, window);
            XCloseDisplay(display);
        }
        if (rendering != nullptr) XCloseDisplay(rendering);
        for (const int end : wakeup)
            if (end >= 0) ::close(end);
    }

    void* renderingDisplay() const override { return rendering; }
    unsigned long handle() const override { return window; }

    double scale() const override {
        if (const char* asked = std::getenv("FRACTAL_SCALE"); asked != nullptr) {
            const double value = std::atof(asked);
            if (value >= 0.5 && value <= 4.0) return value;
        }
        const char* resources = XResourceManagerString(display);
        if (resources == nullptr) return 1.0;
        const char* found = std::strstr(resources, "Xft.dpi:");
        if (found == nullptr) return 1.0;
        const double ratio = std::atof(found + 8) / 96.0;
        return ratio >= 1.0 && ratio <= 4.0 ? ratio : 1.0;
    }

    std::vector<Event> poll() override {
        std::vector<Event> events;
        while (XPending(display) > 0) {
            XEvent event;
            XNextEvent(display, &event);
            // Dead keys and input methods take their events first.
            if (XFilterEvent(&event, None) == True) continue;
            translate(event, events);
        }
        return events;
    }

    void wait(int milliseconds) override {
        if (XPending(display) > 0) return;
        std::array<pollfd, 2> sources{{{ConnectionNumber(display), POLLIN, 0}, {wakeup[0], POLLIN, 0}}};
        ::poll(sources.data(), sources.size(), std::max(milliseconds, 0));
        std::array<char, 64> drained{};
        while (::read(wakeup[0], drained.data(), drained.size()) > 0) {}
    }

    void wake() override {
        const char one = 1;
        // A full pipe wakes as well.
        [[maybe_unused]] const auto written = ::write(wakeup[1], &one, 1);
    }

    void cursor(Cursor shape) override {
        if (shape == shown) return;
        shown = shape;
        auto found = cursors.find(shape);
        if (found == cursors.end()) {
            unsigned glyph = XC_left_ptr;
            switch (shape) {
                case Cursor::arrow: break;
                case Cursor::hand: glyph = XC_hand2; break;
                case Cursor::text: glyph = XC_xterm; break;
                case Cursor::grab: glyph = XC_crosshair; break;
                case Cursor::grabbing: glyph = XC_fleur; break;
                case Cursor::resize: glyph = XC_sb_h_double_arrow; break;
                case Cursor::wait: glyph = XC_watch; break;
                case Cursor::forbidden: glyph = XC_X_cursor; break;
            }
            found = cursors.emplace(shape, XCreateFontCursor(display, glyph)).first;
        }
        XDefineCursor(display, window, found->second);
        XFlush(display);
    }

    void toggleFullScreen() override {
        XEvent event{};
        event.xclient.type = ClientMessage;
        event.xclient.window = window;
        event.xclient.message_type = XInternAtom(display, "_NET_WM_STATE", False);
        event.xclient.format = 32;
        event.xclient.data.l[0] = 2;  // toggle
        event.xclient.data.l[1] = static_cast<long>(XInternAtom(display, "_NET_WM_STATE_FULLSCREEN", False));
        event.xclient.data.l[3] = 1;
        XSendEvent(display, DefaultRootWindow(display), False, SubstructureNotifyMask | SubstructureRedirectMask, &event);
        XFlush(display);
    }

   private:
    void translate(XEvent& event, std::vector<Event>& events) {
        switch (event.type) {
            case MotionNotify: {
                const MouseMove move{static_cast<double>(event.xmotion.x), static_cast<double>(event.xmotion.y), modifiersOf(event.xmotion.state)};
                if (!events.empty() && std::holds_alternative<MouseMove>(events.back()))
                    events.back() = move;
                else
                    events.emplace_back(move);
                break;
            }
            case ButtonPress:
            case ButtonRelease: {
                const auto& button = event.xbutton;
                const double x = button.x, y = button.y;
                const auto keys = modifiersOf(button.state);
                if (button.button >= 4 && button.button <= 7) {
                    if (event.type == ButtonRelease) break;
                    MouseWheel wheel{.x = x, .y = y, .keys = keys};
                    if (button.button == 4) wheel.steps = 1;
                    if (button.button == 5) wheel.steps = -1;
                    if (button.button == 6) wheel.sideSteps = 1;
                    if (button.button == 7) wheel.sideSteps = -1;
                    if (!events.empty())
                        if (auto* last = std::get_if<MouseWheel>(&events.back()); last != nullptr) {
                            wheel.steps += last->steps;
                            wheel.sideSteps += last->sideSteps;
                            events.pop_back();
                        }
                    events.emplace_back(wheel);
                } else if (button.button <= 3) {
                    events.emplace_back(MouseButton{x, y, static_cast<int>(button.button), event.type == ButtonPress, keys});
                }
                break;
            }
            case LeaveNotify:
                if (event.xcrossing.mode == NotifyNormal) events.emplace_back(MouseLeave{});
                break;
            case KeyPress:
            case KeyRelease: {
                const bool down = event.type == KeyPress;
                if (!down && XPending(display) > 0) {
                    // An automatic repeat is a release and a press at the same instant: only the press is told.
                    XEvent next;
                    XPeekEvent(display, &next);
                    if (next.type == KeyPress && next.xkey.time == event.xkey.time && next.xkey.keycode == event.xkey.keycode) break;
                }
                Key key{.down = down, .nativeCode = static_cast<int>(event.xkey.keycode), .keys = modifiersOf(event.xkey.state)};
                KeySym symbol = NoSymbol;
                std::array<char, 32> text{};
                if (down) {
                    int length = 0;
                    if (context != nullptr) {
                        Status status = 0;
                        length = Xutf8LookupString(context, &event.xkey, text.data(), static_cast<int>(text.size()) - 1, &symbol, &status);
                        if (status == XBufferOverflow) length = 0;
                    } else {
                        length = XLookupString(&event.xkey, text.data(), static_cast<int>(text.size()) - 1, &symbol, nullptr);
                    }
                    key.character = firstCharacter(text.data(), length);
                    if (key.character < 0x20 && key.character != '\r') key.character = 0;
                    if (key.character == 0x7f) key.character = 0;
                }
                // The key itself, whatever Shift makes of it: a digit's key on a French keyboard types a sign.
                const KeySym plain = XLookupKeysym(&event.xkey, 0);
                key.code = virtualKey(plain);
                if (key.code == 0) key.code = virtualKey(symbol);
                if (key.code == 0) key.code = virtualKey(XLookupKeysym(&event.xkey, 1));
                events.emplace_back(key);
                break;
            }
            case FocusIn:
            case FocusOut:
                if (event.xfocus.mode == NotifyGrab || event.xfocus.mode == NotifyUngrab) break;
                if (context != nullptr) event.type == FocusIn ? XSetICFocus(context) : XUnsetICFocus(context);
                events.emplace_back(Focus{event.type == FocusIn});
                break;
            case ConfigureNotify: {
                const auto width = static_cast<std::uint32_t>(std::max(event.xconfigure.width, 1));
                const auto height = static_cast<std::uint32_t>(std::max(event.xconfigure.height, 1));
                if (width == currentWidth && height == currentHeight) break;
                currentWidth = width;
                currentHeight = height;
                if (!events.empty() && std::holds_alternative<Resize>(events.back())) events.pop_back();
                events.emplace_back(Resize{width, height});
                break;
            }
            case UnmapNotify: events.emplace_back(Visibility{false}); break;
            case MapNotify: events.emplace_back(Visibility{true}); break;
            case MappingNotify: XRefreshKeyboardMapping(&event.xmapping); break;
            case ClientMessage:
                if (static_cast<Atom>(event.xclient.data.l[0]) == closing) events.emplace_back(Close{});
                break;
            default: break;
        }
    }

    ::Display* display{nullptr};
    ::Display* rendering{nullptr};
    ::Window window{0};
    Atom closing{0};
    XIM input{nullptr};
    XIC context{nullptr};
    std::array<int, 2> wakeup{-1, -1};
    std::map<Cursor, ::Cursor> cursors;
    Cursor shown{Cursor::wait};
    std::uint32_t currentWidth{0}, currentHeight{0};
};

}  // namespace

std::unique_ptr<Window> Window::open(std::uint32_t width, std::uint32_t height, const std::string& title, std::string& why) {
    XInitThreads();
    std::setlocale(LC_CTYPE, "");  // what input methods and Xutf8LookupString read
    XSetLocaleModifiers("");
    auto made = std::make_unique<X11Window>();
    if (!made->open(width, height, title, why)) return nullptr;
    return made;
}

}  // namespace fractal::app

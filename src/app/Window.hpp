#pragma once
// The native window, an Xlib one: the engine presents into it, and its events are told in neutral terms.
#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace fractal::app {

struct Modifiers {
    bool shift{false}, control{false}, alt{false}, meta{false}, altGraph{false};
};
struct MouseMove {
    double x{0}, y{0};
    Modifiers keys{};
};
struct MouseButton {
    double x{0}, y{0};
    int button{1};  ///< 1 primary, 2 middle, 3 secondary.
    bool down{false};
    Modifiers keys{};
};
struct MouseWheel {
    double x{0}, y{0};
    double steps{0}, sideSteps{0};  ///< Positive upwards and to the left, as a wheel turned away from the user.
    Modifiers keys{};
};
struct MouseLeave {};
struct Key {
    bool down{true};
    int code{0};        ///< The Windows virtual key code, which browsers derive `key` and `code` from.
    int nativeCode{0};
    char32_t character{0};
    Modifiers keys{};
};
struct Focus {
    bool gained{false};
};
struct Resize {
    std::uint32_t width{0}, height{0};
};
struct Visibility {
    bool visible{true};
};
struct Close {};
using Event = std::variant<MouseMove, MouseButton, MouseWheel, MouseLeave, Key, Focus, Resize, Visibility, Close>;

enum class Cursor : std::uint8_t { arrow, hand, text, grab, grabbing, resize, wait, forbidden };

class Window {
   public:
    /// Null, with `why`, when there is no display.
    [[nodiscard]] static std::unique_ptr<Window> open(std::uint32_t width, std::uint32_t height, const std::string& title, std::string& why);
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    virtual ~Window() = default;

    /// A connection of its own for the engine's thread, and the window's identifier.
    [[nodiscard]] virtual void* renderingDisplay() const = 0;
    [[nodiscard]] virtual unsigned long handle() const = 0;
    /// Pixels per CSS pixel, from the desktop's settings.
    [[nodiscard]] virtual double scale() const = 0;

    /// What happened since the last call; moves that follow one another are told as the last of them.
    [[nodiscard]] virtual std::vector<Event> poll() = 0;
    /// Waits for an event, a wake() or the end of `milliseconds`.
    virtual void wait(int milliseconds) = 0;
    /// From any thread.
    virtual void wake() = 0;

    virtual void cursor(Cursor shape) = 0;
    virtual void toggleFullScreen() = 0;

   protected:
    Window() = default;
};

}  // namespace fractal::app

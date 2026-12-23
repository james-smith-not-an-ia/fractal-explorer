#pragma once
// What the window and the interface see of the engine: ordinary C++, without a module. The unit that includes WebFront is
// compiled apart from the modules, and this header is the only bridge.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fractal::app {

/// An image of the page, in a texture of the engine. It stays alive until the next one is asked for.
struct PageFrame {
    std::uint64_t texture{0};
    std::uint32_t width{0}, height{0};
    std::uint64_t number{0};
};

class Backend {
   public:
    Backend() = default;
    Backend(const Backend&) = delete;
    Backend& operator=(const Backend&) = delete;
    virtual ~Backend() = default;

    [[nodiscard]] static std::unique_ptr<Backend> create();

    /// Empty when the engine runs, else why it cannot. `display` and `window` are Xlib's.
    [[nodiscard]] virtual std::string start(void* display, unsigned long window, const std::string& device, std::function<PageFrame()> page) = 0;
    virtual void stop() = 0;
    virtual void wake() = 0;
    virtual void resize(std::uint32_t width, std::uint32_t height, double ratio) = 0;

    // Gestures over the scene, in pixels of the window.
    virtual void pointerDown(double x, double y, int button) = 0;
    virtual void pointerMove(double x, double y) = 0;
    virtual void pointerUp() = 0;
    virtual void wheel(double x, double y, double amount) = 0;

    // Commands of the page. False: no such thing.
    virtual bool select(const std::string& kind) = 0;
    virtual bool set(const std::string& key, double value) = 0;
    virtual bool palette(const std::string& id) = 0;
    virtual bool preset(const std::string& id) = 0;
    virtual bool go(const std::string& x, const std::string& y, double magnification) = 0;
    virtual void nudge(double right, double up, double steps) = 0;
    /// Glass panels, eight numbers each: x, y, width, height, radius, blur, tint, opacity; in CSS pixels.
    virtual void panels(const std::vector<float>& list) = 0;

    // What the page shows, as JSON.
    [[nodiscard]] virtual std::string catalog() = 0;
    [[nodiscard]] virtual std::string state() = 0;
    [[nodiscard]] virtual std::string status() = 0;

    /// How many samples the refined image is made of, at most. 0: as many as it needs.
    virtual void samples(int most) = 0;
    [[nodiscard]] virtual bool settled() = 0;
    /// Empty once the picture is written, else why it is not.
    [[nodiscard]] virtual std::string savePicture(const std::string& path, bool withPage) = 0;

    // The page's textures, from the thread of the interface. An empty text is a success.
    [[nodiscard]] virtual std::string createTexture(std::uint32_t width, std::uint32_t height, std::uint64_t& texture) = 0;
    [[nodiscard]] virtual std::string upload(std::uint64_t texture, const std::uint8_t* bgra, std::size_t stride, std::uint32_t width, std::uint32_t height) = 0;
    virtual void destroyTexture(std::uint64_t texture) = 0;
};

}  // namespace fractal::app

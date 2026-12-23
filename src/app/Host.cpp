// The only unit that includes WebFront. It is compiled without modules and sees the engine through Backend.hpp.
//
// The window is a GTK 4 one, on Wayland as on X11, and the page is drawn in it by WebKitGTK, the web engine of the system. The
// page is transparent and lies over the image of the engine, which draws the glass of its panels: the page only says where
// they are. A gesture that starts over a panel is the page's; the rest goes straight to the engine, without waiting for a script.
#include "Host.hpp"

#include <webfront/components/graphics/ImageSink.hpp>
#include <webfront/components/graphics/NativeInput.hpp>
#include <webfront/components/graphics/Session.hpp>
#include <webfront/frontend/WebKitGTKSurface.hpp>
#include <webfront/system/DefaultFS.hpp>
#include <webfront/WebFront.hpp>

#include "Backend.hpp"
#include "ExplorerUI.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace fractal::app {

namespace {

namespace graphics = webfront::graphics;
namespace gtk = webfront::frontend::gtksurface;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

/// The window is this program's, and its page is mounted by the session below: WebFront serves it and opens nothing.
struct ServerOnly {
    static constexpr webfront::frontend::Action action = webfront::frontend::Action::keepServerRunning;
    static void initialize() {}
    static void open(std::string_view, std::string_view) {}
    static void launch(std::string_view, std::string_view, std::string_view) {}
};
using App = webfront::BasicWF<webfront::NetProvider, webfront::fs::DocumentRootFirstFSWith<ExplorerUI>, webfront::http::DefaultBuffersPolicy, ServerOnly>;

std::atomic<bool> interrupted{false};

/// A name nobody has yet, in the user's pictures.
std::filesystem::path pictureName() {
    std::filesystem::path folder = std::filesystem::temp_directory_path();
    if (const char* pictures = std::getenv("XDG_PICTURES_DIR"); pictures != nullptr && *pictures != '\0')
        folder = pictures;
    else if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
        folder = std::filesystem::path{home} / "Pictures";
    folder /= "FractalExplorer";
    std::filesystem::create_directories(folder);
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char stamp[32]{};
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
    auto path = folder / (std::string("fractal-") + stamp + ".png");
    for (int i = 2; std::filesystem::exists(path); ++i) path = folder / (std::string("fractal-") + stamp + "-" + std::to_string(i) + ".png");
    return path;
}

/// Shares the gestures between the page and the engine. On the interface thread, but for nothing.
class Gestures {
   public:
    explicit Gestures(Backend& engine) : backend(engine), router(queue) {}
    Gestures(const Gestures&) = delete;
    Gestures& operator=(const Gestures&) = delete;

    void follow(const graphics::Session& shown) { session = &shown; }

    /// The page's panels, eight numbers each: what starts over one of them is the page's.
    void panels(std::vector<float> list) {
        rectangles = std::move(list);
        told = 0;
        static_cast<void>(synchronize());
    }

    /// Before each event: the router learns what became of the surface. The panels are told again after a change of its size,
    /// until the page has measured them for the new one: meanwhile a gesture over the scene still reaches the engine.
    std::vector<graphics::ContactId> synchronize() {
        std::vector<graphics::ContactId> cancelled;
        if (session == nullptr) return cancelled;
        cancelled = router.view(session->view());
        const auto surface = session->surface().snapshot();
        if (surface.generation == 0 || !surface.geometry) {
            if (router.generation() != 0) std::ranges::copy(router.release(graphics::ReleaseCause::surfaceLost), std::back_inserter(cancelled));
            return cancelled;
        }
        router.surface(surface.generation, *surface.geometry);
        if (router.epoch() == told || rectangles.empty()) return cancelled;
        told = router.epoch();
        graphics::RegionSet set;
        set.view = session->view();
        set.generation = router.generation();
        set.epoch = router.epoch();
        set.document = 1;
        set.sequence = ++sequence;
        set.viewportWidth = surface.geometry->bounds.width;
        set.viewportHeight = surface.geometry->bounds.height;
        for (std::size_t i = 0; i + 8 <= rectangles.size(); i += 8)
            if (rectangles[i + 7] > 0.05F) set.regions.push_back({.x = rectangles[i], .y = rectangles[i + 1], .width = rectangles[i + 2], .height = rectangles[i + 3]});
        static_cast<void>(router.publish(set));
        return cancelled;
    }

    [[nodiscard]] graphics::RoutedInput routed() {
        return {.router = &router, .synchronize = [this] { return synchronize(); }};
    }

   private:
    void hand() {
        for (const auto& input : queue->drain()) std::visit([this](const auto& one) { take(one); }, input);
    }
    void take(const graphics::ScenePointer& pointer) {
        using enum graphics::PointerPhase;
        const auto& [event, at] = pointer;
        const bool holds = holder == event.contact;
        switch (event.phase) {
            case began:
                if (holder) break;  // a second finger moves nothing by itself
                holder = event.contact;
                backend.pointerDown(at.pixelX, at.pixelY, (event.buttons & 1U) != 0 && (event.modifiers & graphics::modifier::shift) == 0 ? 1 : 3);
                break;
            case moved:
                if (holds) backend.pointerMove(at.pixelX, at.pixelY);
                break;
            case ended:
            case cancelled:
                if (!holds) break;
                holder.reset();
                backend.pointerUp();
                break;
            case hover:
                backend.pointerMove(at.pixelX, at.pixelY);
                break;
            case left: break;
        }
    }
    void take(const graphics::SceneWheel& wheel) {
        constexpr double notch = 48.0;  // logical units of a step of the wheel, as GTK's are told
        if (wheel.event.deltaY != 0.0)
            backend.wheel(wheel.at.pixelX, wheel.at.pixelY, -wheel.event.deltaY / notch * ((wheel.event.modifiers & graphics::modifier::control) != 0 ? 0.25 : 1.0));
    }
    void take(const graphics::SceneGesture& gesture) {
        // A pinch zooms by what it says: a step of the wheel multiplies by e to the 0.28.
        if (gesture.event.kind == graphics::GestureKind::magnify && gesture.event.delta > -0.9 && gesture.event.delta != 0.0)
            backend.wheel(gesture.at.pixelX, gesture.at.pixelY, std::log1p(gesture.event.delta) / 0.28);
    }

    Backend& backend;
    std::shared_ptr<graphics::SceneInputQueue> queue = std::make_shared<graphics::SceneInputQueue>(256, [this] { hand(); });
    graphics::InputRouter router;
    const graphics::Session* session{nullptr};
    std::vector<float> rectangles;
    std::uint64_t told{0}, sequence{0};
    std::optional<graphics::ContactId> holder;  ///< Of the drag in progress.
};

/// The session, once the page is mounted: the commands of the page run on the bridge's thread.
class Shown {
   public:
    void set(std::shared_ptr<graphics::Session> now) {
        const std::scoped_lock lock{mutex};
        session = std::move(now);
    }
    [[nodiscard]] std::shared_ptr<graphics::Session> get() const {
        const std::scoped_lock lock{mutex};
        return session;
    }

   private:
    mutable std::mutex mutex;
    std::shared_ptr<graphics::Session> session;
};

webfront::ResultTask<void> toggleFullScreen(webfront::frontend::UIExecutor loop, std::weak_ptr<gtk::Window> target) {
    co_await loop.schedule();
    if (const auto window = target.lock()) window->setFullscreen(!window->isFullscreen());
}

/// The commands of the page. They run on the bridge's thread; the engine takes them from any.
void install(App& app, Backend& backend, Gestures& gestures, const Shown& shown, const std::shared_ptr<gtk::Window>& window, std::atomic<bool>& ready) {
    app.cppFunction("fx.ready", [&ready] { ready = true; });
    app.cppFunction("fx.catalog", [&backend] { return backend.catalog(); });
    app.cppFunction("fx.state", [&backend] { return backend.state(); });
    app.cppFunction("fx.status", [&backend] { return backend.status(); });
    app.cppFunction("fx.select", [&backend](std::string kind) { return backend.select(kind); });
    app.cppFunction("fx.set", [&backend](std::string key, double value) { return backend.set(key, value); });
    app.cppFunction("fx.palette", [&backend](std::string id) { return backend.palette(id); });
    app.cppFunction("fx.preset", [&backend](std::string id) { return backend.preset(id); });
    app.cppFunction("fx.go", [&backend](std::string x, std::string y, double magnification) { return backend.go(x, y, magnification); });
    app.cppFunction("fx.nudge", [&backend](double right, double up, double steps) { backend.nudge(right, up, steps); });
    app.cppFunction("fx.panels", [&](App::UI ui, std::vector<float> list) {
        const auto session = shown.get();
        if (!session) throw std::runtime_error("the page is not in the window yet");
        // Refused for any page but the one of the window.
        const auto allowed = session->defer(ui.viewGrant(), [&gestures, list] { gestures.panels(list); });
        if (!allowed) throw std::runtime_error(std::string(graphics::toString(allowed.error())));
        backend.panels(list);
    });
    app.cppFunction("fx.fullscreen", [loop = window->interfaceLoop().executor(), target = std::weak_ptr{window}](App::UI ui) -> webfront::ResultTask<void> {
        if (!ui.isEmbeddedView()) throw std::runtime_error("only the page of the window changes it");
        return toggleFullScreen(loop, target);
    });
    // Writes a file: for the page of this window only.
    app.cppFunction("fx.save", [&backend](App::UI ui) -> std::string {
        if (!ui.isEmbeddedView()) throw std::runtime_error("only the page of the window saves pictures");
        const auto path = pictureName();
        if (const auto why = backend.savePicture(path.string()); !why.empty()) throw std::runtime_error(why);
        return path.string();
    });
}

/// Starts on the fractal and the place asked for. False: no such thing.
bool open(Backend& backend, const std::string& place) {
    if (place.empty()) return true;
    const auto slash = place.find('/');
    if (backend.select(place.substr(0, slash)) && (slash == std::string::npos || backend.preset(place.substr(slash + 1)))) return true;
    std::cerr << "FractalExplorer: no such fractal or place: " << place << '\n';
    return false;
}

int complain(const std::string& why) {
    std::cerr << "FractalExplorer: " << why << '\n';
    return 1;
}

constexpr auto patience = 180s;  ///< For an image to be complete, before a picture of it.

/// Writes a picture of the fractal without any window, nor display.
int draw(const Options& options) {
    const auto backend = Backend::create();
    if (const auto why = backend->start(options.device, {}); !why.empty()) return complain("the engine cannot start: " + why);
    backend->samples(options.samples);
    if (!open(*backend, options.open)) return 2;
    backend->resize(options.width, options.height, 1.0);
    for (const auto limit = Clock::now() + patience; !backend->settled(); std::this_thread::sleep_for(20ms))
        if (interrupted || Clock::now() > limit) return complain("the image was not completed: " + backend->status());
    const auto why = backend->savePicture(options.shot.string());
    return why.empty() ? 0 : complain(why);
}

/// Lets the engine leave its images on the device if the window reads one of them right, whatever the drivers say they can do.
/// Returns why it does not.
std::string shareImages(gtk::Window& window, Backend& backend) {
    constexpr std::size_t attempts = 8;
    std::string why = "the device and the display have no format in common";
    std::vector<ImageFormat> formats;
    for (std::size_t i = 0; i == 0 || i < std::min(formats.size(), attempts); ++i) {
        ImageFormat tried;
        const auto valid = window.validateImport([&](const std::vector<graphics::DmabufFormat>& accepted) -> std::expected<gtk::Window::Probe, std::string> {
            if (i == 0) {
                std::vector<ImageFormat> known;
                for (const auto& format : accepted) known.push_back({format.fourcc, format.modifier});
                formats = backend.sharedFormats(known);
                if (formats.empty()) return std::unexpected(why);
            }
            tried = formats[i];
            SceneProbe probe;
            if (auto failed = backend.probe(tried, probe); !failed.empty()) return std::unexpected(std::move(failed));
            graphics::DmabufImage image{.width = probe.image.width, .height = probe.image.height, .fourcc = tried.fourcc, .modifier = tried.modifier};
            for (const auto& plane : probe.image.planes) image.planes.push_back({plane.descriptor, plane.offset, plane.stride});
            return gtk::Window::Probe{std::move(image), probe.colour, std::move(probe.released)};
        });
        if (valid) {
            backend.share(tried);
            return {};
        }
        why = valid.error();
    }
    return why;
}

/// Gives an image of the engine to the window, on the engine's thread. False when it has no use for one now.
bool show(const graphics::Surface& surface, const SceneImage& image, std::function<void()> released) {
    const auto lease = surface.borrow();
    if (!lease) return false;
    auto* sink = static_cast<graphics::ImageSink*>(lease->native());
    if (image.pixels != nullptr) return sink->presentCpu({image.width, image.height, image.stride, image.pixels}).has_value();
    graphics::DmabufImage shared{.width = image.width, .height = image.height, .fourcc = image.format.fourcc, .modifier = image.format.modifier};
    for (const auto& plane : image.planes) shared.planes.push_back({plane.descriptor, plane.offset, plane.stride});
    return sink->presentDmabuf(shared, std::move(released)).has_value();
}

/// What is looked at now and then while the window is open: the options that end the program, and its interruption.
struct Watch {
    const Options& options;
    Backend& backend;
    gtk::Window& window;
    const std::atomic<bool>& ready;
    Clock::time_point started{Clock::now()};
    std::optional<Clock::time_point> complete{};  ///< Since when the image has been, for --shot.
    int status{0};

    void look() {
        const auto elapsed = Clock::now() - started;
        if (interrupted || (options.seconds > 0 && elapsed > std::chrono::duration<double>(options.seconds)))
            window.close();
        else if (!options.shot.empty())
            shoot(elapsed);
    }

   private:
    void shoot(Clock::duration elapsed) {
        if (!ready || !backend.settled())
            complete.reset();
        else if (!complete)
            complete = Clock::now();
        // The page's entrance is an animation: it is given the time to end.
        if (complete && Clock::now() - *complete > 1500ms) {
            const auto drawn = window.renderContent();
            const auto why = drawn ? backend.writePicture(options.shot.string(), static_cast<std::uint32_t>(drawn->width), static_cast<std::uint32_t>(drawn->height), drawn->pixels.data())
                                   : drawn.error();
            if (!why.empty()) status = complain(why);
            window.close();
        } else if (elapsed > patience) {
            status = complain("the image was not completed: " + backend.status());
            window.close();
        }
    }
};

/// The window, the page over it and the engine under it, until it closes.
int explore(const Options& options) {
    std::shared_ptr<gtk::Window> window;
    try {
        window = gtk::Window::create({.title = "FractalExplorer",
                                      .width = static_cast<int>(options.width),
                                      .height = static_cast<int>(options.height),
                                      .layout = gtk::Layout::overlay,
                                      .darkTheme = true});
    } catch (const std::exception& error) {
        return complain(std::string("no window: ") + error.what() + "\nThe interface is drawn by the web engine of the system, WebKitGTK 6 (libwebkitgtk-6.0-4 on Ubuntu and Debian).");
    }
    window->holdSurface(true);  // until it is known how the images get there
    window->show();
    for (const auto limit = Clock::now() + 10s; Clock::now() < limit && (window->pictureSize().first <= 0 || window->environment().renderer.empty());)
        if (!window->pump()) std::this_thread::sleep_for(5ms);

    // The engine draws nothing before it has a size, which comes with the surface.
    graphics::Surface surface;
    const auto backend = Backend::create();
    if (const auto why = backend->start(options.device, [&surface](const SceneImage& image, std::function<void()> released) { return show(surface, image, std::move(released)); });
        !why.empty())
        return complain("the engine cannot start: " + why);
    backend->samples(options.samples);
    if (!open(*backend, options.open)) return 2;

    const auto copied = shareImages(*window, *backend);
    if (!copied.empty()) std::clog << "FractalExplorer: the images are copied to the window by the processor: " << copied << '\n';
    if (const auto proof = window->qualifyOverlay(); !proof) return complain("this display cannot draw the page over the fractal: " + proof.error());
    window->holdSurface(false);

    // The page: served by WebFront on the loopback, shown by the window.
    Gestures gestures(*backend);
    Shown shown;
    std::atomic<bool> ready{false};
    App app(webfront::WebFrontConfig{.port = "0", .documentRoot = options.ui});
    install(app, *backend, gestures, shown, window, ready);
    app.start();

    const auto over = [](graphics::Presentation presentation) {
        return graphics::Configuration{graphics::Composition::overlay, presentation, graphics::InputRouting::regions};
    };
    graphics::AttachOptions attach;
    attach.capabilities = {.preferred = over(copied.empty() ? graphics::Presentation::imageImport : graphics::Presentation::cpuImageCopy), .fallbacks = {}};
    attach.url = "http://127.0.0.1:" + std::string(app.port()) + "/index.html" + (options.page ? "" : "#bare");
    attach.proofs = app.viewProofs();
    attach.listener = [&backend](const graphics::SurfaceSnapshot& now) {
        if (!now.presentable()) return;
        const auto size = now.geometry->pixels();
        backend->resize(static_cast<std::uint32_t>(size.width), static_cast<std::uint32_t>(size.height), now.geometry->scale);
    };
    auto attached = graphics::Session::attach(window->interfaceLoop().executor(), window, std::move(attach));
    if (!attached) {
        app.shutdown();
        return complain("the page cannot be shown: " + attached.error().message);
    }
    const auto session = std::make_shared<graphics::Session>(std::move(*attached));
    surface = session->surface();
    gestures.follow(*session);
    window->routeInputs(gestures.routed());
    shown.set(session);

    Watch watch{options, *backend, *window, ready};
    gtk::webkitgtk::api().timeoutAdd(
        50,
        [](void* data) -> int {
            auto& watching = *static_cast<Watch*>(data);
            watching.look();
            return watching.window.closed() ? 0 : 1;
        },
        &watch);
    window->runUntilClosed();

    backend->stop();
    app.shutdown();
    shown.set(nullptr);
    if (const auto idle = session->awaitIdle(5s); !idle || *idle != graphics::IdleStatus::idle) return complain("the engine did not give the window back");
    return watch.status;
}

}  // namespace

int run(const Options& options) {
    std::signal(SIGINT, [](int) { interrupted = true; });
    std::signal(SIGTERM, [](int) { interrupted = true; });
    return !options.page && !options.shot.empty() ? draw(options) : explore(options);
}

}  // namespace fractal::app

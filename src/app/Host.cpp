// The only unit that includes WebFront. It is compiled without modules and sees the engine through Backend.hpp.
//
// The page is painted off screen by a windowless view and lent, image by image, to the engine, which composes it over the
// fractal in the frame it presents: one window, one swapchain, and glass that really blurs what is behind it. The inputs of
// the window are routed here: what starts over a panel of the page is the page's, the rest goes straight to the engine
// without waiting for a script.
#include "Host.hpp"

#include <webfront/components/graphics/Session.hpp>
#include <webfront/frontend/CEFOffscreen.hpp>
#include <webfront/system/DefaultFS.hpp>
#include <webfront/WebFront.hpp>

#include "Backend.hpp"
#include "ExplorerUI.hpp"
#include "Window.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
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
using App = webfront::BasicWF<webfront::NetProvider, webfront::fs::DocumentRootFirstFSWith<ExplorerUI>>;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

std::atomic<bool> interrupted{false};

/// A texture of the engine, filled with the pixels the browser painted.
class PageTexture final : public graphics::UiTexture {
   public:
    PageTexture(std::shared_ptr<Backend> owner, std::uint64_t made, graphics::UiSize extent) : backend(std::move(owner)), texture(made), size(extent) {}
    ~PageTexture() override { backend->destroyTexture(texture); }
    PageTexture(const PageTexture&) = delete;
    PageTexture& operator=(const PageTexture&) = delete;

    std::expected<void, std::string> copy(const graphics::UiSource& source) override {
        const auto* pixels = std::get_if<graphics::CpuImage>(&source);
        if (pixels == nullptr) return std::unexpected(std::string("only pixels in memory are taken"));
        if (auto why = backend->upload(texture, pixels->pixels, pixels->stride, pixels->width, pixels->height); !why.empty()) return std::unexpected(std::move(why));
        return {};
    }
    [[nodiscard]] std::uint64_t id() const { return texture; }
    [[nodiscard]] graphics::UiSize extent() const { return size; }

   private:
    std::shared_ptr<Backend> backend;
    std::uint64_t texture;
    graphics::UiSize size;
};

class PageTextures final : public graphics::UiTextureFactory {
   public:
    explicit PageTextures(std::shared_ptr<Backend> owner) : backend(std::move(owner)) {}
    std::expected<std::unique_ptr<graphics::UiTexture>, std::string> create(graphics::UiSize size) override {
        std::uint64_t texture = 0;
        if (auto why = backend->createTexture(size.width, size.height, texture); !why.empty()) return std::unexpected(std::move(why));
        return std::make_unique<PageTexture>(backend, texture, size);
    }

   private:
    std::shared_ptr<Backend> backend;
};

/// Where the page's panels are, in CSS pixels: written by the bridge's thread, read by the window's.
class Panels {
   public:
    void set(const std::vector<float>& list) {
        const std::scoped_lock lock{mutex};
        rectangles.assign(list.begin(), list.end());
    }
    [[nodiscard]] bool under(double x, double y) const {
        const std::scoped_lock lock{mutex};
        for (std::size_t i = 0; i + 8 <= rectangles.size(); i += 8)
            if (rectangles[i + 7] > 0.05F && x >= rectangles[i] && y >= rectangles[i + 1] && x < rectangles[i] + rectangles[i + 2] && y < rectangles[i + 1] + rectangles[i + 3])
                return true;
        return false;
    }

   private:
    mutable std::mutex mutex;
    std::vector<double> rectangles;
};

std::filesystem::path folderFromEnvironment(const char* variable, const char* underHome) {
    if (const char* given = std::getenv(variable); given != nullptr && *given != '\0') return given;
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') return std::filesystem::path{home} / underHome;
    return std::filesystem::temp_directory_path();
}

/// A name nobody has yet, in the user's pictures.
std::filesystem::path pictureName() {
    const auto folder = folderFromEnvironment("XDG_PICTURES_DIR", "Pictures") / "FractalExplorer";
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

/// The commands of the page. They run on the bridge's thread; the engine takes them from any.
void install(App& app, Backend& backend, Panels& panels, Window& window, std::atomic<bool>& ready, std::atomic<bool>& fullScreen) {
    app.cppFunction("fx.ready", [&] {
        ready = true;
        window.wake();
    });
    app.cppFunction("fx.catalog", [&] { return backend.catalog(); });
    app.cppFunction("fx.state", [&] { return backend.state(); });
    app.cppFunction("fx.status", [&] { return backend.status(); });
    app.cppFunction("fx.select", [&](std::string kind) { return backend.select(kind); });
    app.cppFunction("fx.set", [&](std::string key, double value) { return backend.set(key, value); });
    app.cppFunction("fx.palette", [&](std::string id) { return backend.palette(id); });
    app.cppFunction("fx.preset", [&](std::string id) { return backend.preset(id); });
    app.cppFunction("fx.go", [&](std::string x, std::string y, double magnification) { return backend.go(x, y, magnification); });
    app.cppFunction("fx.nudge", [&](double right, double up, double steps) { backend.nudge(right, up, steps); });
    app.cppFunction("fx.panels", [&](std::vector<float> list) {
        panels.set(list);
        backend.panels(list);
    });
    app.cppFunction("fx.fullscreen", [&] {
        fullScreen = true;
        window.wake();
    });
    // Writes a file: for the page of this window only.
    app.cppFunction("fx.save", [&](App::UI ui, bool withPage) -> std::string {
        if (!ui.isLocalClient()) throw std::runtime_error("only the application's own window saves pictures");
        const auto path = pictureName();
        if (const auto why = backend.savePicture(path.string(), withPage); !why.empty()) throw std::runtime_error(why);
        return path.string();
    });
}

graphics::Geometry geometryOf(std::uint32_t width, std::uint32_t height, double scale, bool visible) {
    graphics::Geometry geometry;
    geometry.bounds = {0, 0, width / scale, height / scale};
    geometry.scale = scale;
    geometry.visible = visible;
    return geometry;
}

webfront::cef::KeyModifiers keysOf(const Modifiers& keys) {
    return {.shift = keys.shift, .control = keys.control, .alt = keys.alt, .meta = keys.meta, .altGraph = keys.altGraph};
}

std::uint32_t buttonBit(int button) { return button == 1 ? 1U : (button == 3 ? 2U : 4U); }

}  // namespace

int run(const Options& options) {
    std::string why;
    const auto window = Window::open(options.width, options.height, "FractalExplorer", why);
    if (!window) {
        std::cerr << "FractalExplorer: " << why << '\n';
        return 1;
    }
    const double scale = window->scale();
    std::uint32_t width = options.width, height = options.height;

    const std::shared_ptr<Backend> backend = Backend::create();

    // The page's exchange. It is declared before the engine starts and stops after it.
    graphics::UiTextureExchange exchange{std::make_shared<PageTextures>(backend), {.composition = graphics::Composition::uiTextureUpload, .framesInFlight = 2}};
    // Read by the engine's thread only. The image shown stays until a newer one is complete: a page being painted at a new
    // size leaves the former one in place instead of a hole.
    std::optional<graphics::UiFrame> shown;
    const auto pageFrame = [&exchange, &shown]() -> PageFrame {
        if (auto next = exchange.acquire())
            shown = std::move(*next);
        else if (shown && shown->validity() == graphics::UiValidity::stale)
            shown.reset();
        if (!shown || shown->page() == nullptr) return {};
        const auto& texture = static_cast<const PageTexture&>(*shown->page());
        return {texture.id(), texture.extent().width, texture.extent().height, shown->id().number + 1};
    };
    if (why = backend->start(window->renderingDisplay(), window->handle(), options.device, options.page ? std::function<PageFrame()>{pageFrame} : nullptr); !why.empty()) {
        std::cerr << "FractalExplorer: the engine cannot start: " << why << '\n';
        return 1;
    }
    struct StopEngine {
        Backend& engine;
        std::optional<graphics::UiFrame>& frame;
        ~StopEngine() {
            engine.stop();
            frame.reset();
        }
    } stopEngine{*backend, shown};
    backend->samples(options.samples);
    backend->resize(width, height, scale);
    if (!options.open.empty()) {
        const auto slash = options.open.find('/');
        if (!backend->select(options.open.substr(0, slash)) || (slash != std::string::npos && !backend->preset(options.open.substr(slash + 1)))) {
            std::cerr << "FractalExplorer: no such fractal or place: " << options.open << '\n';
            return 2;
        }
    }

    // The page: served by WebFront on the loopback, shown by a view without a window.
    Panels panels;
    std::atomic<bool> ready{false}, fullScreen{false};
    App app(webfront::WebFrontConfig{.port = "0", .documentRoot = options.ui});
    install(app, *backend, panels, *window, ready, fullScreen);
    const auto proofs = app.viewProofs();
    std::thread server([&app] { app.run(); });
    struct StopServer {
        App& application;
        std::thread& thread;
        ~StopServer() {
            application.stop();
            thread.join();
        }
    } stopServer{app, server};

    Cursor pageCursor = Cursor::arrow;
    std::optional<webfront::cef::OffscreenRuntime> runtime;
    std::shared_ptr<webfront::cef::OffscreenContainer> view;
    std::optional<graphics::Session> session;
    if (options.page) {
        runtime.emplace(webfront::cef::OffscreenSettings{.wake = [&window] { window->wake(); },
                                                         .profile = folderFromEnvironment("XDG_CACHE_HOME", ".cache") / "fractal-explorer" / "browser"});
        const std::string origin = "http://127.0.0.1:" + std::string(app.port());
        webfront::cef::OffscreenViewOptions viewOptions;
        viewOptions.cursorChanged = [&pageCursor](webfront::cef::CursorShape shape) {
            using enum webfront::cef::CursorShape;
            switch (shape) {
                case hand: pageCursor = Cursor::hand; break;
                case text: pageCursor = Cursor::text; break;
                case resize: pageCursor = Cursor::resize; break;
                case wait: pageCursor = Cursor::wait; break;
                case forbidden: pageCursor = Cursor::forbidden; break;
                case move: pageCursor = Cursor::grabbing; break;
                default: pageCursor = Cursor::arrow; break;
            }
        };
        view = std::make_shared<webfront::cef::OffscreenContainer>(*runtime, exchange, webfront::detail::BoundContentPolicy{origin + "/", {}}, viewOptions);
        auto attached = graphics::Session::attach(
            runtime->executor(), view,
            {.capabilities = {.preferred = {graphics::Composition::uiTextureUpload, graphics::Presentation::nativeTarget, graphics::InputRouting::page}},
             .url = origin + "/index.html",
             .proofs = proofs});
        if (!attached) {
            std::cerr << "FractalExplorer: the interface cannot be shown: " << attached.error().message << '\n';
            return 1;
        }
        session = std::move(*attached);
        const auto lent = view->hostSurface({.kind = graphics::SurfaceKind::x11Window,
                                             .handle = reinterpret_cast<void*>(window->handle()),
                                             .release = [] {},
                                             .geometry = geometryOf(width, height, scale, true)});
        if (!lent) {
            std::cerr << "FractalExplorer: the interface refused the window\n";
            return 1;
        }
        view->focus(true);
    }

    std::signal(SIGINT, [](int) { interrupted = true; });
    std::signal(SIGTERM, [](int) { interrupted = true; });

    enum class Owner { none, page, scene };
    Owner owner = Owner::none;       // of the drag in progress
    std::uint32_t buttons = 0;       // held in the page
    bool visible = true, overPage = false, open = true;
    std::uint64_t images = 0;
    std::string complained;
    const auto started = Clock::now();
    std::optional<Clock::time_point> complete;  // since when the image has been complete, for --shot
    int status = 0;

    const auto tellPage = [&](graphics::PointerPhase phase, double x, double y, const Modifiers& keys) {
        if (view) view->pointer({.phase = phase, .position = {x / scale, y / scale}, .buttons = buttons}, keysOf(keys));
    };
    const auto handle = [&](const Event& event) {
        if (const auto* move = std::get_if<MouseMove>(&event)) {
            if (owner == Owner::scene) {
                backend->pointerMove(move->x, move->y);
                return;
            }
            const bool over = owner == Owner::page || (view && panels.under(move->x / scale, move->y / scale));
            if (over) {
                tellPage(owner == Owner::page ? graphics::PointerPhase::moved : graphics::PointerPhase::hover, move->x, move->y, move->keys);
            } else {
                if (overPage) tellPage(graphics::PointerPhase::left, move->x, move->y, move->keys);
                backend->pointerMove(move->x, move->y);
            }
            overPage = over;
        } else if (const auto* button = std::get_if<MouseButton>(&event)) {
            const auto bit = buttonBit(button->button);
            if (button->down) {
                if (owner == Owner::none) owner = view && panels.under(button->x / scale, button->y / scale) ? Owner::page : Owner::scene;
                if (owner == Owner::page) {
                    const bool first = buttons == 0;
                    buttons |= bit;
                    tellPage(first ? graphics::PointerPhase::began : graphics::PointerPhase::moved, button->x, button->y, button->keys);
                } else if (buttons == 0) {
                    buttons = bit;
                    backend->pointerDown(button->x, button->y, button->button == 1 && button->keys.shift ? 3 : button->button);
                }
            } else if ((buttons & bit) != 0) {
                buttons &= ~bit;
                if (owner == Owner::page)
                    tellPage(buttons == 0 ? graphics::PointerPhase::ended : graphics::PointerPhase::moved, button->x, button->y, button->keys);
                else
                    backend->pointerUp();
                if (buttons == 0) owner = Owner::none;
            }
        } else if (const auto* wheel = std::get_if<MouseWheel>(&event)) {
            if (view && owner != Owner::scene && panels.under(wheel->x / scale, wheel->y / scale))
                view->wheel({.position = {wheel->x / scale, wheel->y / scale}, .deltaX = -wheel->sideSteps * 60.0, .deltaY = -wheel->steps * 60.0}, keysOf(wheel->keys));
            else if (wheel->steps != 0)
                backend->wheel(wheel->x, wheel->y, wheel->steps * (wheel->keys.control ? 0.25 : 1.0));
        } else if (std::holds_alternative<MouseLeave>(event)) {
            if (overPage && owner == Owner::none) tellPage(graphics::PointerPhase::left, -1, -1, {});
            overPage = false;
        } else if (const auto* key = std::get_if<Key>(&event)) {
            if (key->code == 0x7a && key->down)  // F11
                window->toggleFullScreen();
            else if (view)
                view->key({.down = key->down, .code = key->code, .nativeCode = key->nativeCode, .character = key->character, .modifiers = keysOf(key->keys)});
        } else if (const auto* focus = std::get_if<Focus>(&event)) {
            if (view) view->focus(focus->gained);
            if (!focus->gained) {
                if (owner == Owner::scene) backend->pointerUp();
                owner = Owner::none;
                buttons = 0;
            }
        } else if (const auto* size = std::get_if<Resize>(&event)) {
            width = size->width;
            height = size->height;
            backend->resize(width, height, scale);
            if (view) view->hostGeometry(geometryOf(width, height, scale, visible));
        } else if (const auto* seen = std::get_if<Visibility>(&event)) {
            visible = seen->visible;
            if (view) view->hostGeometry(geometryOf(width, height, scale, visible));
        } else if (std::holds_alternative<Close>(event)) {
            open = false;
        }
    };

    while (open && !interrupted) {
        for (const auto& event : window->poll()) handle(event);
        if (!open) break;
        auto sleep = 100ms;
        if (runtime) {
            sleep = std::min(sleep, runtime->pump());
            // A new image of the page: the engine composes it, whether or not the fractal moves.
            if (const auto copies = exchange.statistics().copies; copies != images) {
                images = copies;
                backend->wake();
            }
            if (const auto failure = view->failure(); !failure.empty() && failure != complained) {
                std::cerr << "FractalExplorer: the interface: " << failure << '\n';
                complained = failure;
                if (!options.shot.empty()) {
                    status = 1;
                    break;
                }
            }
        }
        if (fullScreen.exchange(false)) window->toggleFullScreen();
        window->cursor(owner == Owner::scene ? Cursor::grabbing : (overPage || owner == Owner::page ? pageCursor : Cursor::grab));

        const auto elapsed = Clock::now() - started;
        if (!options.shot.empty()) {
            const bool there = (ready || !options.page) && backend->settled();
            if (!there)
                complete.reset();
            else if (!complete)
                complete = Clock::now();
            // The page's entrance is an animation: it is given the time to end.
            if (complete && Clock::now() - *complete > (options.page ? 1500ms : 100ms)) {
                if (const auto failed = backend->savePicture(options.shot.string(), options.page); !failed.empty()) {
                    std::cerr << "FractalExplorer: " << failed << '\n';
                    status = 1;
                }
                break;
            }
            if (elapsed > 180s) {
                std::cerr << "FractalExplorer: the image was not complete after three minutes: " << backend->status() << '\n';
                status = 1;
                break;
            }
        }
        if (options.seconds > 0 && elapsed > std::chrono::duration<double>(options.seconds)) break;
        window->wait(static_cast<int>(std::clamp<std::int64_t>(sleep.count(), 0, 100)));
    }

    backend->stop();
    shown.reset();
    session.reset();
    view.reset();
    runtime.reset();
    return status;
}

}  // namespace fractal::app

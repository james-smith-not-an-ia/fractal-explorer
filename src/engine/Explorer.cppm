// The thread that draws. It owns the scene and the renderer, and decides what each frame is made of so that the window
// answers at once whatever the device: while something moves, a draft whose size follows what the device affords; once it
// rests, the image at full size, a band of rows at a time, then sample after sample until it is smooth.
// Every other thread posts to it: gestures, commands of the page.
export module fractal.engine:explorer;

import std;
import fractal;
import :renderer;

export namespace fractal::engine {

class Explorer {
   public:
    Explorer() = default;
    ~Explorer() { stop(); }
    Explorer(const Explorer&) = delete;
    Explorer& operator=(const Explorer&) = delete;

    /// Empty when the engine runs, else why it cannot. Each image is given to `show`, on the engine's thread.
    [[nodiscard]] std::string start(std::string_view device, ShowImage show) {
        if (auto why = renderer.start(device, std::move(show)); !why.empty()) return why;
        {
            const std::scoped_lock lock{mutex};
            scene.capabilities(renderer.hasDouble());
        }
        running = true;
        thread = std::jthread([this] { run(); });
        return {};
    }

    void stop() {
        if (!thread.joinable()) return;
        {
            const std::scoped_lock lock{mutex};
            running = false;
        }
        woken.notify_all();
        thread.join();
    }

    [[nodiscard]] Renderer& device() { return renderer; }

    /// The window lost the image it showed, or refused it: it is given again.
    void redraw() {
        {
            const std::scoped_lock lock{mutex};
            again = true;
        }
        wake();
    }

    void resize(std::uint32_t width, std::uint32_t height, float ratio) {
        {
            const std::scoped_lock lock{mutex};
            windowWidth = width;
            windowHeight = height;
            pixelRatio = ratio;
            resized = again = true;
        }
        wake();
    }

    // Gestures over the scene, in pixels of the window.

    void pointerDown(double x, double y, int button) {
        {
            const std::scoped_lock lock{mutex};
            held = button;
            lastX = x;
            lastY = y;
            lastMove = std::chrono::steady_clock::now();
            scene.hold();
        }
        wake();
    }
    void pointerMove(double x, double y) {
        {
            const std::scoped_lock lock{mutex};
            cursorX = x;
            cursorY = y;
            if (held == 0) return;
            const auto now = std::chrono::steady_clock::now();
            const double seconds = std::chrono::duration<double>(now - lastMove).count();
            if (held == 1)
                scene.drag(x - lastX, y - lastY, seconds);
            else
                scene.shift(x - lastX, y - lastY);
            lastX = x;
            lastY = y;
            lastMove = now;
        }
        wake();
    }
    void pointerUp() {
        {
            const std::scoped_lock lock{mutex};
            if (held == 1) {
                // A pointer that stopped before it was released throws nothing.
                if (std::chrono::steady_clock::now() - lastMove > std::chrono::milliseconds{90}) scene.hold();
                scene.release();
            }
            held = 0;
        }
        wake();
    }
    void wheel(double x, double y, double amount) {
        {
            const std::scoped_lock lock{mutex};
            scene.zoom(x, y, amount);
        }
        wake();
    }

    // Commands of the page.

    bool select(std::string_view id) {
        const auto kind = kindOf(id);
        if (!kind) return false;
        change([&](Scene& s) { s.select(*kind); });
        return true;
    }
    bool set(std::string_view key, double value) {
        bool known = false;
        change([&](Scene& s) { known = s.set(key, value); });
        return known;
    }
    bool palette(std::string_view id) {
        bool known = false;
        change([&](Scene& s) { known = s.setPalette(id); });
        return known;
    }
    bool preset(std::string_view id) {
        bool known = false;
        change([&](Scene& s) { known = s.applyPreset(id); });
        return known;
    }
    /// A place written by hand or shared: its centre in decimal and its magnification.
    bool go(std::string_view x, std::string_view y, double magnification) {
        const auto cx = parseDD(x), cy = parseDD(y);
        if (!cx || !cy || !(magnification > 0.0)) return false;
        change([&](Scene& s) { s.go(*cx, *cy, magnification); });
        return true;
    }
    /// The keyboard's way to move: a part of the height of the window, and steps of the wheel.
    void nudge(double right, double up, double steps) {
        change([&](Scene& s) {
            const std::pair size{static_cast<double>(drawnWidth), static_cast<double>(drawnHeight)};
            if (right != 0.0 || up != 0.0) s.drag(-right * size.second, up * size.second, 0.0);
            if (steps != 0.0) s.zoom(size.first * 0.5, size.second * 0.5, steps);
        });
    }
    void panels(std::vector<Panel> list) {
        {
            const std::scoped_lock lock{mutex};
            glass = std::move(list);
            again = true;
        }
        wake();
    }

    /// How many samples the refined image is made of, at most. 0: as many as it needs.
    void samples(int most) {
        {
            const std::scoped_lock lock{mutex};
            mostSamples = std::max(most, 0);
        }
        wake();
    }

    [[nodiscard]] std::string describe() {
        const std::scoped_lock lock{mutex};
        return scene.describe();
    }

    /// What the page shows of the engine's work, as JSON.
    [[nodiscard]] std::string status() {
        const std::scoped_lock lock{mutex};
        const int digits = std::clamp(static_cast<int>(6.0 - std::log10(scene.halfHeight())), 6, 32);
        const auto [px, py] = scene.pointAt(cursorX, cursorY);
        return std::format(
            R"({{"fps":{:.1f},"ms":{:.2f},"scale":{:.3f},"samples":{},"of":{},"progress":{:.3f},"precision":"{}","magnification":{},"solid":{},)"
            R"("x":"{}","y":"{}","cursorX":"{}","cursorY":"{}","distance":{},"width":{},"height":{},"device":"{}","doubles":{},"error":"{}"}})",
            rate, lastMs, draftScale, samplesDone, samplesWanted, progress, name(scene.precision()), scene.magnification(), scene.solid(),
            formatDD(scene.centreX(), digits), formatDD(scene.centreY(), digits), formatDD(px, digits), formatDD(py, digits), scene.distance(), drawnWidth,
            drawnHeight, renderer.deviceName(), renderer.hasDouble(), failure);
    }

    /// Writes the fractal as a PNG, without the glass nor the page. Waits for the frame that does it.
    [[nodiscard]] std::expected<void, std::string> savePicture(const std::filesystem::path& path) {
        std::future<std::expected<void, std::string>> done;
        {
            const std::scoped_lock lock{mutex};
            if (!running) return std::unexpected("the engine is stopped");
            auto& request = pictures.emplace_back();
            request.path = path;
            done = request.done.get_future();
            due = true;
        }
        woken.notify_all();
        if (done.wait_for(std::chrono::seconds{30}) != std::future_status::ready) return std::unexpected("the engine did not answer");
        return done.get();
    }

    /// True once the image is complete: every sample of the refined image is drawn.
    [[nodiscard]] bool settled() {
        const std::scoped_lock lock{mutex};
        return samplesDone >= samplesWanted && drawnRevision == scene.revision();
    }

   private:
    struct PictureRequest {
        std::filesystem::path path;
        std::promise<std::expected<void, std::string>> done;
    };

    void wake() {
        {
            const std::scoped_lock lock{mutex};
            due = true;
        }
        woken.notify_all();
    }

    template <typename Change>
    void change(Change&& apply) {
        {
            const std::scoped_lock lock{mutex};
            apply(scene);
        }
        wake();
    }

    [[nodiscard]] static Shader shaderFor(const Scene& s, bool doubles, bool draft) {
        if (s.solid()) return Shader::solid;
        // Doubles for the tier that needs them. Perturbation works with floats, many times faster on most cards, and that is
        // what moves; at rest it takes doubles, whose offsets stay exact for tens of thousands of iterations.
        const auto precision = s.precision(draft);
        const bool wanted = precision == Precision::twice || (precision == Precision::perturbation && !draft);
        return doubles && wanted ? Shader::plane64 : Shader::plane32;
    }

    void run() {
        using Clock = std::chrono::steady_clock;
        const auto started = Clock::now();
        auto before = started, lastShown = started - shortestFrame;
        std::uint64_t shownPalette = 0, shownReference = ~0ULL;
        std::uint32_t refineRow = 0, bandRows = 0;
        int sample = 0;
        std::vector<Panel> framePanels;
        std::vector<double> referencePoints;
        std::vector<LinearStep> draftSteps, fineSteps;
        std::array<std::uint8_t, paletteSize * 4> table{};
        double smoothedInterval = 0.05;
        bool blurFromRefined = false;

        for (;;) {
            DrawPlan plan;
            std::optional<PictureRequest> picture;
            bool uploadPalette = false, uploadReference = false, refining = false, drafted = false, shownAgain = false;
            std::uint32_t width = 0, height = 0;
            {
                std::unique_lock lock{mutex};
                const auto moving = [&] { return scene.animating() || drawnRevision != scene.revision(); };
                const bool busy = moving() || sample < samplesWanted || !pictures.empty() || resized || again;
                if (!busy && !due) woken.wait_for(lock, std::chrono::milliseconds{250}, [&] { return due || !running; });
                // Faster than any screen would be work for nothing. The wait comes first, so that the image is of the latest gesture.
                if (moving()) woken.wait_until(lock, lastShown + shortestFrame, [&] { return !running; });
                if (!running) break;
                due = false;
                if (resized) {
                    renderer.resize(windowWidth, windowHeight);
                    resized = false;
                }
            }
            // The images are made again here, outside the lock: gestures are not kept waiting.
            if (const auto extent = renderer.extent()) {
                std::tie(width, height) = *extent;
            } else {
                const std::scoped_lock lock{mutex};
                failure = extent.error();
            }
            const auto now = Clock::now();
            const double seconds = std::chrono::duration<double>(now - before).count();
            before = now;
            if (width == 0 || height == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds{50});
                continue;
            }
            {
                const std::scoped_lock lock{mutex};
                const bool sized = width != drawnWidth || height != drawnHeight;
                drawnWidth = width;
                drawnHeight = height;
                scene.resize(width, height);
                scene.advance(seconds);
                const double elapsed = std::chrono::duration<double>(now - started).count();

                if (scene.paletteRevision() != shownPalette) {
                    table = paletteTable(palettes()[scene.palette()]);
                    shownPalette = scene.paletteRevision();
                    uploadPalette = true;
                }
                std::uint32_t referenceLength = 0;
                if (const auto* orbit = scene.reference()) {
                    referenceLength = orbit->length();
                    if (scene.referenceRevision() != shownReference) {
                        referencePoints = orbit->points;
                        draftSteps = scene.draftLinearSteps().steps;
                        fineSteps = scene.fineLinearSteps().steps;
                        shownReference = scene.referenceRevision();
                        uploadReference = true;
                    }
                }
                samplesWanted = scene.solid() ? (scene.get("aperture") > 0.0 ? 64 : 24) : 16;
                if (mostSamples > 0) samplesWanted = std::min(samplesWanted, mostSamples);

                if (scene.revision() != drawnRevision || sized) {
                    // A view that costs far more than the last one would hold the device, and the page with it, for as long
                    // as that takes: the first draft of it is made smaller by as much, and the next ones find their size.
                    const double work = scene.work();
                    if (scene.kind() != drawnKind)
                        draftScale = std::min(draftScale, 0.25);
                    else if (work > drawnWork * 1.5)
                        draftScale = std::max(0.125, std::floor(draftScale * std::sqrt(drawnWork / work) * 8.0) / 8.0);
                    drawnKind = scene.kind();
                    drawnWork = work;
                    // Something moved: a draft, as large as the last frames say the device affords.
                    const auto dw = std::max(16U, static_cast<std::uint32_t>(std::lround(width * draftScale)));
                    const auto dh = std::max(16U, static_cast<std::uint32_t>(std::lround(height * draftScale)));
                    plan.draft = Pass{scene.frame(dw, dh, 0, elapsed, referenceLength, true), shaderFor(scene, renderer.hasDouble(), true), 0, dh, true};
                    plan.draftU = static_cast<float>(dw) / static_cast<float>(width);
                    plan.draftV = static_cast<float>(dh) / static_cast<float>(height);
                    plan.blur = true;
                    blurFromRefined = false;
                    drawnRevision = scene.revision();
                    drawnU = plan.draftU;
                    drawnV = plan.draftV;
                    sample = 0;
                    refineRow = 0;
                    refinedRows = 0;
                    drafted = true;
                } else if (sample < samplesWanted) {
                    // At rest: the next band of the image at full size.
                    const std::uint32_t end = std::min(height, refineRow + std::max(1U, bandRows));
                    plan.refine = Pass{scene.frame(width, height, sample, elapsed, referenceLength, false), shaderFor(scene, renderer.hasDouble(), false), refineRow, end, sample == 0};
                    refining = true;
                    refineRow = end;
                    if (sample == 0) refinedRows = end;
                    if (end >= height) {
                        if (sample == 0 || sample == 3) plan.blur = true, blurFromRefined = true;
                        ++sample;
                        refineRow = 0;
                    }
                }
                plan.blurRefined = blurFromRefined;
                plan.refinedRows = refinedRows;
                plan.draftU = drawnU;
                plan.draftV = drawnV;
                plan.pixelRatio = pixelRatio;
                plan.seconds = elapsed;
                samplesDone = sample;
                progress = sample >= samplesWanted ? 1.0 : (static_cast<double>(sample) + static_cast<double>(refineRow) / height) / samplesWanted;
                shownAgain = std::exchange(again, false);
                if (shownAgain) framePanels = glass;
                if (!pictures.empty()) {
                    picture = std::move(pictures.front());
                    pictures.pop_front();
                }
            }

            if (!plan.draft && !plan.refine && !shownAgain && !picture) continue;
            // Bands follow one another faster than a screen shows them on a fast device: it is given what it can show, and the last.
            plan.show = drafted || shownAgain || sample >= samplesWanted || Clock::now() - lastShown >= shortestFrame;

            if (uploadPalette) renderer.setPalette(table);
            if (uploadReference) renderer.setReference(referencePoints, draftSteps, fineSteps);
            plan.panels = framePanels;
            if (picture) {
                plan.panels = {};
                plan.show = false;  // the glass is missing: the window gets its image from the next frame
            }
            Picture taken;
            const auto drawn = renderer.render(plan, picture ? &taken : nullptr);
            if (plan.show) lastShown = Clock::now();

            if (picture) {
                if (!drawn)
                    picture->done.set_value(std::unexpected(drawn.error()));
                else if (taken.rgba.empty())
                    picture->done.set_value(std::unexpected("the window has no size yet"));
                else
                    picture->done.set_value(writePng(picture->path, taken.width, taken.height, taken.rgba));
            }

            if (!drawn) std::this_thread::sleep_for(std::chrono::milliseconds{200});  // asked again a little later, not in a loop
            const std::scoped_lock lock{mutex};
            if (!drawn) {
                failure = drawn.error();
                drawnRevision = 0;
                continue;
            }
            failure.clear();
            if (picture || drawn->missed) again = true;
            // What the rest of the frame costs (glass, copy) is not the fractal's: it does not shrink what is drawn of it.
            const double ms = drawn->fractal, rest = drawn->total - drawn->fractal;
            lastMs = drawn->total;
            const double interval = std::chrono::duration<double>(Clock::now() - now).count();
            smoothedInterval += (std::max(interval, 1.0e-4) - smoothedInterval) * 0.15;
            rate = 1.0 / smoothedInterval;
            // The draft follows the device: smaller when a frame took too long, larger when there is room.
            if (drafted) {
                // The first band of the full image is sized from what the draft cost: a pixel in doubles may take several times
                // as long as one in floats. The bands after it follow their own time.
                const double pixels = static_cast<double>(drawnWidth) * static_cast<double>(drawnU) * static_cast<double>(drawnHeight) * static_cast<double>(drawnV);
                bandRows = static_cast<std::uint32_t>(
                    std::clamp(refineBudget * pixels / (std::max(ms, 0.05) * 6.0 * static_cast<double>(drawnWidth)), 1.0, static_cast<double>(drawnHeight)));
                const double ideal = draftScale * std::sqrt(draftBudget / std::max(ms, 0.05));
                if (ideal < draftScale * 0.88)
                    draftScale = std::max(0.125, std::min(draftScale - 0.125, std::ceil(ideal * 8.0) / 8.0));
                else if (ideal > draftScale * 1.35)
                    draftScale = std::min(1.0, draftScale + 0.125);
            }
            if (refining) {
                const double ideal = static_cast<double>(bandRows) * std::clamp(rest, refineBudget, 3.0 * refineBudget) / std::max(ms, 0.05);
                bandRows = static_cast<std::uint32_t>(std::clamp(std::min(ideal, 4.0 * static_cast<double>(bandRows)), 1.0, static_cast<double>(height)));
            }
        }
    }

    static constexpr std::chrono::microseconds shortestFrame{6900};  ///< Between two images given to the window: 144 a second.
    static constexpr double draftBudget = 14.0;   ///< Milliseconds a frame may take while something moves.
    static constexpr double refineBudget = 28.0;  ///< And while the image is refined: the page stays as fluid.

    Renderer renderer;
    std::jthread thread;

    std::mutex mutex;
    std::condition_variable woken;
    bool running{false};
    bool due{true};
    Scene scene;
    std::vector<Panel> glass;
    bool again{false};  ///< The image is to be shown again: the glass moved, or the window lost it.
    std::deque<PictureRequest> pictures;
    std::uint32_t windowWidth{0}, windowHeight{0};
    float pixelRatio{1};
    bool resized{false};
    // A drag in progress.
    int held{0};
    double lastX{0}, lastY{0}, cursorX{0}, cursorY{0};
    std::chrono::steady_clock::time_point lastMove{};
    // What the last frames were.
    std::uint64_t drawnRevision{0};
    std::uint32_t drawnWidth{0}, drawnHeight{0}, refinedRows{0};
    float drawnU{1}, drawnV{1};
    double draftScale{0.5};
    double drawnWork{1};
    Kind drawnKind{Kind::mandelbrot};
    double lastMs{0}, rate{0}, progress{0};
    int samplesDone{0}, samplesWanted{16}, mostSamples{0};
    std::string failure;
};

}  // namespace fractal::engine

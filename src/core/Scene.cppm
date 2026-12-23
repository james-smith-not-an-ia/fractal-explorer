// The scene: which fractal, its numbers, where the eye is, and how all of it moves. It knows nothing of Vulkan nor of the
// page; the thread that draws owns it and asks it, each frame, for the block of parameters of the shaders.
export module fractal:scene;

import std;
import :math;
import :catalog;
import :palette;
import :orbit;

export namespace fractal {

/// How a plane fractal is iterated. Each tier goes deeper than the one before.
enum class Precision : int {
    single,        ///< 32-bit floats: the whole set, to a magnification of a few thousands.
    twice,         ///< 64-bit floats, where the device has them: to 10^13.
    perturbation,  ///< Single-precision offsets from a reference orbit: to 10^27, for z² + c.
};

[[nodiscard]] constexpr std::string_view name(Precision precision) {
    switch (precision) {
        case Precision::single: return "float32";
        case Precision::twice: return "float64";
        case Precision::perturbation: return "perturbation";
    }
    return "";
}

inline constexpr double singleLimit = 1.0e-3;         ///< Half height under which floats no longer separate pixels.
inline constexpr double twiceLimit = 2.0e-13;
inline constexpr double perturbationLimit = 1.0e-27;  ///< What double-double leaves of a centre.

/// z² + c from a point: the Mandelbrot set and the quadratic Julia sets.
[[nodiscard]] constexpr bool perturbable(Kind kind, double power) { return (kind == Kind::mandelbrot || kind == Kind::julia) && power == 2.0; }

[[nodiscard]] constexpr Precision choosePrecision(Kind kind, double power, double halfHeight, bool hasDouble, bool draft = false) {
    if (halfHeight >= singleLimit) return Precision::single;
    // Where doubles still separate the pixels, iterating them directly costs less than a perturbation in doubles. A draft is
    // perturbed all the same: in floats, which most cards run many times faster.
    if (perturbable(kind, power) && (draft || !hasDouble || halfHeight < twiceLimit)) return Precision::perturbation;
    return hasDouble ? Precision::twice : Precision::single;
}

/// The smallest half height worth showing: beyond, pixels are no longer told apart.
[[nodiscard]] constexpr double deepest(Kind kind, double power, bool hasDouble) {
    if (perturbable(kind, power)) return perturbationLimit;
    return hasDouble ? twiceLimit : 2.0e-5;
}

/// The parameters of a frame, as the shaders declare them (std140, vectors of four only: see shaders/frame.glsl).
struct GpuFrame {
    std::array<float, 4> size{};                 ///< Width and height drawn, and their inverses.
    std::array<float, 4> window{};               ///< Width and height of the window, drawn scale, seconds.
    std::array<std::int32_t, 4> mode{};          ///< Kind, iterations, sample index, flags.
    std::array<float, 4> view{};                 ///< Centre, half height, aspect.
    std::array<std::uint32_t, 4> centreBits{};   ///< The centre as two doubles.
    std::array<std::uint32_t, 4> scaleBits{};    ///< The half height as a double, reference length, precision.
    std::array<float, 4> shape{};                ///< Power, c, p.
    std::array<float, 4> shape2{};               ///< Scale, fold, two angles.
    std::array<float, 4> extra{};                ///< c3, c4, twist, relaxation.
    std::array<float, 4> colour{};               ///< Density, offset, interior, bailout.
    std::array<float, 4> eye{};                  ///< Position, tan(fov / 2).
    std::array<float, 4> right{};                ///< Axis, aperture.
    std::array<float, 4> up{};                   ///< Axis, focus distance.
    std::array<float, 4> forward{};              ///< Axis, detail.
    std::array<float, 4> light{};                ///< Direction, occlusion.
    std::array<float, 4> air{};                  ///< Fog, glow, shadows, unused.
};

inline constexpr std::int32_t flagSmooth = 1;
inline constexpr std::int32_t flagJulia = 2;  ///< The pixel is z0, not c.

class Scene {
   public:
    Scene() {
        for (int i = 0; i < kindCount; ++i) {
            auto& state = states[static_cast<std::size_t>(i)];
            const auto& kindSpec = catalog()[static_cast<std::size_t>(i)];
            for (const auto& param : kindSpec.params) state.values.push_back(param.initial);
            for (const auto& preset : presets())
                if (preset.kind == kindSpec.kind && preset.id == "home") {
                    apply(state, preset);
                    break;
                }
        }
    }

    [[nodiscard]] Kind kind() const { return current; }
    [[nodiscard]] bool solid() const { return isSolid(current); }
    [[nodiscard]] std::uint64_t revision() const { return changes; }
    [[nodiscard]] std::size_t palette() const { return state().palette; }
    [[nodiscard]] std::uint64_t paletteRevision() const { return paletteChanges; }

    void capabilities(bool doubles) {
        hasDouble = doubles;
        touch();
    }
    void resize(double newWidth, double newHeight) {
        if (newWidth == width && newHeight == height) return;
        width = std::max(newWidth, 1.0);
        height = std::max(newHeight, 1.0);
        touch();
    }

    void select(Kind kind) {
        if (kind == current) return;
        current = kind;
        velocityX = velocityY = 0;
        ++paletteChanges;
        touch();
    }

    [[nodiscard]] double get(std::string_view key) const {
        const auto& params = spec(current).params;
        for (std::size_t i = 0; i < params.size(); ++i)
            if (params[i].key == key) return state().values[i];
        return 0.0;
    }

    /// False when the fractal shown has no such parameter. The value is brought into its range.
    bool set(std::string_view key, double value) {
        const auto& params = spec(current).params;
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (params[i].key != key) continue;
            if (!std::isfinite(value)) return false;
            value = std::clamp(value, params[i].min, params[i].max);
            if (params[i].step > 0) value = std::round(value / params[i].step) * params[i].step;
            if (state().values[i] != value) {
                state().values[i] = value;
                limitDepth();
                touch();
            }
            return true;
        }
        return false;
    }

    bool setPalette(std::string_view id) {
        const auto index = paletteIndex(id);
        if (palettes()[index].id != id) return false;
        if (state().palette != index) {
            state().palette = index;
            ++paletteChanges;
            touch();
        }
        return true;
    }

    bool applyPreset(std::string_view id) {
        for (const auto& preset : presets())
            if (preset.kind == current && preset.id == id) {
                const auto& params = spec(current).params;
                for (std::size_t i = 0; i < params.size(); ++i) state().values[i] = params[i].initial;
                apply(state(), preset);
                velocityX = velocityY = 0;
                ++paletteChanges;
                touch();
                return true;
            }
        return false;
    }

    void reset() { applyPreset("home"); }

    /// Goes to a place at once: a centre of the plane and a magnification. A solid only takes the magnification.
    void go(DD x, DD y, double magnification) {
        auto& s = state();
        if (solid()) {
            s.logDistance = s.logDistanceGoal = std::clamp(std::log(3.0 / magnification), std::log(0.02), std::log(60.0));
        } else {
            s.x = x;
            s.y = y;
            s.logHeight = s.logHeightGoal = std::clamp(std::log(1.5 / magnification), std::log(deepest(current, get("power"), hasDouble)), std::log(8.0));
        }
        anchored = false;
        hold();
        touch();
    }

    // Gestures, in pixels of the window.

    /// A drag of the primary button: the plane follows the pointer; a solid turns under it.
    void drag(double dx, double dy, double seconds) {
        auto& s = state();
        if (solid()) {
            s.yaw -= dx * 0.006;
            s.pitch = std::clamp(s.pitch + dy * 0.006, -1.5, 1.5);
        } else {
            const double unit = 2.0 * halfHeight() / height;
            const DD moveX{-dx * unit}, moveY{dy * unit};
            s.x = s.x + moveX;
            s.y = s.y + moveY;
            anchorX = anchorX + moveX;
            anchorY = anchorY + moveY;
        }
        if (seconds > 1.0e-4) {
            const double blend = 0.5;
            velocityX += (dx / seconds - velocityX) * blend;
            velocityY += (dy / seconds - velocityY) * blend;
        }
        gliding = false;
        touch();
    }
    /// A drag of another button: the target of a solid's camera moves in the image plane.
    void shift(double dx, double dy) {
        auto& s = state();
        if (!solid()) {
            drag(dx, dy, 0);
            return;
        }
        const Basis basis = camera();
        const double unit = 2.0 * distance() * std::tan(radians(get("fov")) * 0.5) / height;
        s.target = s.target - basis.right * (dx * unit) + basis.up * (dy * unit);
        touch();
    }
    /// The button is released: what was moving glides on for a moment.
    void release() { gliding = std::hypot(velocityX, velocityY) > 40.0; }
    void hold() {
        gliding = false;
        velocityX = velocityY = 0;
    }

    /// The wheel: the plane zooms about the pointer, the camera of a solid comes nearer. A positive amount goes in.
    void zoom(double x, double y, double amount) {
        auto& s = state();
        if (solid()) {
            s.logDistanceGoal = std::clamp(s.logDistanceGoal - amount * 0.14, std::log(0.02), std::log(60.0));
        } else {
            offsetX = (x - width * 0.5) / (height * 0.5);
            offsetY = (y - height * 0.5) / (height * 0.5);
            const double h = halfHeight();
            anchorX = s.x + DD{offsetX * h};
            anchorY = s.y - DD{offsetY * h};
            anchored = true;
            s.logHeightGoal = std::clamp(s.logHeightGoal - amount * 0.28, std::log(deepest(current, get("power"), hasDouble)), std::log(8.0));
        }
        touch();
    }

    /// Moves what moves by itself. True when the image is to be drawn again.
    bool advance(double seconds) {
        auto& s = state();
        bool moved = false;
        seconds = std::clamp(seconds, 0.0, 0.1);
        const double follow = 1.0 - std::exp(-seconds / 0.075);
        if (solid()) {
            if (std::abs(s.logDistanceGoal - s.logDistance) > 1.0e-4) {
                s.logDistance += (s.logDistanceGoal - s.logDistance) * follow;
                moved = true;
            }
            if (const double spin = get("spin"); spin != 0.0) {
                s.yaw += spin * seconds * 0.8;
                moved = true;
            }
            if (gliding) {
                s.yaw -= velocityX * seconds * 0.006;
                s.pitch = std::clamp(s.pitch + velocityY * seconds * 0.006, -1.5, 1.5);
                moved = true;
            }
        } else {
            if (std::abs(s.logHeightGoal - s.logHeight) > 1.0e-4) {
                s.logHeight += (s.logHeightGoal - s.logHeight) * follow;
                if (anchored) {
                    const double h = halfHeight();
                    s.x = anchorX - DD{offsetX * h};
                    s.y = anchorY + DD{offsetY * h};
                }
                moved = true;
            }
            if (gliding) {
                const double unit = 2.0 * halfHeight() / height;
                const DD moveX{-velocityX * seconds * unit}, moveY{velocityY * seconds * unit};
                s.x = s.x + moveX;
                s.y = s.y + moveY;
                anchorX = anchorX + moveX;
                anchorY = anchorY + moveY;
                moved = true;
            }
        }
        if (gliding) {
            const double keep = std::exp(-seconds / 0.22);
            velocityX *= keep;
            velocityY *= keep;
            if (std::hypot(velocityX, velocityY) < 12.0) gliding = false;
        }
        if (const double cycle = get("cycle"); cycle != 0.0) {
            phase = std::fmod(phase + cycle * seconds * 0.35, 1.0);
            moved = true;
        }
        if (moved) touch();
        return moved;
    }

    /// True while something moves by itself: the image is then not refined, only drawn again.
    [[nodiscard]] bool animating() const {
        const auto& s = state();
        if (gliding || get("cycle") != 0.0) return true;
        if (solid()) return get("spin") != 0.0 || std::abs(s.logDistanceGoal - s.logDistance) > 1.0e-4;
        return std::abs(s.logHeightGoal - s.logHeight) > 1.0e-4;
    }

    [[nodiscard]] double halfHeight() const { return std::exp(state().logHeight); }
    [[nodiscard]] double distance() const { return std::exp(state().logDistance); }
    [[nodiscard]] DD centreX() const { return state().x; }
    [[nodiscard]] DD centreY() const { return state().y; }
    /// How the image is iterated: the refined one, or the draft shown while something moves.
    [[nodiscard]] Precision precision(bool draft = false) const {
        return solid() ? Precision::single : choosePrecision(current, get("power"), halfHeight(), hasDouble, draft);
    }
    /// What a pixel of the draft may cost, in units that only compare views of the same fractal.
    [[nodiscard]] double work() const { return std::max(get("iterations"), 1.0) * (precision(true) == Precision::single ? 1.0 : 2.0); }
    /// How many times larger than the whole set the image is.
    [[nodiscard]] double magnification() const { return solid() ? 3.0 / distance() : 1.5 / halfHeight(); }

    /// The point of the plane under a pixel of the window.
    [[nodiscard]] std::pair<DD, DD> pointAt(double x, double y) const {
        const double h = halfHeight();
        return {state().x + DD{(x - width * 0.5) / (height * 0.5) * h}, state().y - DD{(y - height * 0.5) / (height * 0.5) * h}};
    }

    /// The reference orbit of the view, iterated again only when what it depends on changed. Null when not needed.
    [[nodiscard]] const ReferenceOrbit* reference() {
        if (precision(true) != Precision::perturbation) return nullptr;
        const auto& s = state();
        const bool julia = current == Kind::julia;
        const int iterations = static_cast<int>(get("iterations"));
        const OrbitKey key{julia, s.x, s.y, get("cx"), get("cy"), iterations};
        // The offsets of c reach the corners of the window. The tables of linear steps hold for a range of zooms.
        const double extent = julia ? 0.0 : halfHeight() * std::hypot(width / height, 1.0) * 1.01;
        const bool moved = !(key == orbitKey) || orbit.points.empty();
        if (moved) {
            orbit = julia ? referenceOrbit(DD{key.cx}, DD{key.cy}, s.x, s.y, iterations) : referenceOrbit(s.x, s.y, DD{}, DD{}, iterations);
            orbitKey = key;
        }
        if (moved || extent > linearExtent || extent < linearExtent * 0.25) {
            linearExtent = extent * 1.5;
            draftSteps = linearSteps(orbit, linearExtent, draftLinearTolerance);
            fineSteps = linearSteps(orbit, linearExtent);
            ++orbitChanges;
        }
        return &orbit;
    }
    /// The linear steps along that orbit, for the draft and for the refined image.
    [[nodiscard]] const LinearSteps& draftLinearSteps() const { return draftSteps; }
    [[nodiscard]] const LinearSteps& fineLinearSteps() const { return fineSteps; }
    [[nodiscard]] std::uint64_t referenceRevision() const { return orbitChanges; }

    /// The block of the shaders for an image of `drawnWidth` by `drawnHeight` pixels.
    [[nodiscard]] GpuFrame frame(std::uint32_t drawnWidth, std::uint32_t drawnHeight, int sample, double seconds, std::uint32_t referenceLength, bool draft) const {
        const auto& s = state();
        const auto f = [](double value) { return static_cast<float>(value); };
        GpuFrame g;
        g.size = {f(drawnWidth), f(drawnHeight), 1.0F / f(drawnWidth), 1.0F / f(drawnHeight)};
        g.window = {f(width), f(height), f(drawnHeight / height), f(seconds)};
        const bool julia = current == Kind::julia || current == Kind::phoenix;
        g.mode = {static_cast<std::int32_t>(current), static_cast<std::int32_t>(get("iterations")), sample,
                  (get("smooth") != 0.0 ? flagSmooth : 0) | (julia ? flagJulia : 0)};
        const double h = halfHeight();
        g.view = {f(s.x.value()), f(s.y.value()), f(h), f(width / height)};
        const auto bits = [](double value) {
            const auto whole = std::bit_cast<std::uint64_t>(value);
            return std::pair{static_cast<std::uint32_t>(whole & 0xffffffffULL), static_cast<std::uint32_t>(whole >> 32U)};
        };
        const auto [xLow, xHigh] = bits(s.x.value());
        const auto [yLow, yHigh] = bits(s.y.value());
        const auto [hLow, hHigh] = bits(h);
        g.centreBits = {xLow, xHigh, yLow, yHigh};
        g.scaleBits = {hLow, hHigh, referenceLength, static_cast<std::uint32_t>(precision(draft))};
        g.shape = {f(std::max(get("power"), 2.0)), f(get("cx")), f(get("cy")), f(get("px"))};
        g.shape2 = {f(get("scale")), f(get("fold")), f(radians(get("angle1"))), f(radians(get("angle2")))};
        g.extra = {f(get("cz")), f(get("cw")), f(get("twist")), f(get("relax"))};
        g.colour = {f(get("density")), f(std::fmod(get("offset") + phase, 1.0)), f(get("interior")), 65536.0F};
        const Basis basis = camera();
        const double fov = solid() ? radians(get("fov")) : 1.0;
        g.eye = {f(basis.eye.x), f(basis.eye.y), f(basis.eye.z), f(std::tan(fov * 0.5))};
        g.right = {f(basis.right.x), f(basis.right.y), f(basis.right.z), f(get("aperture") * 0.03 * distance())};
        g.up = {f(basis.up.x), f(basis.up.y), f(basis.up.z), f(distance())};
        g.forward = {f(basis.forward.x), f(basis.forward.y), f(basis.forward.z), f(solid() ? get("detail") : 1.0)};
        const double azimuth = radians(get("lightAzimuth")) + s.yaw, elevation = radians(get("lightElevation"));
        g.light = {f(std::cos(elevation) * std::sin(azimuth)), f(std::sin(elevation)), f(std::cos(elevation) * std::cos(azimuth)), f(get("occlusion"))};
        g.air = {f(get("fog")), f(get("glow")), f(get("shadows")), 0.0F};
        return g;
    }

    /// Everything the page shows of the scene, as JSON.
    [[nodiscard]] std::string describe() const {
        const auto& s = state();
        const auto& kindSpec = spec(current);
        std::string json = std::format(R"({{"kind":"{}","palette":"{}","values":{{)", kindSpec.id, palettes()[s.palette].id);
        for (std::size_t i = 0; i < kindSpec.params.size(); ++i) json += std::format(R"({}"{}":{})", i == 0 ? "" : ",", kindSpec.params[i].key, s.values[i]);
        json += "}}";
        return json;
    }

   private:
    struct State {
        std::vector<double> values;
        std::size_t palette{0};
        DD x{}, y{};
        double logHeight{0}, logHeightGoal{0};
        double yaw{0.6}, pitch{0.35};
        double logDistance{1}, logDistanceGoal{1};
        Vec3 target{};
    };
    struct Basis {
        Vec3 eye, right, up, forward;
    };
    struct OrbitKey {
        bool julia{false};
        DD x{}, y{};
        double cx{0}, cy{0};
        int iterations{0};
        bool operator==(const OrbitKey&) const = default;
    };

    [[nodiscard]] static constexpr double radians(double degrees) { return degrees * std::numbers::pi / 180.0; }
    [[nodiscard]] State& state() { return states[static_cast<std::size_t>(current)]; }
    [[nodiscard]] const State& state() const { return states[static_cast<std::size_t>(current)]; }
    void touch() { ++changes; }

    void limitDepth() {
        auto& s = state();
        if (solid()) return;
        const double floor = std::log(deepest(current, get("power"), hasDouble));
        s.logHeightGoal = std::max(s.logHeightGoal, floor);
        s.logHeight = std::max(s.logHeight, floor);
    }

    static void apply(State& state, const Preset& preset) {
        const auto& params = spec(preset.kind).params;
        for (const auto& [key, value] : preset.values)
            for (std::size_t i = 0; i < params.size(); ++i)
                if (params[i].key == key) state.values[i] = std::clamp(value, params[i].min, params[i].max);
        if (!preset.palette.empty()) state.palette = paletteIndex(preset.palette);
        state.x = parseDD(preset.x).value_or(DD{});
        state.y = parseDD(preset.y).value_or(DD{});
        state.logHeight = state.logHeightGoal = std::log(preset.halfHeight);
        state.yaw = preset.yaw;
        state.pitch = preset.pitch;
        state.logDistance = state.logDistanceGoal = std::log(preset.distance);
        state.target = {};
    }

    [[nodiscard]] Basis camera() const {
        const auto& s = state();
        const double d = distance();
        const Vec3 eye = s.target + Vec3{std::cos(s.pitch) * std::sin(s.yaw), std::sin(s.pitch), std::cos(s.pitch) * std::cos(s.yaw)} * d;
        const Vec3 forward = normalize(s.target - eye);
        const Vec3 right = normalize(cross(forward, Vec3{0, 1, 0}));
        return {eye, right, cross(right, forward), forward};
    }

    std::array<State, kindCount> states{};
    Kind current{Kind::mandelbrot};
    double width{1280}, height{720};
    bool hasDouble{false};
    std::uint64_t changes{1};
    std::uint64_t paletteChanges{1};
    // The point the wheel zooms about, and where it is in the window.
    DD anchorX{}, anchorY{};
    double offsetX{0}, offsetY{0};
    bool anchored{false};
    double velocityX{0}, velocityY{0};
    bool gliding{false};
    double phase{0};
    ReferenceOrbit orbit;
    OrbitKey orbitKey{};
    LinearSteps draftSteps, fineSteps;
    double linearExtent{0};
    std::uint64_t orbitChanges{0};
};

/// The catalogue as JSON: what the page builds its gallery and its controls from.
[[nodiscard]] inline std::string describeCatalog() {
    const auto quote = [](std::string_view text) {
        std::string quoted{"\""};
        for (const char c : text) {
            if (c == '"' || c == '\\') quoted += '\\';
            quoted += c;
        }
        return quoted + '"';
    };
    std::string json = R"({"kinds":[)";
    for (const auto& kind : catalog()) {
        json += std::format(R"({}{{"id":{},"name":{},"formula":{},"summary":{},"solid":{},"params":[)", kind.kind == Kind::mandelbrot ? "" : ",", quote(kind.id),
                            quote(kind.name), quote(kind.formula), quote(kind.summary), isSolid(kind.kind));
        bool first = true;
        for (const auto& param : kind.params) {
            json += std::format(R"({}{{"key":{},"label":{},"group":{},"min":{},"max":{},"initial":{},"step":{},"log":{},"toggle":{}}})", first ? "" : ",",
                                quote(param.key), quote(param.label), quote(param.group), param.min, param.max, param.initial, param.step, param.logarithmic,
                                param.toggle);
            first = false;
        }
        json += R"(],"presets":[)";
        first = true;
        for (const auto& preset : presets())
            if (preset.kind == kind.kind) {
                json += std::format(R"({}{{"id":{},"name":{}}})", first ? "" : ",", quote(preset.id), quote(preset.name));
                first = false;
            }
        json += "]}";
    }
    json += R"(],"palettes":[)";
    bool first = true;
    for (const auto& palette : palettes()) {
        json += std::format(R"({}{{"id":{},"name":{},"colours":[)", first ? "" : ",", quote(palette.id), quote(palette.name));
        const auto swatch = paletteSwatch(palette);
        for (std::size_t i = 0; i < swatch.size(); ++i) json += std::format("{}{}", i == 0 ? "" : ",", quote(swatch[i]));
        json += "]}";
        first = false;
    }
    return json + "]}";
}

}  // namespace fractal

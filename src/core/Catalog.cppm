// What can be explored: the fractals, their parameters with their ranges, and remarkable places. The interface builds its
// controls from this description, so a new parameter needs no change of the page.
export module fractal:catalog;

import std;

export namespace fractal {

enum class Kind : int {
    mandelbrot,
    julia,
    burningShip,
    tricorn,
    phoenix,
    newton,
    mandelbulb,
    mandelbox,
    quaternion,
    menger,
    sierpinski,
    kaleidoscope,
};
inline constexpr int kindCount = 12;
inline constexpr int firstSolid = static_cast<int>(Kind::mandelbulb);

[[nodiscard]] constexpr bool isSolid(Kind kind) { return static_cast<int>(kind) >= firstSolid; }

/// One adjustable number. `curve` says how a slider spreads it: logarithmic for what spans decades.
struct ParamSpec {
    std::string_view key;
    std::string_view label;
    std::string_view group;
    double min{0};
    double max{1};
    double initial{0};
    double step{0};  ///< 0: continuous.
    bool logarithmic{false};
    bool toggle{false};
};

struct KindSpec {
    Kind kind;
    std::string_view id;
    std::string_view name;
    std::string_view formula;
    std::string_view summary;
    std::vector<ParamSpec> params;
};

/// A place worth seeing. A plane place gives its centre in decimal, with as many digits as its depth needs.
struct Preset {
    Kind kind;
    std::string_view id;
    std::string_view name;
    std::string_view x{"0"};
    std::string_view y{"0"};
    double halfHeight{1.5};
    std::string_view palette{};
    std::vector<std::pair<std::string_view, double>> values{};
    // A solid place: where the camera stands.
    double yaw{0.6}, pitch{0.35}, distance{3.0};
};

namespace detail {

inline void addColour(std::vector<ParamSpec>& params, double density) {
    params.push_back({"density", "Density", "Colour", 0.05, 16.0, density, 0, true});
    params.push_back({"offset", "Offset", "Colour", 0.0, 1.0, 0.0});
    params.push_back({"cycle", "Cycling", "Colour", 0.0, 1.0, 0.0});
}

inline std::vector<ParamSpec> plane(std::vector<ParamSpec> own, double iterations, double density = 1.0) {
    std::vector<ParamSpec> params;
    params.push_back({"iterations", "Iterations", "Shape", 16, 20000, iterations, 1, true});
    params.insert(params.end(), own.begin(), own.end());
    addColour(params, density);
    params.push_back({"smooth", "Smooth bands", "Colour", 0, 1, 1, 1, false, true});
    params.push_back({"interior", "Interior glow", "Colour", 0.0, 1.0, 0.0});
    return params;
}

inline std::vector<ParamSpec> solid(std::vector<ParamSpec> own, double density = 1.0) {
    std::vector<ParamSpec> params = std::move(own);
    params.push_back({"detail", "Detail", "Shape", 0.25, 4.0, 1.0, 0, true});
    addColour(params, density);
    params.push_back({"lightAzimuth", "Light azimuth", "Light", -180, 180, 40});
    params.push_back({"lightElevation", "Light elevation", "Light", 5, 85, 50});
    params.push_back({"shadows", "Soft shadows", "Light", 0, 1, 1, 1, false, true});
    params.push_back({"occlusion", "Ambient occlusion", "Light", 0.0, 1.0, 0.7});
    params.push_back({"glow", "Glow", "Light", 0.0, 1.0, 0.25});
    params.push_back({"fog", "Fog", "Light", 0.0, 1.0, 0.15});
    params.push_back({"fov", "Field of view", "Camera", 20, 100, 50});
    params.push_back({"aperture", "Depth of field", "Camera", 0.0, 1.0, 0.0});
    params.push_back({"spin", "Auto rotation", "Camera", -1.0, 1.0, 0.0});
    return params;
}

}  // namespace detail

[[nodiscard]] inline const std::vector<KindSpec>& catalog() {
    static const std::vector<KindSpec> kinds{
        {Kind::mandelbrot, "mandelbrot", "Mandelbrot", "z → zᵖ + c", "The set of every c whose orbit stays bounded. Zooms to 10²⁷ by perturbation.",
         detail::plane({{"power", "Power", "Shape", 2, 8, 2, 1}}, 500)},
        {Kind::julia, "julia", "Julia", "z → zᵖ + c, c fixed", "One set for each constant c: drag the pad to travel through them.",
         detail::plane({{"power", "Power", "Shape", 2, 8, 2, 1},
                        {"cx", "c real", "Constant", -2.0, 2.0, -0.8},
                        {"cy", "c imaginary", "Constant", -2.0, 2.0, 0.156}},
                       400)},
        {Kind::burningShip, "burning-ship", "Burning Ship", "z → (|Re z| − i|Im z|)ᵖ + c", "Absolute values fold the plane: ships, masts and rigging.",
         detail::plane({{"power", "Power", "Shape", 2, 8, 2, 1}}, 500)},
        {Kind::tricorn, "tricorn", "Tricorn", "z → conj(z)ᵖ + c", "The Mandelbar: a conjugate at each step gives three-fold symmetry.",
         detail::plane({{"power", "Power", "Shape", 2, 8, 2, 1}}, 400)},
        {Kind::phoenix, "phoenix", "Phoenix", "zₙ₊₁ = zₙ² + c + p·zₙ₋₁", "A Julia set with memory: the previous point weighs on the next.",
         detail::plane({{"cx", "c real", "Constant", -2.0, 2.0, 0.5667},
                        {"cy", "c imaginary", "Constant", -2.0, 2.0, 0.0},
                        {"px", "Memory p", "Constant", -1.0, 1.0, -0.5}},
                       300)},
        {Kind::newton, "newton", "Newton", "z → z − a·(zᵖ − 1)/(p·zᵖ⁻¹)", "Basins of attraction of the roots of unity under Newton's method.",
         detail::plane({{"power", "Roots", "Shape", 3, 8, 3, 1}, {"relax", "Relaxation a", "Shape", 0.5, 1.9, 1.0}}, 80, 0.6)},
        {Kind::mandelbulb, "mandelbulb", "Mandelbulb", "v → vᵖ + c in spherical coordinates", "The Mandelbrot set's best known cousin in space.",
         detail::solid({{"power", "Power", "Shape", 2, 12, 8},
                        {"iterations", "Iterations", "Shape", 3, 20, 9, 1}})},
        {Kind::mandelbox, "mandelbox", "Mandelbox", "v → s·ballFold(boxFold(v)) + c", "Folds of a box and of a sphere, scaled: architecture without an architect.",
         detail::solid({{"scale", "Scale", "Shape", -3.0, 3.5, 2.6},
                        {"fold", "Sphere fold", "Shape", 0.1, 1.0, 0.5},
                        {"iterations", "Iterations", "Shape", 4, 22, 13, 1}},
                       0.7)},
        {Kind::quaternion, "quaternion", "Quaternion Julia", "q → q² + c in four dimensions", "A slice through a Julia set of quaternions.",
         detail::solid({{"cx", "c₁", "Constant", -1.0, 1.0, -0.2},
                        {"cy", "c₂", "Constant", -1.0, 1.0, 0.6},
                        {"cz", "c₃", "Constant", -1.0, 1.0, 0.2},
                        {"cw", "c₄", "Constant", -1.0, 1.0, 0.2},
                        {"iterations", "Iterations", "Shape", 4, 20, 11, 1}})},
        {Kind::menger, "menger", "Menger sponge", "remove the cross of every cube", "Infinite surface, no volume: a cube carved for ever.",
         detail::solid({{"iterations", "Iterations", "Shape", 1, 9, 5, 1},
                        {"twist", "Twist", "Shape", -1.0, 1.0, 0.0}},
                       0.8)},
        {Kind::sierpinski, "sierpinski", "Sierpiński tetrahedron", "fold towards the four vertices", "The triangle of Sierpiński, raised to space.",
         detail::solid({{"iterations", "Iterations", "Shape", 1, 18, 11, 1},
                        {"scale", "Scale", "Shape", 1.6, 2.4, 2.0}},
                       0.8)},
        {Kind::kaleidoscope, "kaleidoscope", "Kaleidoscopic IFS", "fold, rotate, scale, repeat", "Mirror folds between two rotations: an endless family of crystals.",
         detail::solid({{"iterations", "Iterations", "Shape", 4, 20, 12, 1},
                        {"scale", "Scale", "Shape", 1.3, 2.6, 2.0},
                        {"angle1", "First rotation", "Shape", -180, 180, 28},
                        {"angle2", "Second rotation", "Shape", -180, 180, 51}},
                       0.9)},
    };
    return kinds;
}

[[nodiscard]] inline const KindSpec& spec(Kind kind) { return catalog()[static_cast<std::size_t>(kind)]; }

[[nodiscard]] inline std::optional<Kind> kindOf(std::string_view id) {
    for (const auto& entry : catalog())
        if (entry.id == id) return entry.kind;
    return std::nullopt;
}

[[nodiscard]] inline const std::vector<Preset>& presets() {
    static const std::vector<Preset> places{
        {Kind::mandelbrot, "home", "The whole set", "-0.6", "0", 1.35, "ocean", {{"iterations", 500}}},
        {Kind::mandelbrot, "seahorse", "Seahorse valley", "-0.743643887037158704752191506114774", "0.131825904205311970493132056385139", 2.4e-4, "ember",
         {{"iterations", 1500}, {"density", 1.6}}},
        {Kind::mandelbrot, "seahorse-deep", "Seahorse abyss, 10¹⁶", "-0.743643887037158704752191506114774", "0.131825904205311970493132056385139", 6e-17,
         "aurora", {{"iterations", 12000}, {"density", 3.0}}},
        {Kind::mandelbrot, "elephant", "Elephant valley", "0.2855", "0.0125", 0.0042, "ocean", {{"iterations", 1500}, {"density", 1.4}}},
        {Kind::mandelbrot, "spiral", "Triple spiral", "-0.0452407411", "0.9868162204352258", 4.5e-8, "orchid", {{"iterations", 2500}, {"density", 2.2}}},
        {Kind::mandelbrot, "minibrot", "A distant copy", "-1.7687788000445696277354803903464", "0.0017389099389892680717488946062058", 1.6e-10, "ember", {{"iterations", 3000}, {"density", 2.0}}},
        {Kind::mandelbrot, "hidden", "A copy hidden at 10¹⁴", "-0.74364388703715887077806454349364", "0.13182590420531229282109735487477", 4.0e-15,
         "ocean", {{"iterations", 6000}, {"density", 3.0}}},
        {Kind::mandelbrot, "abyss", "Abyss, 10²⁴", "-0.743643887037158704752191506114774", "0.131825904205311970493132056385139", 4.0e-24, "orchid",
         {{"iterations", 20000}, {"density", 6.0}}},
        {Kind::julia, "home", "Dendrite and islands", "0", "0", 1.5, "ember", {{"cx", -0.8}, {"cy", 0.156}}},
        {Kind::julia, "rabbit", "Douady's rabbit", "0", "0", 1.5, "orchid", {{"cx", -0.123}, {"cy", 0.745}}},
        {Kind::julia, "dragon", "Dragon", "0", "0", 1.5, "ocean", {{"cx", 0.36}, {"cy", 0.1}}},
        {Kind::julia, "galaxy", "Spiral galaxies", "0", "0", 1.4, "aurora", {{"cx", -0.7269}, {"cy", 0.1889}, {"iterations", 900}}},
        {Kind::julia, "lightning", "Lightning", "0", "0", 1.5, "ice", {{"cx", 0.0}, {"cy", 1.0}, {"iterations", 600}}},
        {Kind::burningShip, "home", "The fleet", "-0.5", "0.5", 1.6, "ember", {}},
        {Kind::burningShip, "ship", "The ship", "-1.762", "0.028", 0.045, "ember", {{"iterations", 900}}},
        {Kind::burningShip, "masts", "Masts and rigging", "-1.7716", "0.0423", 0.0045, "ice", {{"iterations", 1500}, {"density", 1.8}}},
        {Kind::tricorn, "home", "The tricorn", "-0.2", "0", 2.0, "orchid", {}},
        {Kind::phoenix, "home", "The phoenix", "0", "0", 1.4, "ember", {}},
        {Kind::newton, "home", "Three basins", "0", "0", 1.6, "prism", {{"power", 3}}},
        {Kind::newton, "five", "Five basins", "0", "0", 1.6, "prism", {{"power", 5}}},
        {Kind::newton, "relaxed", "Over-relaxed", "0", "0", 1.2, "prism", {{"power", 3}, {"relax", 1.75}, {"iterations", 200}, {"density", 0.35}}},
        {Kind::mandelbulb, "home", "The bulb", "0", "0", 1.5, "ember", {}, 0.7, 0.35, 3.3},
        {Kind::mandelbulb, "canyon", "Canyon", "0", "0", 1.5, "aurora", {{"power", 8}, {"detail", 1.6}}, 1.9, 0.12, 1.32},
        {Kind::mandelbulb, "soft", "Power three", "0", "0", 1.5, "orchid", {{"power", 3}}, 0.4, 0.5, 3.2},
        {Kind::mandelbox, "home", "The box", "0", "0", 1.5, "ice", {}, 0.65, 0.4, 16.0},
        {Kind::mandelbox, "inside", "Cathedral", "0", "0", 1.5, "ember", {{"scale", -1.8}, {"fold", 0.55}}, 0.5, 0.3, 5.2},
        {Kind::quaternion, "home", "A slice of four dimensions", "0", "0", 1.5, "orchid", {}, 0.6, 0.3, 3.2},
        {Kind::menger, "home", "The sponge", "0", "0", 1.5, "ice", {}, 0.65, 0.42, 3.6},
        {Kind::menger, "twisted", "Twisted", "0", "0", 1.5, "aurora", {{"twist", 0.35}}, 0.65, 0.42, 3.6},
        {Kind::sierpinski, "home", "The tetrahedron", "0", "0", 1.5, "sunset", {{"density", 1.7}, {"offset", 0.12}}, 2.3, 0.25, 3.4},
        {Kind::kaleidoscope, "home", "Crystal", "0", "0", 1.5, "aurora", {}, 0.6, 0.35, 3.8},
        {Kind::kaleidoscope, "coral", "Coral", "0", "0", 1.5, "ember", {{"angle1", 62}, {"angle2", -24}, {"scale", 1.85}}, 0.6, 0.35, 4.2},
    };
    return places;
}

}  // namespace fractal

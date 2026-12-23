// The tests of the core. Each check prints what failed; the program's status is the number of failures.
import std;
import fractal;

namespace {

int failures = 0;

void check(bool condition, std::string_view what, std::source_location where = std::source_location::current()) {
    if (condition) return;
    ++failures;
    std::println(std::cerr, "{}:{}: {}", where.file_name(), where.line(), what);
}

using fractal::DD;

void doubleDouble() {
    // 1 + 2^-80 is not a double; it is a double-double.
    const DD tiny{std::ldexp(1.0, -80)};
    const DD sum = DD{1.0} + tiny;
    check(sum.hi == 1.0 && sum.lo == tiny.hi, "a sum keeps what a double loses");
    check((sum - DD{1.0}) == tiny, "and gives it back");

    // (1 + e)^2 = 1 + 2e + e^2, whose middle term a double would drop.
    const DD square = fractal::sqr(sum);
    check(square.hi == 1.0 && std::abs(square.lo - 2.0 * tiny.hi) < 1.0e-40, "a square keeps its cross term");

    const DD third = DD{1.0} / DD{3.0};
    const DD one = third * DD{3.0};
    check(std::abs((one - DD{1.0}).value()) < 1.0e-31, "a third, three times, is one to 31 digits");

    const auto parsed = fractal::parseDD("-0.743643887037158704752191506114774");
    check(parsed.has_value(), "a long decimal is read");
    if (parsed) {
        check(parsed->hi == -0.743643887037158704752191506114774, "its high part is the nearest double");
        check(parsed->lo != 0.0, "its low part holds the digits beyond");
        const auto text = fractal::formatDD(*parsed, 31);
        check(text.starts_with("-0.7436438870371587047521915061"), "and written back: " + text);
        const auto again = fractal::parseDD(text);
        check(again && std::abs((*again - *parsed).value()) < 1.0e-30, "a written number reads back the same");
    }
    check(fractal::parseDD("1.5e-20").transform([](DD v) { return std::abs(v.hi - 1.5e-20) < 1.0e-35; }).value_or(false), "an exponent is read");
    check(fractal::parseDD("2").transform([](DD v) { return v.hi == 2.0 && v.lo == 0.0; }).value_or(false), "an integer is read");
    check(!fractal::parseDD("").has_value() && !fractal::parseDD("abc").has_value() && !fractal::parseDD("1.2x").has_value(), "what is not a number is refused");
    check(fractal::formatDD(DD{0.0}) == "0" && fractal::formatDD(DD{1.0}) == "1" && fractal::formatDD(DD{-2.5}) == "-2.5", "short numbers are written short");
    check(fractal::formatDD(DD{1000.0}) == "1000" && fractal::formatDD(DD{0.05}, 6) == "0.05" && fractal::formatDD(DD{1234.5}) == "1234.5", "without an exponent while that is readable");
    check(fractal::formatDD(DD{1.5e-9}, 6) == "1.5e-9" && fractal::formatDD(DD{2.0e12}) == "2e12", "with one beyond");
    check(fractal::formatDD(DD{0.9999999}, 3) == "1" && fractal::formatDD(DD{999.96}, 4) == "1000", "a rounding carries to the left");
}

void perturbation() {
    // A view of the seahorse valley 10^-20 high: a double no longer tells its pixels apart, a float even less.
    const DD cx = *fractal::parseDD("-0.743643887037158704752191506114774");
    const DD cy = *fractal::parseDD("0.131825904205311970493132056385139");
    const int iterations = 10000;
    const auto orbit = fractal::referenceOrbit(cx, cy, DD{}, DD{}, iterations);
    check(orbit.length() > 100, "the reference orbit of a deep point is long");

    // The tables of linear steps: the same escapes, for a fraction of the turns.
    const auto linear = fractal::linearSteps(orbit, 1.0e-20);
    const auto coarse = fractal::linearSteps(orbit, 1.0e-20, fractal::draftLinearTolerance);
    check(linear.levels() > 8 && linear.steps.size() == linear.firsts.back(), "a long orbit has steps of hundreds of iterations");
    int jumped = 0, singleJumped = 0;
    std::int64_t turns = 0, jumpedTurns = 0;

    int same = 0, single = 0, total = 0;
    int lowest = iterations, highest = 0;
    for (int j = -6; j <= 6; ++j)
        for (int i = -6; i <= 6; ++i) {
            const double ex = i * 1.0e-21, ey = j * 1.0e-21;
            const int direct = fractal::directEscape(cx + DD{ex}, cy + DD{ey}, DD{}, DD{}, iterations);
            ++total;
            if (std::abs(direct - fractal::perturbedEscape<double>(orbit, ex, ey, false, iterations, {}, &turns)) <= 1) ++same;
            if (std::abs(direct - fractal::perturbedEscape<double>(orbit, ex, ey, false, iterations, linear, &jumpedTurns)) <= 1) ++jumped;
            if (std::abs(direct - fractal::perturbedEscape<float>(orbit, static_cast<float>(ex), static_cast<float>(ey), false, iterations, coarse)) <= 1) ++singleJumped;
            if (std::abs(direct - fractal::perturbedEscape<float>(orbit, static_cast<float>(ex), static_cast<float>(ey), false, iterations)) <= 1) ++single;
            lowest = std::min(lowest, direct);
            highest = std::max(highest, direct);
        }
    // The orbits are chaotic after nine thousand steps: offsets in doubles follow them, offsets in floats mostly do.
    check(same >= total * 97 / 100, std::format("perturbation in doubles agrees with a direct iteration in double-double ({} of {})", same, total));
    check(single >= total * 70 / 100, std::format("perturbation in floats agrees for most pixels ({} of {})", single, total));
    check(jumped >= total * 93 / 100, std::format("linear steps in doubles change few pixels ({} of {})", jumped, total));
    check(singleJumped >= total * 70 / 100, std::format("linear steps in floats are as good as floats are ({} of {})", singleJumped, total));
    check(jumpedTurns * 2 < turns, std::format("and they save most of the turns ({} instead of {})", jumpedTurns, turns));
    check(highest > lowest, "the pixels of that view do differ");

    // The same view iterated with doubles alone: every pixel is the centre.
    const int centre = fractal::directEscape(DD{cx.hi}, DD{cy.hi}, DD{}, DD{}, iterations);
    const int corner = fractal::directEscape(DD{cx.hi + 3.0e-21}, DD{cy.hi + 3.0e-21}, DD{}, DD{}, iterations);
    check(centre == corner, "doubles cannot separate these pixels: this is what perturbation is for");

    // A reference that escapes at once: every pixel rebases and still agrees.
    const auto outside = fractal::referenceOrbit(DD{0.5}, DD{0.5}, DD{}, DD{}, 500);
    check(outside.escaped && outside.length() < 20, "an outer reference escapes");
    for (int i = 0; i < 5; ++i) {
        const double ex = -0.9 - i * 0.07, ey = -0.45;
        const int direct = fractal::directEscape(DD{0.5 + ex}, DD{0.5 + ey}, DD{}, DD{}, 500);
        const int perturbed = fractal::perturbedEscape<float>(outside, static_cast<float>(ex), static_cast<float>(ey), false, 500);
        check(std::abs(direct - perturbed) <= 1, std::format("a pixel far from an escaped reference: {} and {}", direct, perturbed));
    }

    // A Julia set: the pixel is the starting point.
    const DD jx{0.3}, jy{0.2};
    const auto julia = fractal::referenceOrbit(DD{-0.8}, DD{0.156}, jx, jy, 600);
    for (int i = -2; i <= 2; ++i) {
        const double ex = i * 1.0e-9;
        const int direct = fractal::directEscape(DD{-0.8}, DD{0.156}, jx + DD{ex}, jy, 600);
        const int perturbed = fractal::perturbedEscape<double>(julia, ex, 0.0, true, 600);
        check(std::abs(direct - perturbed) <= 1, std::format("a Julia pixel: {} and {}", direct, perturbed));
    }
}

void precision() {
    using fractal::Kind;
    using fractal::Precision;
    check(fractal::choosePrecision(Kind::mandelbrot, 2, 1.0, false) == Precision::single, "the whole set is drawn with floats");
    check(fractal::choosePrecision(Kind::mandelbrot, 2, 1.0e-6, false) == Precision::perturbation, "without doubles, a Mandelbrot view is perturbed as soon as floats fail");
    check(fractal::choosePrecision(Kind::mandelbrot, 2, 1.0e-6, true) == Precision::twice && fractal::choosePrecision(Kind::mandelbrot, 2, 1.0e-6, true, true) == Precision::perturbation,
          "with doubles, only its draft is");
    check(fractal::choosePrecision(Kind::mandelbrot, 2, 1.0e-16, true) == Precision::perturbation, "beyond doubles, all of it is");
    check(fractal::choosePrecision(Kind::mandelbrot, 3, 1.0e-6, true) == Precision::twice, "another power has no perturbation here: doubles");
    check(fractal::choosePrecision(Kind::burningShip, 2, 1.0e-6, false) == Precision::single, "and floats when the device has no doubles");
    check(fractal::deepest(Kind::julia, 2, false) == fractal::perturbationLimit, "a quadratic Julia set goes as deep as double-double");
    check(fractal::deepest(Kind::newton, 3, true) == fractal::twiceLimit, "doubles stop near 10^-13");
}

void scene() {
    fractal::Scene scene;
    scene.resize(1000, 500);
    check(scene.kind() == fractal::Kind::mandelbrot && !scene.solid(), "the first fractal is the Mandelbrot set");
    check(scene.get("iterations") == 500, "with its own iterations");
    check(scene.set("iterations", 1.0e9) && scene.get("iterations") == 20000, "a value is brought into its range");
    check(!scene.set("no-such-parameter", 1) && !scene.set("power", std::nan("")), "an unknown parameter or a NaN is refused");
    check(scene.set("power", 2.6) && scene.get("power") == 3, "a stepped value is rounded");
    scene.set("power", 2);

    // The wheel zooms about the pointer: the point under it stays there.
    const auto before = scene.pointAt(800, 100);
    auto revision = scene.revision();
    scene.zoom(800, 100, 6);
    check(scene.animating(), "a wheel starts a movement");
    for (int i = 0; i < 400 && scene.animating(); ++i) scene.advance(1.0 / 60.0);
    check(!scene.animating(), "which ends");
    check(scene.revision() != revision, "and changed the image");
    const auto after = scene.pointAt(800, 100);
    check(std::abs((after.first - before.first).value()) < 1.0e-9 && std::abs((after.second - before.second).value()) < 1.0e-9, "the point under the pointer did not move");
    check(scene.halfHeight() < 0.3, "and the view is smaller");

    // A drag moves the plane by as much as the pointer.
    const auto grabbed = scene.pointAt(500, 250);
    scene.drag(100, -40, 0.016);
    const auto moved = scene.pointAt(600, 210);
    check(std::abs((moved.first - grabbed.first).value()) < 1.0e-12 && std::abs((moved.second - grabbed.second).value()) < 1.0e-12, "the plane follows the pointer");
    scene.release();
    check(scene.animating(), "a fast drag glides on");
    for (int i = 0; i < 600 && scene.animating(); ++i) scene.advance(1.0 / 60.0);
    check(!scene.animating(), "and comes to rest");

    // A zoom stops where precision does, and the tier follows the depth.
    for (int i = 0; i < 400; ++i) scene.zoom(500, 250, 10);
    for (int i = 0; i < 4000 && scene.animating(); ++i) scene.advance(1.0 / 30.0);
    check(scene.halfHeight() >= fractal::perturbationLimit * 0.999 && scene.halfHeight() < 1.0e-26, std::format("the deepest view is {}", scene.halfHeight()));
    check(scene.precision() == fractal::Precision::perturbation && scene.reference() != nullptr, "drawn by perturbation");
    const auto orbitRevision = scene.referenceRevision();
    check(scene.reference() != nullptr && scene.referenceRevision() == orbitRevision, "the reference orbit is kept while nothing moved");
    scene.set("power", 3);
    check(scene.halfHeight() >= 1.99e-5, "a power without perturbation comes back up to what floats show");

    check(scene.applyPreset("seahorse") && scene.get("iterations") == 1500, "a place brings its numbers");
    const auto frame = scene.frame(500, 250, 3, 1.5, 0, false);
    check(frame.mode[0] == 0 && frame.mode[1] == 1500 && frame.mode[2] == 3, "the block of the shaders says the kind, the iterations and the sample");
    check(frame.size[0] == 500 && frame.view[3] == 2.0F, "and sizes");
    const double centre = std::bit_cast<double>((std::uint64_t{frame.centreBits[1]} << 32U) | frame.centreBits[0]);
    check(centre == scene.centreX().value(), "the centre crosses as the bits of a double");

    scene.go(*fractal::parseDD("-1.25"), *fractal::parseDD("0.05"), 150);
    check(scene.centreX().value() == -1.25 && std::abs(scene.magnification() - 150) < 1.0e-9 && !scene.animating(), "a place is reached at once");
    scene.applyPreset("seahorse");

    // Each fractal keeps its own state.
    scene.select(fractal::Kind::mandelbulb);
    check(scene.solid() && scene.get("power") == 8, "a solid has its own parameters");
    scene.set("power", 5);
    const double far = scene.distance();
    scene.zoom(0, 0, 5);
    for (int i = 0; i < 400 && scene.animating(); ++i) scene.advance(1.0 / 60.0);
    check(scene.distance() < far, "the wheel brings the camera nearer");
    const auto solid = scene.frame(640, 360, 0, 0, 0, false);
    const double axes = solid.right[0] * solid.forward[0] + solid.right[1] * solid.forward[1] + solid.right[2] * solid.forward[2];
    check(std::abs(axes) < 1.0e-5, "the camera's axes are perpendicular");
    scene.select(fractal::Kind::mandelbrot);
    check(scene.get("iterations") == 1500, "coming back finds the plane as it was left");
    scene.select(fractal::Kind::mandelbulb);
    check(scene.get("power") == 5, "and the solid too");
    check(scene.describe().starts_with(R"({"kind":"mandelbulb","palette":")"), "the scene describes itself");
}

void tables() {
    const auto& all = fractal::catalog();
    check(all.size() == static_cast<std::size_t>(fractal::kindCount), "the catalogue has every kind");
    for (std::size_t i = 0; i < all.size(); ++i) {
        check(static_cast<std::size_t>(all[i].kind) == i, "in the order of the enumeration");
        bool home = false;
        for (const auto& preset : fractal::presets()) home = home || (preset.kind == all[i].kind && preset.id == "home");
        check(home, std::format("{} has a home", all[i].id));
        for (const auto& param : all[i].params)
            check(param.min < param.max && param.initial >= param.min && param.initial <= param.max, std::format("{}.{} starts within its range", all[i].id, param.key));
    }
    for (const auto& preset : fractal::presets()) {
        check(fractal::parseDD(preset.x).has_value() && fractal::parseDD(preset.y).has_value(), std::format("the place {} has a centre", preset.id));
        check(preset.palette.empty() || fractal::palettes()[fractal::paletteIndex(preset.palette)].id == preset.palette, std::format("and a palette that exists: {}", preset.palette));
    }
    const auto json = fractal::describeCatalog();
    check(json.front() == '{' && json.back() == '}' && std::ranges::count(json, '{') == std::ranges::count(json, '}'), "the catalogue is balanced JSON");
    check(json.contains(R"("id":"mandelbox")") && json.contains(R"("palettes":[)"), "with the kinds and the palettes");

    const auto& ocean = fractal::palettes()[0];
    const auto start = fractal::paletteColour(ocean, 0.0), end = fractal::paletteColour(ocean, 1.0);
    check(start.r == end.r && start.g == end.g && start.b == end.b, "a palette is a loop");
    const auto table = fractal::paletteTable(ocean);
    check(table[3] == 255 && table[2] == 0x64, "its table starts at its first stop");
    check(fractal::paletteSwatch(ocean, 4).front() == "#000764", "and so does its swatch");
}

void png() {
    const std::array<std::uint8_t, 16> pixels{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128};
    const auto file = fractal::encodePng(2, 2, pixels);
    check(file.size() > 57 && file[1] == 'P' && file[12] == 'I' && file[13] == 'H', "a PNG starts with its signature and IHDR");
    check(file[16 + 3] == 2 && file[20 + 3] == 2 && file[24] == 8 && file[25] == 6, "which says 2 by 2, 8 bits, RGBA");
    // The CRC of IEND is a constant of the format.
    const auto n = file.size();
    check(file[n - 4] == 0xae && file[n - 3] == 0x42 && file[n - 2] == 0x60 && file[n - 1] == 0x82, "and ends with IEND and its CRC");
    // A picture larger than one stored block.
    const std::vector<std::uint8_t> large(400 * 100 * 4, 7);
    check(fractal::encodePng(400, 100, large).size() > large.size(), "a larger picture is stored in several blocks");
}

}  // namespace

int main() {
    doubleDouble();
    perturbation();
    precision();
    scene();
    tables();
    png();
    if (failures == 0) std::println("All the tests of the core pass.");
    return failures;
}

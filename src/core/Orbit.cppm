// Perturbation. Beyond what a float or a double separates, a pixel is no longer iterated by itself: one reference orbit is
// iterated here with 31 digits, and the GPU iterates how far each pixel's orbit is from it: in doubles where the device
// has them, in floats elsewhere (the image is then a little noisier beyond a few thousand iterations).
// With z = Z + d and c = C + e:  d' = 2·Z·d + d² + e, in which nothing is large minus large.
export module fractal:orbit;

import std;
import :math;

export namespace fractal {

struct ReferenceOrbit {
    /// Z0, Z1, ... as x, y pairs. The last one is the first out of the escape radius, when the orbit escapes.
    std::vector<double> points;
    bool escaped{false};

    [[nodiscard]] std::uint32_t length() const { return static_cast<std::uint32_t>(points.size() / 2); }
};

inline constexpr double referenceEscape = 1.0e6;  ///< Squared radius, beyond the shaders' own.

/// The orbit of z → z² + c from z0, at most `iterations` steps.
[[nodiscard]] inline ReferenceOrbit referenceOrbit(DD cx, DD cy, DD zx, DD zy, int iterations) {
    ReferenceOrbit orbit;
    orbit.points.reserve(static_cast<std::size_t>(iterations + 1) * 2);
    for (int i = 0; i <= iterations; ++i) {
        orbit.points.push_back(zx.value());
        orbit.points.push_back(zy.value());
        if (zx.hi * zx.hi + zy.hi * zy.hi > referenceEscape) {
            orbit.escaped = true;
            break;
        }
        const DD nextX = sqr(zx) - sqr(zy) + cx;
        zy = (zx * zy) * DD{2.0} + cy;
        zx = nextX;
    }
    return orbit;
}

/// Bilinear approximation. While an offset d is small beside Z, d² is lost in rounding and a step is linear: d' = A·d + B·e.
/// Two linear steps make one, so a table of steps of 1, 2, 4, 8... iterations lets a pixel jump over most of its orbit.
/// The entry j of level k goes from the point 1 + j·2^k of the reference, 2^k iterations further.
struct LinearStep {
    double ax{0}, ay{0};  ///< A
    double bx{0}, by{0};  ///< B
    double reach{0};      ///< The step holds for |d| below this.
    double unused{0};     ///< The shaders read vectors of two.
};

struct LinearSteps {
    std::vector<LinearStep> steps;        ///< Level after level.
    std::vector<std::uint32_t> firsts;    ///< Where each level starts in `steps`; one more at the end.
    [[nodiscard]] int levels() const { return firsts.empty() ? 0 : static_cast<int>(firsts.size()) - 1; }
};

inline constexpr double linearTolerance = 0x1p-32;       ///< What a step may neglect, relative to Z.
inline constexpr double draftLinearTolerance = 0x1p-24;  ///< For the draft: what a float neglects anyway.
inline constexpr int linearLevels = 16;             ///< Steps of 32768 iterations at most.
inline constexpr int firstLinearLevel = 1;          ///< Steps shorter than two iterations are not worth a look at the table.

/// The steps along `orbit`, for pixels whose offset e is at most `extent` (0 for a Julia set, whose pixels share c).
[[nodiscard]] inline LinearSteps linearSteps(const ReferenceOrbit& orbit, double extent, double tolerance = linearTolerance) {
    LinearSteps table;
    if (orbit.length() < 3) return table;
    const std::size_t count = orbit.length() - 2;  // from the points 1 to last - 1
    table.steps.reserve(count * 2 + linearLevels);
    table.firsts.push_back(0);
    for (std::size_t j = 0; j < count; ++j) {
        const double x = orbit.points[(j + 1) * 2], y = orbit.points[(j + 1) * 2 + 1];
        const double size = std::sqrt(x * x + y * y);
        // Near its escape the reference is no guide to when a pixel escapes: those steps are taken one by one.
        table.steps.push_back({2.0 * x, 2.0 * y, 1.0, 0.0, size > 2.0 ? 0.0 : size * tolerance, 0.0});
    }
    table.firsts.push_back(static_cast<std::uint32_t>(count));
    for (std::size_t length = count / 2; length > 0 && table.levels() < linearLevels; length /= 2) {
        const std::size_t from = table.firsts[table.firsts.size() - 2];
        for (std::size_t j = 0; j < length; ++j) {
            const LinearStep s = table.steps[from + 2 * j], t = table.steps[from + 2 * j + 1];
            const double sizeA = std::sqrt(s.ax * s.ax + s.ay * s.ay), sizeB = std::sqrt(s.bx * s.bx + s.by * s.by);
            const double second = sizeA > 0.0 ? std::max(0.0, (t.reach - sizeB * extent) / sizeA) : 0.0;
            table.steps.push_back({t.ax * s.ax - t.ay * s.ay, t.ax * s.ay + t.ay * s.ax, t.ax * s.bx - t.ay * s.by + t.bx, t.ax * s.by + t.ay * s.bx + t.by,
                                   std::min(s.reach, second), 0.0});
        }
        table.firsts.push_back(static_cast<std::uint32_t>(table.steps.size()));
    }
    return table;
}

/// What the perturbation shader computes for one pixel, on the CPU: the tests compare it with a direct iteration in
/// double-double. `ex`, `ey` is the pixel's offset from the reference: of c for the Mandelbrot set, of z0 for a Julia set.
/// Returns the iteration of escape, or `iterations`. `Real` is the precision of the offsets: what the device iterates with.
/// `turns`, when given, counts the turns of the loop: what the pixel costs.
template <std::floating_point Real>
[[nodiscard]] int perturbedEscape(const ReferenceOrbit& orbit, Real ex, Real ey, bool julia, int iterations, const LinearSteps& table = {}, std::int64_t* turns = nullptr,
                                  Real bailout = Real{65536}) {
    if (orbit.length() < 2) return 0;
    const std::uint32_t last = orbit.length() - 1;
    const auto point = [&](std::uint32_t index) { return std::pair{static_cast<Real>(orbit.points[index * 2]), static_cast<Real>(orbit.points[index * 2 + 1])}; };
    Real dx = julia ? ex : Real{0}, dy = julia ? ey : Real{0};
    const Real cx = julia ? Real{0} : ex, cy = julia ? Real{0} : ey;
    std::uint32_t m = 0;
    for (int i = 0; i < iterations;) {
        if (turns != nullptr) ++*turns;
        // The longest step that starts here and holds. A longer one never holds where a shorter one does not.
        const LinearStep* jump = nullptr;
        int length = 1;
        if (m > 0) {
            const Real size = std::max(std::abs(dx), std::abs(dy)) * Real(1.4142136);  // the square of a deep offset is nothing in a float
            for (int level = firstLinearLevel; level < table.levels(); ++level) {
                const std::uint32_t from = m - 1;
                if ((from & ((1U << static_cast<unsigned>(level)) - 1U)) != 0U || i + (1 << level) > iterations) break;
                const std::uint32_t entry = table.firsts[static_cast<std::size_t>(level)] + (from >> static_cast<unsigned>(level));
                if (entry >= table.firsts[static_cast<std::size_t>(level) + 1] || size >= static_cast<Real>(table.steps[entry].reach)) break;
                jump = &table.steps[entry];
                length = 1 << level;
            }
        }
        if (jump != nullptr) {
            const Real ax = static_cast<Real>(jump->ax), ay = static_cast<Real>(jump->ay), bx = static_cast<Real>(jump->bx), by = static_cast<Real>(jump->by);
            const Real nx = ax * dx - ay * dy + bx * cx - by * cy;
            dy = ax * dy + ay * dx + bx * cy + by * cx;
            dx = nx;
        } else {
            const auto [zx, zy] = point(m);
            const Real nx = Real{2} * (zx * dx - zy * dy) + (dx * dx - dy * dy) + cx;
            dy = Real{2} * (zx * dy + zy * dx) + Real{2} * dx * dy + cy;
            dx = nx;
        }
        m += static_cast<std::uint32_t>(length);
        i += length;
        const auto [rx, ry] = point(m);
        const Real fx = rx + dx, fy = ry + dy;
        const Real radius = fx * fx + fy * fy;
        if (radius > bailout) return i;
        // Rebase: when the pixel's orbit is nearer to the origin than to the reference, or the reference is over, the
        // pixel goes on from the start of the reference, measured from there.
        if (radius < dx * dx + dy * dy || m >= last) {
            const auto [sx, sy] = point(0);
            dx = fx - sx;
            dy = fy - sy;
            m = 0;
        }
    }
    return iterations;
}

/// The same pixel iterated directly in double-double.
[[nodiscard]] inline int directEscape(DD cx, DD cy, DD zx, DD zy, int iterations, double bailout = 65536.0) {
    for (int i = 0; i < iterations; ++i) {
        const DD nextX = sqr(zx) - sqr(zy) + cx;
        zy = (zx * zy) * DD{2.0} + cy;
        zx = nextX;
        if (zx.hi * zx.hi + zy.hi * zy.hi > bailout) return i + 1;
    }
    return iterations;
}

}  // namespace fractal

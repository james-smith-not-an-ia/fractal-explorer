// Double-double arithmetic: about 31 significant digits out of two doubles. The centre of a view is kept in it, so that a
// drag of one pixel still moves it at a magnification of 10^27, and the reference orbit of a deep zoom is iterated in it.
export module fractal:math;

import std;

export namespace fractal {

struct DD {
    double hi{0};
    double lo{0};

    constexpr DD() = default;
    constexpr DD(double value) : hi(value) {}  // NOLINT: a double is a double-double
    constexpr DD(double high, double low) : hi(high), lo(low) {}

    [[nodiscard]] constexpr double value() const { return hi + lo; }
};

namespace dd {
/// a + b exactly, as a rounded sum and its error.
[[nodiscard]] constexpr DD twoSum(double a, double b) {
    const double s = a + b;
    const double v = s - a;
    return {s, (a - (s - v)) + (b - v)};
}
/// The same when |a| >= |b|.
[[nodiscard]] constexpr DD quickTwoSum(double a, double b) {
    const double s = a + b;
    return {s, b - (s - a)};
}
/// a * b exactly; the error comes from a fused multiply-add.
[[nodiscard]] inline DD twoProd(double a, double b) {
    const double p = a * b;
    return {p, std::fma(a, b, -p)};
}
}  // namespace dd

[[nodiscard]] constexpr DD operator-(DD a) { return {-a.hi, -a.lo}; }

[[nodiscard]] constexpr DD operator+(DD a, DD b) {
    DD s = dd::twoSum(a.hi, b.hi);
    const DD t = dd::twoSum(a.lo, b.lo);
    s.lo += t.hi;
    s = dd::quickTwoSum(s.hi, s.lo);
    s.lo += t.lo;
    return dd::quickTwoSum(s.hi, s.lo);
}
[[nodiscard]] constexpr DD operator-(DD a, DD b) { return a + (-b); }

[[nodiscard]] inline DD operator*(DD a, DD b) {
    DD p = dd::twoProd(a.hi, b.hi);
    p.lo += a.hi * b.lo + a.lo * b.hi;
    return dd::quickTwoSum(p.hi, p.lo);
}
[[nodiscard]] inline DD sqr(DD a) {
    DD p = dd::twoProd(a.hi, a.hi);
    p.lo += 2.0 * a.hi * a.lo;
    return dd::quickTwoSum(p.hi, p.lo);
}
[[nodiscard]] inline DD operator/(DD a, DD b) {
    const double q1 = a.hi / b.hi;
    DD r = a - b * DD{q1};
    const double q2 = r.hi / b.hi;
    r = r - b * DD{q2};
    const double q3 = r.hi / b.hi;
    return dd::quickTwoSum(q1, q2) + DD{q3};
}
[[nodiscard]] constexpr bool operator<(DD a, DD b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }
[[nodiscard]] constexpr bool operator==(DD a, DD b) { return a.hi == b.hi && a.lo == b.lo; }

/// 10^n, exact while it fits (n up to 31 or so), rounded beyond.
[[nodiscard]] inline DD pow10(int n) {
    DD result{1.0};
    DD base{10.0};
    for (auto k = static_cast<unsigned>(n < 0 ? -n : n); k != 0; k >>= 1U) {
        if ((k & 1U) != 0U) result = result * base;
        base = sqr(base);
    }
    return n < 0 ? DD{1.0} / result : result;
}

/// Reads a decimal number, "-0.743643887037158704752191506114774" or "1.5e-20". Nothing when the text is not one.
[[nodiscard]] inline std::optional<DD> parseDD(std::string_view text) {
    std::size_t at = 0;
    const auto peek = [&] { return at < text.size() ? text[at] : '\0'; };
    bool negative = false;
    if (peek() == '-' || peek() == '+') negative = text[at++] == '-';
    DD value{};
    int digits = 0;
    int exponent = 0;
    bool point = false;
    for (; at < text.size(); ++at) {
        const char c = text[at];
        if (c == '.' && !point) {
            point = true;
        } else if (c >= '0' && c <= '9') {
            value = value * DD{10.0} + DD{static_cast<double>(c - '0')};
            ++digits;
            if (point) --exponent;
        } else {
            break;
        }
    }
    if (digits == 0) return std::nullopt;
    if (peek() == 'e' || peek() == 'E') {
        ++at;
        int written = 0;
        const auto* first = text.data() + at;
        if (peek() == '+') ++first;
        const auto read = std::from_chars(first, text.data() + text.size(), written);
        if (read.ec != std::errc{}) return std::nullopt;
        at = static_cast<std::size_t>(read.ptr - text.data());
        exponent += written;
    }
    if (at != text.size() || exponent < -300 || exponent > 300) return std::nullopt;
    if (exponent != 0) value = exponent < 0 ? value / pow10(-exponent) : value * pow10(exponent);
    return negative ? -value : value;
}

/// Writes a number with `digits` significant digits (at most 32), in a form parseDD reads back.
[[nodiscard]] inline std::string formatDD(DD value, int digits = 32) {
    digits = std::clamp(digits, 1, 32);
    if (!std::isfinite(value.hi)) return "0";
    if (value.hi == 0.0) return "0";
    std::string text;
    if (value.hi < 0.0) {
        text += '-';
        value = -value;
    }
    int exponent = static_cast<int>(std::floor(std::log10(value.hi)));
    value = exponent > 0 ? value / pow10(exponent) : value * pow10(-exponent);
    // log10 may be one off at a power of ten.
    if (value.hi >= 10.0) {
        value = value / DD{10.0};
        ++exponent;
    } else if (value.hi < 1.0) {
        value = value * DD{10.0};
        --exponent;
    }
    std::string mantissa;
    for (int i = 0; i < digits + 1; ++i) {
        double digit = std::floor(value.hi);
        if (digit == value.hi && value.lo < 0.0) digit -= 1.0;
        digit = std::clamp(digit, 0.0, 9.0);
        mantissa += static_cast<char>('0' + static_cast<int>(digit));
        value = (value - DD{digit}) * DD{10.0};
    }
    // Round on the extra digit, carrying to the left.
    const bool up = mantissa.back() >= '5';
    mantissa.pop_back();
    if (up) {
        auto i = mantissa.size();
        while (i > 0 && mantissa[i - 1] == '9') mantissa[--i] = '0';
        if (i == 0) {
            mantissa.insert(mantissa.begin(), '1');
            mantissa.pop_back();
            ++exponent;
        } else {
            ++mantissa[i - 1];
        }
    }
    while (mantissa.size() > 1 && mantissa.back() == '0') mantissa.pop_back();
    // Written plain while that is short, as people write numbers; with an exponent beyond.
    if (exponent < 0 && exponent >= -4) return text + "0." + std::string(static_cast<std::size_t>(-exponent - 1), '0') + mantissa;
    if (exponent >= 0 && exponent <= 6) {
        const auto whole = static_cast<std::size_t>(exponent) + 1;
        if (mantissa.size() < whole) mantissa.append(whole - mantissa.size(), '0');
        text.append(mantissa, 0, whole);
        if (mantissa.size() > whole) text += '.' + mantissa.substr(whole);
        return text;
    }
    text += mantissa[0];
    if (mantissa.size() > 1) {
        text += '.';
        text.append(mantissa, 1);
    }
    if (exponent != 0) text += std::format("e{}", exponent);
    return text;
}

struct Vec3 {
    double x{0}, y{0}, z{0};
};
[[nodiscard]] constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
[[nodiscard]] constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
[[nodiscard]] constexpr Vec3 operator*(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
[[nodiscard]] constexpr double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
[[nodiscard]] constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
[[nodiscard]] inline Vec3 normalize(Vec3 a) {
    const double length = std::sqrt(dot(a, a));
    return length > 0.0 ? a * (1.0 / length) : Vec3{0, 0, 1};
}

}  // namespace fractal

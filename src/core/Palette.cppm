// Colours. A palette is a closed loop of colours: the first follows the last, so an orbit count can turn around it for ever.
// The engine samples a table of 256 entries; the interface shows the same table as a gradient.
export module fractal:palette;

import std;

export namespace fractal {

struct Rgb {
    double r{0}, g{0}, b{0};
};

struct PaletteSpec {
    std::string_view id;
    std::string_view name;
    /// Colours at even places around the loop, in sRGB, 0 to 1.
    std::vector<Rgb> stops;
};

inline constexpr std::size_t paletteSize = 256;

[[nodiscard]] inline const std::vector<PaletteSpec>& palettes() {
    const auto hex = [](std::uint32_t colour) {
        return Rgb{((colour >> 16U) & 0xffU) / 255.0, ((colour >> 8U) & 0xffU) / 255.0, (colour & 0xffU) / 255.0};
    };
    static const std::vector<PaletteSpec> all{
        {"ocean", "Ocean", {hex(0x000764), hex(0x206bcb), hex(0xedffff), hex(0xffaa00), hex(0x310230), hex(0x000210)}},
        {"ember", "Ember", {hex(0x0b0410), hex(0x4a0c2b), hex(0xc0281c), hex(0xff8a1e), hex(0xffe9a8), hex(0x5b2a4a)}},
        {"aurora", "Aurora", {hex(0x020818), hex(0x0b3d5c), hex(0x16c79a), hex(0xd8ff8a), hex(0x7b3fe4), hex(0x1a0b3a)}},
        {"orchid", "Orchid", {hex(0x12021f), hex(0x5b1a8b), hex(0xe14fb0), hex(0xffd3ec), hex(0x4cc9f0), hex(0x10244a)}},
        {"ice", "Ice", {hex(0x02040a), hex(0x123a6b), hex(0x5fb8ff), hex(0xf4fbff), hex(0x9ad0c2), hex(0x0c2233)}},
        {"prism", "Prism", {hex(0xff3b6b), hex(0xffb03b), hex(0xe9ff5a), hex(0x3bffb0), hex(0x3b9dff), hex(0xa05bff)}},
        {"forest", "Forest", {hex(0x04100a), hex(0x0f4d2c), hex(0x6fbf3a), hex(0xf3e9a2), hex(0xb5651d), hex(0x1c0f08)}},
        {"sunset", "Sunset", {hex(0x10062a), hex(0x48209c), hex(0xe0457b), hex(0xffa552), hex(0xfff3c4), hex(0x2a3f8f)}},
        {"mono", "Graphite", {hex(0x050506), hex(0x3a3d44), hex(0xcfd3da), hex(0xffffff), hex(0x8d929c), hex(0x17181c)}},
    };
    return all;
}

[[nodiscard]] inline std::size_t paletteIndex(std::string_view id) {
    const auto& all = palettes();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].id == id) return i;
    return 0;
}

/// The colour at `t` around the loop (any real: it wraps), by a periodic cubic through the stops.
[[nodiscard]] inline Rgb paletteColour(const PaletteSpec& palette, double t) {
    const auto count = static_cast<std::ptrdiff_t>(palette.stops.size());
    t = (t - std::floor(t)) * static_cast<double>(count);
    const auto i = static_cast<std::ptrdiff_t>(std::floor(t));
    const double f = t - static_cast<double>(i);
    const auto at = [&](std::ptrdiff_t k) { return palette.stops[static_cast<std::size_t>(((k % count) + count) % count)]; };
    const Rgb p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
    // Catmull-Rom: through the stops, with a continuous slope.
    const auto channel = [f](double a, double b, double c, double d) {
        const double value = b + 0.5 * f * (c - a + f * (2.0 * a - 5.0 * b + 4.0 * c - d + f * (3.0 * (b - c) + d - a)));
        return std::clamp(value, 0.0, 1.0);
    };
    return {channel(p0.r, p1.r, p2.r, p3.r), channel(p0.g, p1.g, p2.g, p3.g), channel(p0.b, p1.b, p2.b, p3.b)};
}

/// The table the engine samples: R, G, B, A bytes in sRGB.
[[nodiscard]] inline std::array<std::uint8_t, paletteSize * 4> paletteTable(const PaletteSpec& palette) {
    std::array<std::uint8_t, paletteSize * 4> table{};
    for (std::size_t i = 0; i < paletteSize; ++i) {
        const Rgb colour = paletteColour(palette, static_cast<double>(i) / static_cast<double>(paletteSize));
        table[i * 4 + 0] = static_cast<std::uint8_t>(std::lround(colour.r * 255.0));
        table[i * 4 + 1] = static_cast<std::uint8_t>(std::lround(colour.g * 255.0));
        table[i * 4 + 2] = static_cast<std::uint8_t>(std::lround(colour.b * 255.0));
        table[i * 4 + 3] = 255;
    }
    return table;
}

/// "#rrggbb" colours evenly around the loop, for a CSS gradient.
[[nodiscard]] inline std::vector<std::string> paletteSwatch(const PaletteSpec& palette, std::size_t count = 16) {
    std::vector<std::string> colours;
    for (std::size_t i = 0; i < count; ++i) {
        const Rgb colour = paletteColour(palette, static_cast<double>(i) / static_cast<double>(count));
        colours.push_back(std::format("#{:02x}{:02x}{:02x}", std::lround(colour.r * 255.0), std::lround(colour.g * 255.0), std::lround(colour.b * 255.0)));
    }
    return colours;
}

}  // namespace fractal

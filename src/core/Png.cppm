// Pictures written as PNG without any library. The bytes are stored, not compressed: an exported image is as large as its
// pixels, and written at once.
export module fractal:png;

import std;

export namespace fractal {

namespace detail {
[[nodiscard]] inline std::uint32_t crc32(std::span<const std::uint8_t> bytes, std::uint32_t crc = 0) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> values{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1U) != 0U ? 0xedb88320U ^ (c >> 1U) : c >> 1U;
            values[n] = c;
        }
        return values;
    }();
    crc = ~crc;
    for (const auto byte : bytes) crc = table[(crc ^ byte) & 0xffU] ^ (crc >> 8U);
    return ~crc;
}
}  // namespace detail

/// The bytes of a PNG of `width` by `height` pixels of R, G, B, A.
[[nodiscard]] inline std::vector<std::uint8_t> encodePng(std::uint32_t width, std::uint32_t height, std::span<const std::uint8_t> rgba) {
    std::vector<std::uint8_t> file{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    const auto word = [](std::vector<std::uint8_t>& out, std::uint32_t value) {
        for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(value >> static_cast<unsigned>(shift)));
    };
    const auto chunk = [&](std::string_view type, std::span<const std::uint8_t> data) {
        word(file, static_cast<std::uint32_t>(data.size()));
        const auto start = file.size();
        file.insert(file.end(), type.begin(), type.end());
        file.insert(file.end(), data.begin(), data.end());
        word(file, detail::crc32(std::span{file}.subspan(start)));
    };
    std::vector<std::uint8_t> header;
    word(header, width);
    word(header, height);
    header.insert(header.end(), {8, 6, 0, 0, 0});  // 8 bits, RGBA, deflate, adaptive filters, no interlace
    chunk("IHDR", header);

    // Each row starts with its filter: none.
    const std::size_t row = std::size_t{width} * 4;
    std::vector<std::uint8_t> raw;
    raw.reserve((row + 1) * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        raw.push_back(0);
        const auto line = rgba.subspan(std::size_t{y} * row, row);
        raw.insert(raw.end(), line.begin(), line.end());
    }
    // A zlib stream of stored blocks, 65535 bytes at most each, then its Adler-32.
    std::vector<std::uint8_t> stream{0x78, 0x01};
    std::uint32_t a = 1, b = 0;
    for (std::size_t at = 0; at < raw.size() || at == 0;) {
        const std::size_t length = std::min<std::size_t>(raw.size() - at, 65535);
        const bool last = at + length >= raw.size();
        stream.push_back(last ? 1 : 0);
        stream.push_back(static_cast<std::uint8_t>(length & 0xffU));
        stream.push_back(static_cast<std::uint8_t>(length >> 8U));
        stream.push_back(static_cast<std::uint8_t>(~length & 0xffU));
        stream.push_back(static_cast<std::uint8_t>((~length >> 8U) & 0xffU));
        for (std::size_t i = 0; i < length; ++i) {
            a = (a + raw[at + i]) % 65521U;
            b = (b + a) % 65521U;
        }
        stream.insert(stream.end(), raw.begin() + static_cast<std::ptrdiff_t>(at), raw.begin() + static_cast<std::ptrdiff_t>(at + length));
        at += length;
        if (last) break;
    }
    word(stream, (b << 16U) | a);
    chunk("IDAT", stream);
    chunk("IEND", {});
    return file;
}

[[nodiscard]] inline std::expected<void, std::string> writePng(const std::filesystem::path& path, std::uint32_t width, std::uint32_t height,
                                                               std::span<const std::uint8_t> rgba) {
    if (width == 0 || height == 0 || rgba.size() < std::size_t{width} * height * 4) return std::unexpected("the picture is empty");
    const auto bytes = encodePng(width, height, rgba);
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) return std::unexpected("cannot write " + path.string());
    return {};
}

}  // namespace fractal

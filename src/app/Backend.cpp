#include "Backend.hpp"

import std;
import fractal;
import fractal.engine;

// Backend belongs to no module: what it declares is defined in a unit that belongs to none either.
namespace fractal::app {

namespace {

class EngineBackend final : public Backend {
   public:
    std::string start(const std::string& device, ShowScene show) override {
        if (!show) return explorer.start(device, {});
        return explorer.start(device, [give = std::move(show)](const engine::FinishedImage& image, std::function<void()> released) {
            return give({image.width, image.height, image.pixels, image.stride, formatOf(image.format), planesOf(image.planes)}, std::move(released));
        });
    }
    void stop() override { explorer.stop(); }
    void resize(std::uint32_t width, std::uint32_t height, double ratio) override { explorer.resize(width, height, static_cast<float>(ratio)); }
    void redraw() override { explorer.redraw(); }

    std::vector<ImageFormat> sharedFormats(const std::vector<ImageFormat>& accepted) override {
        std::vector<engine::SharedFormat> asked;
        for (const auto& format : accepted) asked.push_back({format.fourcc, format.modifier});
        std::vector<ImageFormat> common;
        for (const auto& format : explorer.device().sharedFormats(asked)) common.push_back(formatOf(format));
        return common;
    }
    std::string probe(const ImageFormat& format, SceneProbe& made) override {
        auto probe = explorer.device().probe({format.fourcc, format.modifier});
        if (!probe) return probe.error();
        made = {{probe->width, probe->height, nullptr, 0, format, planesOf(probe->planes)}, probe->colour, std::move(probe->released)};
        return {};
    }
    void share(const ImageFormat& format) override { explorer.device().share(engine::SharedFormat{format.fourcc, format.modifier}); }

    void pointerDown(double x, double y, int button) override { explorer.pointerDown(x, y, button); }
    void pointerMove(double x, double y) override { explorer.pointerMove(x, y); }
    void pointerUp() override { explorer.pointerUp(); }
    void wheel(double x, double y, double amount) override { explorer.wheel(x, y, amount); }

    bool select(const std::string& kind) override { return explorer.select(kind); }
    bool set(const std::string& key, double value) override { return explorer.set(key, value); }
    bool palette(const std::string& id) override { return explorer.palette(id); }
    bool preset(const std::string& id) override { return explorer.preset(id); }
    bool go(const std::string& x, const std::string& y, double magnification) override { return explorer.go(x, y, magnification); }
    void nudge(double right, double up, double steps) override { explorer.nudge(right, up, steps); }
    void panels(const std::vector<float>& list) override {
        constexpr std::size_t fields = 8;
        std::vector<engine::Panel> glass;
        for (std::size_t i = 0; i + fields <= list.size(); i += fields) {
            if (!std::ranges::all_of(std::span{list}.subspan(i, fields), [](float value) { return std::isfinite(value); })) continue;
            engine::Panel panel;
            panel.x = list[i];
            panel.y = list[i + 1];
            panel.width = list[i + 2];
            panel.height = list[i + 3];
            panel.radius = list[i + 4];
            panel.blur = list[i + 5];
            panel.tint = list[i + 6];
            panel.opacity = std::clamp(list[i + 7], 0.0F, 1.0F);
            glass.push_back(panel);
        }
        explorer.panels(std::move(glass));
    }

    std::string catalog() override { return describeCatalog(); }
    std::string state() override { return explorer.describe(); }
    std::string status() override { return explorer.status(); }
    void samples(int most) override { explorer.samples(most); }
    bool settled() override { return explorer.settled(); }
    std::string savePicture(const std::string& path) override {
        const auto saved = explorer.savePicture(path);
        return saved ? std::string{} : saved.error();
    }
    std::string writePicture(const std::string& path, std::uint32_t width, std::uint32_t height, const std::uint8_t* bgra) override {
        std::vector<std::uint8_t> rgba(bgra, bgra + std::size_t{width} * height * 4);
        for (std::size_t i = 0; i < rgba.size(); i += 4) {
            std::swap(rgba[i], rgba[i + 2]);
            rgba[i + 3] = 255;
        }
        const auto written = writePng(path, width, height, rgba);
        return written ? std::string{} : written.error();
    }

   private:
    [[nodiscard]] static ImageFormat formatOf(const engine::SharedFormat& format) { return {format.fourcc, format.modifier}; }
    [[nodiscard]] static std::vector<ImagePlane> planesOf(std::span<const engine::SharedPlane> planes) {
        std::vector<ImagePlane> list;
        for (const auto& plane : planes) list.push_back({plane.descriptor, plane.offset, plane.stride});
        return list;
    }

    engine::Explorer explorer;
};

}  // namespace

std::unique_ptr<Backend> Backend::create() { return std::make_unique<EngineBackend>(); }

}  // namespace fractal::app

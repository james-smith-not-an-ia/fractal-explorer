#include "Backend.hpp"

import std;
import fractal;
import fractal.engine;

// Backend belongs to no module: what it declares is defined in a unit that belongs to none either.
namespace fractal::app {

namespace {

class EngineBackend final : public Backend {
   public:
    std::string start(void* display, unsigned long window, const std::string& device, std::function<PageFrame()> page) override {
        if (!page) return explorer.start({display, window}, device, {});
        return explorer.start({display, window}, device, [source = std::move(page)] {
            const PageFrame frame = source();
            return engine::PageImage{{frame.texture, frame.width, frame.height}, frame.number};
        });
    }
    void stop() override { explorer.stop(); }
    void wake() override { explorer.wake(); }
    void resize(std::uint32_t width, std::uint32_t height, double ratio) override { explorer.resize(width, height, static_cast<float>(ratio)); }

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
    std::string savePicture(const std::string& path, bool withPage) override {
        const auto saved = explorer.savePicture(path, withPage);
        return saved ? std::string{} : saved.error();
    }

    std::string createTexture(std::uint32_t width, std::uint32_t height, std::uint64_t& texture) override {
        const auto made = explorer.device().createTexture(width, height);
        if (!made) return made.error();
        texture = *made;
        return {};
    }
    std::string upload(std::uint64_t texture, const std::uint8_t* bgra, std::size_t stride, std::uint32_t width, std::uint32_t height) override {
        const auto done = explorer.device().upload(texture, bgra, stride, width, height);
        return done ? std::string{} : done.error();
    }
    void destroyTexture(std::uint64_t texture) override { explorer.device().destroyTexture(texture); }

   private:
    engine::Explorer explorer;
};

}  // namespace

std::unique_ptr<Backend> Backend::create() { return std::make_unique<EngineBackend>(); }

}  // namespace fractal::app

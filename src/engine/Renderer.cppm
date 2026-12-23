// The Vulkan device and the passes of a frame: the fractal by a compute shader, the blur under the glass of the page, and
// the composition of scene, glass and page into the window. It decides nothing: a DrawPlan says what a frame is made of.
export module fractal.engine:renderer;

import std;
import fractal;

export namespace fractal::engine {

/// The window the engine presents into: an Xlib display and window.
struct NativeWindow {
    void* display{nullptr};
    unsigned long window{0};
};

/// A panel of the page under which the scene shows through glass; in CSS pixels.
struct Panel {
    float x{0}, y{0}, width{0}, height{0};
    float radius{0}, blur{1}, tint{0.5F}, opacity{1};
    float red{0.03F}, green{0.045F}, blue{0.085F};
};

/// The page's image, as the engine holds it: a texture made by createTexture.
struct PageTexture {
    std::uint64_t id{0};
    std::uint32_t width{0}, height{0};
};

enum class Shader : std::uint8_t { plane32, plane64, solid };

/// One dispatch of a fractal shader into an image: rows [firstRow, endRow).
struct Pass {
    GpuFrame frame{};
    Shader shader{Shader::plane32};
    std::uint32_t firstRow{0}, endRow{0};
    bool replace{true};  ///< The rows replace what was there; else they are averaged with it, as sample frame.mode[2].
};

struct DrawPlan {
    std::optional<Pass> draft;   ///< The image drawn while something moves, in the top left of its texture.
    std::optional<Pass> refine;  ///< The image at the size of the window, refined sample after sample.
    bool blur{false};            ///< Blur the scene again for the glass.
    bool blurRefined{false};     ///< From the refined image; else from the draft.
    std::uint32_t refinedRows{0};  ///< Rows of the refined image to show; the draft is shown below them.
    float draftU{1}, draftV{1};    ///< The part of the draft's texture that holds its image.
    std::span<const Panel> panels{};
    PageTexture page{};
    float pixelRatio{1};
    double seconds{0};
};

/// What a frame took, in milliseconds.
struct Timing {
    double fractal{0};  ///< The passes of the fractal, as the device measured them.
    double total{0};    ///< From the submission to its end.
};

/// A picture read back from the engine: R, G, B, A.
struct Picture {
    std::uint32_t width{0}, height{0};
    std::vector<std::uint8_t> rgba;
};

class Renderer {
   public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /// Empty when the engine can run, else why it cannot.
    [[nodiscard]] std::string start(const NativeWindow& window, std::string_view preferredDevice);
    [[nodiscard]] std::string deviceName() const;
    [[nodiscard]] bool hasDouble() const;

    /// The size of the window changed: the next frame makes its images again.
    void resize(std::uint32_t width, std::uint32_t height);
    /// The size the frames are drawn at; 0 by 0 while the window cannot be presented into.
    [[nodiscard]] std::expected<std::pair<std::uint32_t, std::uint32_t>, std::string> extent();

    void setPalette(std::span<const std::uint8_t> rgba);
    /// The reference orbit of a perturbed view, as x, y pairs, and the linear steps along it: for the draft, for the rest.
    void setReference(std::span<const double> points, std::span<const LinearStep> draftSteps, std::span<const LinearStep> fineSteps);

    /// Draws and shows a frame; returns what it took. With `picture`, the composed image is also read.
    [[nodiscard]] std::expected<Timing, std::string> render(const DrawPlan& plan, Picture* picture = nullptr);

    // The page's textures. These three may be called from another thread than the one that renders.
    [[nodiscard]] std::expected<std::uint64_t, std::string> createTexture(std::uint32_t width, std::uint32_t height);
    [[nodiscard]] std::expected<void, std::string> upload(std::uint64_t texture, const std::uint8_t* bgra, std::size_t stride, std::uint32_t width, std::uint32_t height);
    void destroyTexture(std::uint64_t texture);

   private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}  // namespace fractal::engine

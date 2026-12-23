// The Vulkan device and the passes of a frame: the fractal by a compute shader, the blur under the glass of the page, and
// the composition of scene and glass into the image the window shows under its page. It decides nothing: a DrawPlan says
// what a frame is made of.
export module fractal.engine:renderer;

import std;
import fractal;

export namespace fractal::engine {

/// How a shared image is laid out: a DRM fourcc and its modifier.
struct SharedFormat {
    std::uint32_t fourcc{0};
    std::uint64_t modifier{0};
    bool operator==(const SharedFormat&) const = default;
};
struct SharedPlane {
    int descriptor{-1};
    std::uint32_t offset{0}, stride{0};
};

/// A finished image, for the window: in memory, or left on the device and shared as a DMA-BUF.
struct FinishedImage {
    std::uint32_t width{0}, height{0};
    const std::uint8_t* pixels{nullptr};  ///< B, G, R, A, valid during the call; null when the image is shared.
    std::size_t stride{0};
    SharedFormat format{};
    std::span<const SharedPlane> planes{};
};
/// Takes an image. `released` is called once a shared image is no longer read, from any thread; not at all if the answer
/// is false: the image was refused.
using ShowImage = std::function<bool(const FinishedImage& image, std::function<void()> released)>;

/// A small shared image of one colour, which proves that whoever takes it reads it right.
struct SharedProbe {
    std::uint32_t width{0}, height{0};
    SharedFormat format{};
    std::vector<SharedPlane> planes;
    std::uint32_t colour{0};  ///< B, G, R, A, from the lowest byte.
    std::function<void()> released;
};

/// A panel of the page under which the scene shows through glass; in CSS pixels.
struct Panel {
    float x{0}, y{0}, width{0}, height{0};
    float radius{0}, blur{1}, tint{0.5F}, opacity{1};
    float red{0.03F}, green{0.045F}, blue{0.085F};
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
    float pixelRatio{1};
    double seconds{0};
    bool show{true};  ///< False: the image is worked on, and the window is not given it yet.
};

/// What a frame took, in milliseconds.
struct Timing {
    double fractal{0};  ///< The passes of the fractal, as the device measured them.
    double total{0};    ///< From the submission to its end.
    bool missed{false};  ///< The image was to be shown, and every shared image was still being read.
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

    /// Empty when the engine can run, else why it cannot. Each image is given to `show`, on the thread that renders.
    [[nodiscard]] std::string start(std::string_view preferredDevice, ShowImage show);

    /// Those of `accepted` in which this device can share what it draws, the best first.
    [[nodiscard]] std::vector<SharedFormat> sharedFormats(std::span<const SharedFormat> accepted);
    [[nodiscard]] std::expected<SharedProbe, std::string> probe(const SharedFormat& format);
    /// From now on the images are shared in this format; without one they are read back into memory.
    void share(std::optional<SharedFormat> format);

    [[nodiscard]] std::string deviceName() const;
    [[nodiscard]] bool hasDouble() const;

    /// The size of the window changed: the next frame makes its images again.
    void resize(std::uint32_t width, std::uint32_t height);
    /// The size the frames are drawn at; 0 by 0 while the window has none.
    [[nodiscard]] std::expected<std::pair<std::uint32_t, std::uint32_t>, std::string> extent();

    void setPalette(std::span<const std::uint8_t> rgba);
    /// The reference orbit of a perturbed view, as x, y pairs, and the linear steps along it: for the draft, for the rest.
    void setReference(std::span<const double> points, std::span<const LinearStep> draftSteps, std::span<const LinearStep> fineSteps);

    /// Draws and shows a frame; returns what it took. With `picture`, the composed image is also read.
    [[nodiscard]] std::expected<Timing, std::string> render(const DrawPlan& plan, Picture* picture = nullptr);

   private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}  // namespace fractal::engine

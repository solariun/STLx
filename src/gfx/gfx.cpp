// STLx - src/gfx/gfx.cpp: the Graphicx adapter (toImage, printMesh, MeshView).
// SPDX-License-Identifier: MIT
#include "stlx/gfx/gfx.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace stlx {

using gfx::ui::PixelMode;
namespace term = gfx::terminal;

gfx::Image toImage(const Framebuffer& fb) {
    gfx::Image img(fb.width(), fb.height());
    for (int y = 0; y < fb.height(); ++y) {
        gfx::Rgb* row = img.row(y);
        for (int x = 0; x < fb.width(); ++x) {
            const Color& c = fb.at(x, y);
            row[x] = gfx::rgb(c.r, c.g, c.b);
        }
    }
    return img;
}

void cellPixels(PixelMode mode, int& across, int& down, float& pixelAspect) {
    gfx::ui::pixelsPerCell(mode, across, down);
    // A cell is 1 wide x 2 tall: a pixel is (1 / across) x (2 / down).
    pixelAspect = (1.0f / across) / (2.0f / down);
}

const char* pixelModeName(PixelMode m) {
    switch (m) {
        case PixelMode::HalfBlocks: return "blocks";
        case PixelMode::Quadrants: return "quadrants";
        case PixelMode::Braille: return "braille";
        case PixelMode::Ascii: return "ascii";
        case PixelMode::Dots: return "dots";
    }
    return "?";
}

bool parsePixelMode(const std::string& s, PixelMode& m) {
    if (s == "blocks" || s == "halfblocks") m = PixelMode::HalfBlocks;
    else if (s == "quadrants") m = PixelMode::Quadrants;
    else if (s == "braille") m = PixelMode::Braille;
    else if (s == "ascii") m = PixelMode::Ascii;
    else if (s == "dots") m = PixelMode::Dots;
    else return false;
    return true;
}

std::string printMesh(const Mesh& mesh, int columns, int rows, const RenderOptions& optionsIn, PixelMode mode, View view,
                      const Camera* cam, gfx::ColorMode colors, int ss) {
    if (columns < 1 || rows < 1) return std::string();
    if (ss < 1) ss = 1;
    int across, down;
    float pa;
    cellPixels(mode, across, down, pa);
    RenderOptions o = optionsIn;
    o.pixelAspect = pa;
    Framebuffer fb(columns * across * ss, rows * down * ss);
    Camera c;
    if (cam)
        c = *cam;
    else {
        c.setView(view);
        c.frame(mesh.bounds(), fb.aspect(pa));
    }
    Renderer r;
    r.render(mesh, c, o, fb);
    gfx::ui::Surface s(columns, rows, toRgb(o.background2));
    gfx::ui::Painter p(s);
    p.image(p.bounds(), toImage(fb), mode, ss > 1 ? gfx::Filter::Box : gfx::Filter::Nearest);
    return gfx::ui::renderLines(s, colors);
}

// ---------------------------------------------------------------- MeshView --

struct MeshView::State {
    // Everything a frame depends on.
    Camera cam;
    RenderOptions opt;
    PixelMode mode;
    int width, height, scale;
    const Mesh* mesh;
    std::uint64_t rev;
    bool proxy;
};

namespace {
bool sameColor(Color a, Color b) { return a == b; }
bool sameCamera(const Camera& a, const Camera& b) {
    return a.target == b.target && a.distance == b.distance && a.yaw == b.yaw && a.pitch == b.pitch && a.roll == b.roll &&
           a.fovY == b.fovY && a.orthographic == b.orthographic;
}
bool sameOptions(const RenderOptions& a, const RenderOptions& b) {
    return a.mode == b.mode && a.colorMode == b.colorMode && a.colormap == b.colormap && a.material.name == b.material.name &&
           sameColor(a.material.base, b.material.base) && sameColor(a.material.back, b.material.back) &&
           a.material.specular == b.material.specular && a.material.shininess == b.material.shininess &&
           a.material.ambient == b.material.ambient && a.material.metal == b.material.metal && a.lights == b.lights &&
           a.lightIntensity == b.lightIntensity && a.exposure == b.exposure && a.pixelAspect == b.pixelAspect &&
           a.creaseAngle == b.creaseAngle && a.featureAngle == b.featureAngle && a.cullBackFaces == b.cullBackFaces &&
           a.ambientOcclusion == b.ambientOcclusion && a.aoStrength == b.aoStrength && a.outline == b.outline &&
           a.showEdges == b.showEdges && a.showWireframe == b.showWireframe &&
           a.wireOpacity == b.wireOpacity && a.showGrid == b.showGrid && a.showShadow == b.showShadow &&
           a.showBounds == b.showBounds && a.showAxes == b.showAxes && a.clip == b.clip && a.clipAxis == b.clipAxis &&
           a.clipPosition == b.clipPosition && a.clipFlip == b.clipFlip && a.overhangAngle == b.overhangAngle &&
           a.layerPreview == b.layerPreview && a.layerHeight == b.layerHeight && a.layerZ == b.layerZ &&
           sameColor(a.layerColor, b.layerColor) && a.showObjects == b.showObjects && a.colorObjects == b.colorObjects &&
           sameColor(a.groupColor, b.groupColor) && a.maxObjectBoxes == b.maxObjectBoxes &&
           a.highlightGroup == b.highlightGroup && sameColor(a.highlightGroupColor, b.highlightGroupColor) &&
           sameColor(a.background, b.background) && sameColor(a.background2, b.background2) &&
           sameColor(a.edgeColor, b.edgeColor) && sameColor(a.gridColor, b.gridColor) &&
           sameColor(a.highlightColor, b.highlightColor) && a.highlight == b.highlight && a.threads == b.threads;
}
}  // namespace

MeshView::MeshView()
    : pixelMode(PixelMode::HalfBlocks), supersample(2), adaptive(true), proxyTriangles(250000), autoRotate(false),
      autoRotateSpeed(25), showGizmo(true), showStats(false), measuring(false), useThemeBackground(true), mesh_(0),
      proxyRev_(0), proxyFor_(0), dirty_(true), dragButton_(0), lastX_(0), lastY_(0), pressX_(0), pressY_(0),
      dragged_(false), lastMove_(-1e9), lastFrame_(0), lastClick_(-1e9), lastClickX_(-1), lastClickY_(-1), fps_(0),
      renderedScale_(0), renderedProxy_(false) {
    measure_.hasA = measure_.hasB = false;
    camera.setView(View::Iso);
}

MeshView::~MeshView() {}

double MeshView::now() const {
    if (app()) return app()->now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool MeshView::moving() const { return dragButton_ != 0 || now() - lastMove_ < 0.35; }

void MeshView::touch() {
    lastMove_ = now();
    dirty_ = true;
    if (onCameraChange) onCameraChange();
}

void MeshView::setMesh(const Mesh* m, bool reframe) {
    mesh_ = m;
    proxy_.reset();
    proxyFor_ = 0;
    renderer_.invalidate();
    clearMeasurement();
    options.highlight = -1;
    if (reframe) frame();
    dirty_ = true;
}

void MeshView::frame() {
    if (!mesh_ || mesh_->empty()) return;
    int across, down;
    float pa;
    cellPixels(pixelMode, across, down, pa);
    float aspect = bounds.height > 0 ? bounds.width * across * pa / (bounds.height * down) : 1.6f;
    camera.frame(mesh_->bounds(), aspect > 0 ? aspect : 1.6f);
    dirty_ = true;
    if (onCameraChange) onCameraChange();
}

void MeshView::setView(View v, bool reframe) {
    camera.setView(v);
    if (reframe) frame();
    touch();
}
void MeshView::orbit(float dy, float dp) {
    camera.orbit(dy, dp);
    touch();
}
void MeshView::pan(float dx, float dy) {
    camera.pan(dx, dy);
    touch();
}
void MeshView::zoom(float f) {
    camera.zoom(f);
    touch();
}
void MeshView::resetCamera() {
    camera = Camera();
    camera.setView(View::Iso);
    frame();
    touch();
}

void MeshView::clearMeasurement() {
    measure_.hasA = measure_.hasB = false;
    if (onMeasure) onMeasure(measure_);
}

bool MeshView::pickCell(int x, int y, PickResult& out) {
    const Mesh* m = renderedProxy_ && proxy_ ? proxy_.get() : mesh_;
    if (!m || fb_.width() == 0 || bounds.width <= 0 || bounds.height <= 0) return false;
    int px = static_cast<int>((x + 0.5) * fb_.width() / bounds.width);
    int py = static_cast<int>((y + 0.5) * fb_.height() / bounds.height);
    if (!renderer_.pick(*m, fb_, px, py, out)) return false;
    if (m != mesh_) {
        // Picked on the proxy: report the nearest real triangle is costly;
        // keep the position, drop the index.
        out.triangle = 0xFFFFFFFFu;
    }
    return true;
}

gfx::Image MeshView::renderImage(int w, int h, int samples) {
    if (w < 1 || h < 1 || !mesh_) return gfx::Image();
    if (samples < 1) samples = 1;
    RenderOptions o = options;
    o.pixelAspect = 1;
    Framebuffer fb(w * samples, h * samples);
    Camera c = camera;
    Renderer r;
    r.render(*mesh_, c, o, fb);
    return toImage(fb.downsampled(samples));
}

bool MeshView::changed(const gfx::ui::Painter& p, const gfx::Theme& t) {
    (void)t;
    if (dirty_ || !last_) return true;
    const State& s = *last_;
    return !sameCamera(s.cam, camera) || !sameOptions(s.opt, options) || s.mode != pixelMode || s.width != p.width() ||
           s.height != p.height() || s.mesh != mesh_ || (mesh_ && s.rev != mesh_->revision());
}

void MeshView::draw(gfx::ui::Painter& p, const gfx::Theme& t, bool focused) {
    double tnow = now();
    double dt = lastFrame_ > 0 ? tnow - lastFrame_ : 0;
    lastFrame_ = tnow;
    if (useThemeBackground) {
        options.background = mix(fromRgb(t.panel), fromRgb(t.background), 0.15f);
        options.background2 = fromRgb(t.background);
        options.gridColor = mix(fromRgb(t.dim), fromRgb(t.text), 0.2f);
    }
    if (!mesh_ || mesh_->empty()) {
        p.fill(t.background);
        p.text(p.bounds(), mesh_ ? "empty mesh" : "no model loaded", t.dim, gfx::Align::Center);
        return;
    }
    if (autoRotate && dt > 0 && dt < 1) {
        camera.orbit(static_cast<float>(autoRotateSpeed * dt), 0);
        dirty_ = true;
    }
    int across, down;
    float pa;
    cellPixels(pixelMode, across, down, pa);
    options.pixelAspect = pa;
    bool fast = adaptive && (moving() || autoRotate);
    int ss = fast ? 1 : std::max(1, std::min(4, supersample));
    bool useProxy = fast && proxyTriangles > 0 && mesh_->triangleCount() > proxyTriangles;
    if (useProxy && (!proxy_ || proxyFor_ != mesh_ || proxyRev_ != mesh_->revision())) {
        proxy_.reset(new Mesh(simplify(*mesh_, proxyTriangles)));
        proxyFor_ = mesh_;
        proxyRev_ = mesh_->revision();
    }
    bool need = changed(p, t) || renderedScale_ != ss || renderedProxy_ != useProxy;
    if (need && p.width() > 0 && p.height() > 0) {
        fb_.resize(p.width() * across * ss, p.height() * down * ss);
        RenderOptions o = options;
        if (useProxy) o.highlight = -1;
        const Mesh& m = useProxy ? *proxy_ : *mesh_;
        // The proxy has fewer vertices: keep the camera's depth range of the real mesh.
        renderer_.render(m, camera, o, fb_);
        image_ = toImage(fb_);
        if (!last_) last_.reset(new State);
        last_->cam = camera;
        last_->opt = options;
        last_->mode = pixelMode;
        last_->width = p.width();
        last_->height = p.height();
        last_->scale = ss;
        last_->mesh = mesh_;
        last_->rev = mesh_->revision();
        last_->proxy = useProxy;
        renderedScale_ = ss;
        renderedProxy_ = useProxy;
        dirty_ = false;
        double ms = renderer_.stats().milliseconds;
        fps_ = ms > 0 ? 1000.0 / ms : 0;
    }
    p.image(p.bounds(), image_, pixelMode, renderedScale_ > 1 ? gfx::Filter::Box : gfx::Filter::Nearest);
    if (measure_.hasA) drawMeasure(p, t);
    if (showGizmo) drawGizmo(p, t);
    if (showStats) {
        char b[128];
        std::snprintf(b, sizeof b, " %.0f ms · %zu tris%s · %dx ", renderer_.stats().milliseconds,
                      renderedProxy_ && proxy_ ? proxy_->triangleCount() : mesh_->triangleCount(),
                      renderedProxy_ ? " (preview)" : "", renderedScale_);
        p.text(p.width() - gfx::ui::columns(b), 0, b, t.dim, t.background);
    }
    if (focused && p.width() > 2) p.put(p.width() - 1, p.height() - 1, 0x25E2 /* ◢ */, t.focus);
}

void MeshView::drawGizmo(gfx::ui::Painter& p, const gfx::Theme& t) {
    int w = 9, h = 5;
    if (p.width() < w + 2 || p.height() < h + 2) return;
    int ox = 1, oy = p.height() - h - 1;
    gfx::ui::DotCanvas dots(w, h);
    float cx = w, cy = h * 2;  // centre in dots
    float rx = w - 2.0f, ry = h * 2 - 2.0f;
    Vec3 r = camera.right(), u = camera.up(), f = camera.forward();
    struct A {
        Vec3 d;
        Color c;
        char label;
        float depth;
    } axes[3] = {{Vec3(1, 0, 0), hexColor(0xFF5050), 'X', 0}, {Vec3(0, 1, 0), hexColor(0x50E050), 'Y', 0},
                 {Vec3(0, 0, 1), hexColor(0x5090FF), 'Z', 0}};
    for (int i = 0; i < 3; ++i) axes[i].depth = dot(axes[i].d, f);
    // Farthest first, so nearer axes draw over them.
    std::sort(axes, axes + 3, [](const A& a, const A& b) { return a.depth > b.depth; });
    for (int i = 0; i < 3; ++i) {
        float sx = dot(axes[i].d, r), sy = dot(axes[i].d, u);
        Color c = axes[i].depth > 0.2f ? scale(axes[i].c, 0.55f) : axes[i].c;
        dots.line(static_cast<int>(cx), static_cast<int>(cy), static_cast<int>(cx + sx * rx), static_cast<int>(cy - sy * ry), toRgb(c));
    }
    gfx::ui::Painter sub = p.sub(gfx::rect(ox, oy, w, h));
    dots.paint(sub);
    for (int i = 0; i < 3; ++i) {
        float sx = dot(axes[i].d, r), sy = dot(axes[i].d, u);
        int lx = static_cast<int>((cx + sx * (rx + 2)) / 2), ly = static_cast<int>((cy - sy * (ry + 3)) / 4);
        lx = std::max(0, std::min(w - 1, lx));
        ly = std::max(0, std::min(h - 1, ly));
        Color c = axes[i].depth > 0.2f ? scale(axes[i].c, 0.6f) : axes[i].c;
        sub.put(lx, ly, static_cast<std::uint32_t>(axes[i].label), toRgb(c), gfx::ui::Bold);
    }
    (void)t;
}

void MeshView::drawMeasure(gfx::ui::Painter& p, const gfx::Theme& t) {
    if (fb_.width() == 0) return;
    float sx = static_cast<float>(p.width()) / fb_.width(), sy = static_cast<float>(p.height()) / fb_.height();
    float ax, ay, bx, by;
    bool okA = renderer_.project(measure_.a, ax, ay);
    bool okB = measure_.hasB && renderer_.project(measure_.b, bx, by);
    gfx::Rgb mark = t.warn;
    if (okA && okB) {
        int x0 = static_cast<int>(ax * sx), y0 = static_cast<int>(ay * sy), x1 = static_cast<int>(bx * sx),
            y1 = static_cast<int>(by * sy);
        int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        for (int i = 1; i < steps; ++i) {
            int x = x0 + (x1 - x0) * i / steps, y = y0 + (y1 - y0) * i / steps;
            if (i % 2 == 0) p.put(x, y, 0x00B7 /* · */, mark, gfx::ui::Bold);
        }
        char b[64];
        std::snprintf(b, sizeof b, " %.3f ", measure_.distance());
        int lx = (x0 + x1) / 2 - gfx::ui::columns(b) / 2, ly = (y0 + y1) / 2 - 1;
        if (ly < 0) ly = (y0 + y1) / 2 + 1;
        p.text(lx, ly, b, t.accentText, t.accent, gfx::ui::Bold);
        p.put(x1, y1, 0x25C6 /* ◆ */, mark, gfx::ui::Bold);
    }
    if (okA) p.put(static_cast<int>(ax * sx), static_cast<int>(ay * sy), 0x25C6, mark, gfx::ui::Bold);
}

bool MeshView::handle(const gfx::ui::Event& e) {
    if (e.type == term::EventType::Mouse) {
        if (e.button == term::MouseButton::WheelUp) {
            zoom(1 / 1.15f);
            return true;
        }
        if (e.button == term::MouseButton::WheelDown) {
            zoom(1.15f);
            return true;
        }
        if (e.action == term::MouseAction::Press) {
            dragButton_ = (e.button == term::MouseButton::Left && !e.shift) ? 1 : 2;
            lastX_ = pressX_ = e.x;
            lastY_ = pressY_ = e.y;
            dragged_ = false;
            return true;
        }
        if (e.action == term::MouseAction::Drag && dragButton_) {
            int dx = e.x - lastX_, dy = e.y - lastY_;
            if (dx || dy) dragged_ = true;
            lastX_ = e.x;
            lastY_ = e.y;
            if (dragButton_ == 1) {
                // A full drag across the widget turns about 360 / 180 degrees.
                float w = std::max(10, bounds.width), h = std::max(5, bounds.height);
                camera.orbit(-dx * 360.0f / w, dy * 180.0f / h);
            } else {
                camera.pan(-static_cast<float>(dx) / std::max(1, bounds.height) * 0.5f, static_cast<float>(dy) / std::max(1, bounds.height));
            }
            touch();
            return true;
        }
        if (e.action == term::MouseAction::Release) {
            bool click = dragButton_ && !dragged_;
            int button = dragButton_;
            dragButton_ = 0;
            lastMove_ = now();
            dirty_ = true;
            if (click && button == 1) {
                PickResult hit;
                double t = now();
                bool dbl = t - lastClick_ < 0.4 && std::abs(e.x - lastClickX_) <= 1 && std::abs(e.y - lastClickY_) <= 1;
                lastClick_ = t;
                lastClickX_ = e.x;
                lastClickY_ = e.y;
                if (pickCell(e.x, e.y, hit)) {
                    if (dbl) {
                        camera.target = hit.position;
                        touch();
                    } else if (measuring) {
                        if (!measure_.hasA || measure_.hasB) {
                            measure_.a = hit.position;
                            measure_.hasA = true;
                            measure_.hasB = false;
                        } else {
                            measure_.b = hit.position;
                            measure_.hasB = true;
                        }
                        if (onMeasure) onMeasure(measure_);
                    }
                    if (onPick) onPick(hit);
                } else if (onPickNothing) {
                    onPickNothing();
                }
            }
            return true;
        }
        return false;
    }
    if (e.type != term::EventType::Key) return false;
    float step = 10;
    if (e.isKey(term::KeyLeft)) e.shift ? pan(-0.08f, 0) : orbit(-step, 0);
    else if (e.isKey(term::KeyRight)) e.shift ? pan(0.08f, 0) : orbit(step, 0);
    else if (e.isKey(term::KeyUp)) e.shift ? pan(0, 0.08f) : orbit(0, step);
    else if (e.isKey(term::KeyDown)) e.shift ? pan(0, -0.08f) : orbit(0, -step);
    else if (e.isChar('+') || e.isChar('=')) zoom(1 / 1.2f);
    else if (e.isChar('-') || e.isChar('_')) zoom(1.2f);
    else if (e.isChar('[')) {
        camera.spin(-10);
        touch();
    } else if (e.isChar(']')) {
        camera.spin(10);
        touch();
    } else
        return false;
    return true;
}

}  // namespace stlx

// ============================================================ LayerGauge ==

namespace stlx {

namespace {

const char* const kEighths[9] = {"", "\u258F", "\u258E", "\u258D", "\u258C", "\u258B", "\u258A", "\u2589", "\u2588"};

std::string zLabel(float z, float range) {
    char buf[32];
    std::snprintf(buf, sizeof buf, range >= 100 ? "%.0f" : (range >= 10 ? "%.1f" : "%.2f"), z);
    return buf;
}

int textWidth(const std::string& s) { return gfx::ui::columns(s); }

// 1, 2 or 5 times a power of ten, at least `raw`.
double niceStep(double raw) {
    if (!(raw > 0)) return 1;
    double p = std::pow(10.0, std::floor(std::log10(raw)));
    double m = raw / p;
    return (m <= 1 ? 1 : (m <= 2 ? 2 : (m <= 5 ? 5 : 10))) * p;
}

}  // namespace

LayerGauge::LayerGauge()
    : color(gfx::rgb(0xFF, 0x8A, 0x1E)), count_(1), value_(1), bottom_(0), height_z_(0.2f), top_(0.2f), height_(0),
      hoverLayer_(0), hoverAt_(-1), dragging_(false) {}

void LayerGauge::setRange(int count, float bottom, float layerHeight, float top) {
    count_ = std::max(1, count);
    bottom_ = bottom;
    height_z_ = layerHeight > 0 ? layerHeight : 0.2f;
    top_ = std::max(top, bottom);
    value_ = std::max(1, std::min(count_, value_));
}

void LayerGauge::setValue(int layer) { value_ = std::max(1, std::min(count_, layer)); }

float LayerGauge::zOf(int layer) const {
    if (layer >= count_) return top_;
    return std::min(top_, bottom_ + std::max(1, layer) * height_z_);
}

int LayerGauge::trackTop() const { return compact() ? 0 : 2; }
int LayerGauge::trackRows() const { return std::max(1, compact() ? height_ : height_ - 4); }

int LayerGauge::layerAtRow(int y) const {
    int t = trackRows(), r = y - trackTop();
    if (r < 0 || r >= t) return 0;
    if (r == 0) return count_;  // the end rows reach the ends
    if (r == t - 1) return 1;
    // Row 0 = the top; the row covers the layers whose middle falls in it.
    double f = (t - r) / static_cast<double>(t);  // the row's top edge, 0..1 of the height
    int layer = static_cast<int>(std::ceil(f * count_ - 1e-9));
    // Pick the middle layer of the row when it covers several.
    double f0 = (t - r - 1) / static_cast<double>(t);
    int below = static_cast<int>(std::ceil(f0 * count_ - 1e-9)) + 1;
    layer = (std::max(1, below) + layer + 1) / 2;
    return std::max(1, std::min(count_, layer));
}

int LayerGauge::rowOfLayer(int layer) const {
    int t = trackRows();
    double f = (std::max(1, std::min(count_, layer)) - 0.5) / count_;
    int r = t - 1 - static_cast<int>(std::floor(f * t));
    return trackTop() + std::max(0, std::min(t - 1, r));
}

gfx::ui::Extent LayerGauge::preferredSize(int, int) const { return gfx::ui::extent(16, 0); }

void LayerGauge::change(int layer) {
    layer = std::max(1, std::min(count_, layer));
    if (layer == value_) return;
    value_ = layer;
    if (onChange) onChange(layer);
}

void LayerGauge::draw(gfx::ui::Painter& p, const gfx::Theme& th, bool focused) {
    height_ = p.height();
    const int W = p.width();
    if (W <= 0 || height_ <= 0) return;
    const gfx::Rgb bg = th.panel, text = th.text, dim = th.dim;
    const gfx::Rgb printed = color, printedDim = gfx::lerp(bg, color, 0.42);
    const gfx::Rgb track = gfx::lerp(bg, dim, 0.35), thumbBg = gfx::lerp(bg, color, 0.28);
    p.fill(bg);
    // A thin rule on the left edge, separating the gauge from the view.
    for (int y = 0; y < height_; ++y) p.put(0, y, 0x2502, focused ? th.focus : th.border, bg);
    const int x0 = 1, w = W - 1;
    double now = app() ? app()->now() : 0;
    bool hover = hoverLayer_ > 0 && now - hoverAt_ < 1.5 && !dragging_;
    const float range = top_ - bottom_;
    if (!compact()) {
        // Header: the up arrow and the layer shown.
        p.text(gfx::rect(x0, 0, w, 1), value_ < count_ ? "\u25B2" : "\u25B3", value_ < count_ ? text : dim, gfx::Align::Center);
        std::string cur = std::to_string(static_cast<long long>(value_)) + "/" + std::to_string(static_cast<long long>(count_));
        p.text(gfx::rect(x0, 1, w, 1), cur, color, gfx::Align::Center, gfx::ui::Bold);
        std::string zt = "z " + zLabel(zOf(value_), std::max(range, 1.0f) < 10 ? 1.0f : range);
        p.text(gfx::rect(x0, height_ - 2, w, 1), zt, text, gfx::Align::Center);
        p.text(gfx::rect(x0, height_ - 1, w, 1), value_ > 1 ? "\u25BC" : "\u25BD", value_ > 1 ? text : dim, gfx::Align::Center);
    }
    const int t = trackRows(), top = trackTop();
    // Columns: z labels | track (2) | profile.
    const int labelW = std::max(0, std::min(5, w - 6));
    const int trackX = x0 + labelW + (labelW ? 1 : 0), profX = trackX + 3, profW = std::max(0, x0 + w - profX);
    // The profile, one value per row (the largest of the layers in it).
    std::vector<float> rowVal(static_cast<size_t>(t), 0.0f);
    float peak = 0;
    if (!profile.empty() && profW > 0) {
        for (size_t i = 0; i < profile.size() && i < static_cast<size_t>(count_); ++i) {
            int r = rowOfLayer(static_cast<int>(i) + 1) - top;
            rowVal[static_cast<size_t>(r)] = std::max(rowVal[static_cast<size_t>(r)], profile[i]);
            peak = std::max(peak, profile[i]);
        }
    }
    const int curRow = rowOfLayer(value_);
    const int hovRow = hover ? rowOfLayer(hoverLayer_) : -1;
    // Tick labels: round heights about every 4 rows, never next to the
    // current or hovered row or to another label.
    std::vector<std::string> ticks(static_cast<size_t>(t));
    if (range > 0) {
        double step = niceStep(range / std::max(1.0, t / 4.0));
        std::vector<bool> used(static_cast<size_t>(t), false);
        for (double z = std::ceil(bottom_ / step - 1e-6) * step; z <= top_ + step * 1e-6; z += step) {
            double f = (z - bottom_) / range;
            int r = t - 1 - static_cast<int>(std::floor(f * t));
            r = std::max(0, std::min(t - 1, r));
            int y = top + r;
            if (std::abs(y - curRow) <= 1 || (hovRow >= 0 && std::abs(y - hovRow) <= 1)) continue;
            if ((r > 0 && used[static_cast<size_t>(r - 1)]) || used[static_cast<size_t>(r)] ||
                (r + 1 < t && used[static_cast<size_t>(r + 1)]))
                continue;
            char buf[32];
            std::snprintf(buf, sizeof buf, step >= 1 ? "%.0f" : (step >= 0.1 ? "%.1f" : "%.2f"), std::fabs(z) < step * 1e-6 ? 0.0 : z);
            ticks[static_cast<size_t>(r)] = buf;
            used[static_cast<size_t>(r)] = true;
        }
    }
    for (int r = 0; r < t; ++r) {
        int y = top + r;
        int layer = layerAtRow(y);
        bool isCur = y == curRow, isPrinted = layer <= value_, isHov = y == hovRow;
        gfx::Rgb rowBg = isCur ? thumbBg : (isHov ? gfx::lerp(bg, dim, 0.18) : bg);
        if (rowBg.r != bg.r || rowBg.g != bg.g || rowBg.b != bg.b) p.fill(gfx::rect(x0, y, w, 1), rowBg);
        // Labels.
        if (labelW) {
            std::string lab;
            gfx::Rgb lc = dim;
            std::uint8_t attrs = gfx::ui::Plain;
            if (isCur) {
                lab = std::to_string(static_cast<long long>(value_));
                lc = color;
                attrs = gfx::ui::Bold;
            } else if (isHov) {
                lab = std::to_string(static_cast<long long>(hoverLayer_));
                lc = text;
            } else {
                lab = ticks[static_cast<size_t>(r)];
                if (!lab.empty()) {  // a tick mark joins the label to the track
                    p.put(trackX - 1, y, 0x2500, gfx::lerp(bg, dim, 0.6), rowBg);
                }
            }
            if (textWidth(lab) > labelW) lab = lab.substr(lab.size() - labelW);
            if (!lab.empty()) p.text(x0 + labelW - textWidth(lab), y, lab, lc, rowBg, attrs);
        }
        // The track: printed rows filled, the rest a thin line; the current
        // row shows how far into the row the layer is (eighth blocks).
        if (isCur) {
            p.put(trackX, y, 0x2588, gfx::rgb(255, 255, 255), rowBg);
            p.put(trackX + 1, y, 0x2588, gfx::rgb(255, 255, 255), rowBg);
            if (profX - 1 >= trackX + 2) p.put(trackX + 2, y, 0x25B6, gfx::rgb(255, 255, 255), rowBg);
        } else if (isPrinted) {
            p.put(trackX, y, 0x2588, printed, rowBg);
            p.put(trackX + 1, y, 0x2588, printed, rowBg);
        } else {
            p.put(trackX, y, 0x2590, track, rowBg);
            p.put(trackX + 1, y, 0x258C, track, rowBg);
        }
        // The profile bar.
        if (peak > 0 && profW > 0) {
            int units = static_cast<int>(std::floor(rowVal[static_cast<size_t>(r)] / peak * profW * 8 + 0.5));
            if (rowVal[static_cast<size_t>(r)] > 0 && units == 0) units = 1;
            gfx::Rgb pc = isCur ? color : (isPrinted ? printedDim : gfx::lerp(bg, dim, 0.55));
            for (int c = 0; c < profW && units > 0; ++c, units -= 8) {
                const char* g = kEighths[std::min(8, units)];
                p.text(profX + c, y, g, pc, rowBg);
            }
        }
    }
}

bool LayerGauge::handle(const gfx::ui::Event& e) {
    using namespace gfx::terminal;
    height_ = bounds.height > 0 ? bounds.height : height_;
    if (e.type == EventType::Key) {
        if (e.key == KeyUp) change(value_ + 1);
        else if (e.key == KeyDown) change(value_ - 1);
        else if (e.key == KeyPageUp) change(value_ + 10);
        else if (e.key == KeyPageDown) change(value_ - 10);
        else if (e.key == KeyHome) change(1);
        else if (e.key == KeyEnd) change(count_);
        else return false;
        return true;
    }
    if (e.type != EventType::Mouse) return false;
    if (e.button == MouseButton::WheelUp) {
        change(value_ + (e.shift ? 10 : 1));
        return true;
    }
    if (e.button == MouseButton::WheelDown) {
        change(value_ - (e.shift ? 10 : 1));
        return true;
    }
    if (e.action == MouseAction::Move) {
        hoverLayer_ = layerAtRow(e.y);
        hoverAt_ = app() ? app()->now() : 0;
        return true;
    }
    if (e.action == MouseAction::Release) {
        dragging_ = false;
        return true;
    }
    if (e.button != MouseButton::Left && e.action != MouseAction::Drag) return false;
    if (e.action == MouseAction::Press && !compact()) {
        if (e.y <= 0) {  // the arrows
            change(value_ + 1);
            return true;
        }
        if (e.y >= height_ - 1) {
            change(value_ - 1);
            return true;
        }
    }
    // Press or drag: the layer under the pointer (above / below the track: the ends).
    int t = trackRows(), r = e.y - trackTop();
    int layer = r < 0 ? count_ : (r >= t ? 1 : layerAtRow(e.y));
    dragging_ = true;
    hoverLayer_ = 0;
    change(layer);
    return true;
}

}  // namespace stlx

// ============================================================== LayerMap ==

namespace stlx {

LayerMap::LayerMap()
    : pixelMode(gfx::ui::PixelMode::Quadrants), supersample(2), mesh_(0), z_(0), h_(0.2f), rev_(0), renderedMesh_(0),
      renderedZ_(-1e30f), renderedH_(0), renderedW_(0), renderedH2_(0), renderedMode_(-1) {}

void LayerMap::show(const Mesh* mesh, float z, float layerHeight) {
    mesh_ = mesh;
    z_ = z;
    h_ = layerHeight > 0 ? layerHeight : 0.2f;
}

gfx::ui::Extent LayerMap::sizeFor(int rows, int maxColumns) const {
    rows = std::max(4, rows);
    double aspect = 1;  // footprint width / depth
    if (mesh_ && !mesh_->empty()) {
        Box3 b = mesh_->bounds();
        aspect = std::max(1e-3f, b.max.x - b.min.x) / std::max(1e-3f, b.max.y - b.min.y);
        aspect = std::max(0.25, std::min(4.0, aspect));
    }
    int inner = rows - 3;  // frame top, caption, frame bottom
    int cols = static_cast<int>(std::ceil(inner * 2.0 * aspect)) + 2;
    cols = std::max(20, cols);
    if (maxColumns > 0 && cols > maxColumns) {
        cols = maxColumns;
        inner = std::max(2, static_cast<int>(std::ceil((cols - 2) / (2.0 * aspect))));
        rows = std::min(rows, inner + 3);
    }
    return gfx::ui::extent(cols, rows);
}

void LayerMap::draw(gfx::ui::Painter& p, const gfx::Theme& th, bool focused) {
    const int W = p.width(), H = p.height();
    if (W < 4 || H < 4) return;
    p.panel(p.bounds(), focused ? th.focus : th.border, th.panel, gfx::ui::Border::Rounded, title);
    gfx::Rect in = gfx::rect(1, 1, W - 2, H - 3);
    if (!mesh_ || mesh_->empty() || in.width <= 0 || in.height <= 0) return;
    int across = 1, down = 1;
    float pa = 1;
    cellPixels(pixelMode, across, down, pa);
    int ss = std::max(1, std::min(4, supersample));
    int pw = in.width * across, ph = in.height * down;
    if (renderedMesh_ != mesh_ || rev_ != mesh_->revision() || renderedZ_ != z_ || renderedH_ != h_ || renderedW_ != pw ||
        renderedH2_ != ph || renderedMode_ != static_cast<int>(pixelMode)) {
        Framebuffer fb(pw * ss, ph * ss);
        LayerStyle st = style;
        st.pixelAspect = pa;
        st.background = fromRgb(th.panel);
        picture_ = renderLayer(*mesh_, z_, h_, fb, st);
        image_ = toImage(ss > 1 ? fb.downsampled(ss) : fb);
        renderedMesh_ = mesh_;
        rev_ = mesh_->revision();
        renderedZ_ = z_;
        renderedH_ = h_;
        renderedW_ = pw;
        renderedH2_ = ph;
        renderedMode_ = static_cast<int>(pixelMode);
    }
    p.image(in, image_, pixelMode);
    std::string cap = caption;
    if (cap.empty()) {
        char buf[96];
        if (picture_.area <= 0) std::snprintf(buf, sizeof buf, "empty layer");
        else if (picture_.overhangArea > picture_.area * 0.005f)
            std::snprintf(buf, sizeof buf, "area %.1f  overhang %.1f", picture_.area, picture_.overhangArea);
        else std::snprintf(buf, sizeof buf, "area %.1f  grid %g", picture_.area, picture_.gridStep);
        cap = buf;
    }
    gfx::Rgb cc = picture_.overhangArea > picture_.area * 0.005f ? toRgb(style.overhang) : th.dim;
    p.text(gfx::rect(1, H - 2, W - 2, 1), cap, cc, gfx::Align::Center);
}

bool LayerMap::handle(const gfx::ui::Event& e) {
    using namespace gfx::terminal;
    if (e.type != EventType::Mouse) return false;
    if (e.button == MouseButton::WheelUp || e.button == MouseButton::WheelDown) {
        int d = (e.button == MouseButton::WheelUp ? 1 : -1) * (e.shift ? 10 : 1);
        if (onStep) onStep(d);
        return true;
    }
    return e.action == MouseAction::Press || e.action == MouseAction::Release || e.action == MouseAction::Drag;
}

}  // namespace stlx

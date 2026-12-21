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
           sameColor(a.layerColor, b.layerColor) && a.showObjects == b.showObjects &&
           sameColor(a.groupColor, b.groupColor) && a.maxObjectBoxes == b.maxObjectBoxes &&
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

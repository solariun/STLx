// ============================================================================
//  STLx - Graphicx adapter: meshes in a text terminal.
//  C++11.  Needs Graphicx (https://github.com/solariun/Graphicx).
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/gfx/gfx.h
//
//  What this file does
//  -------------------
//  Joins the core library (stlx/stlx.h, no dependencies) to Graphicx:
//    toImage()      a Framebuffer as a gfx::Image
//    printMesh()    a mesh drawn as terminal text, for printing (no UI)
//    MeshView       a Graphicx widget: an interactive 3D view of a mesh
//                   that any Graphicx program can put in its layout
//
//  MeshView renders only when something changed (camera, options, size,
//  mesh), supersamples when idle and drops to one sample (and a simplified
//  proxy for meshes over `proxyTriangles`) while the mouse moves it, so
//  millions of triangles stay smooth to orbit.
//
//  Mouse: left drag orbits, right / middle drag or Shift+drag pans, the
//  wheel zooms, a click picks (onPick), a double click centres the orbit
//  on the point clicked.  Keys (while focused): arrows orbit, Shift+arrows
//  pan, + / - zoom, [ / ] roll.
//
//      stlx::MeshView view;
//      view.setMesh(&mesh);              // the view does not own it
//      app.setLayout(gfx::ui::column().add(view, gfx::ui::flex()));
// ============================================================================
#ifndef STLX_GFX_GFX_H
#define STLX_GFX_GFX_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <graphicx/ui.h>
#include <graphicx/widgets.h>

#include "../stlx.h"

namespace stlx {

gfx::Image toImage(const Framebuffer& fb);
inline gfx::Rgb toRgb(Color c) { return gfx::rgb(c.r, c.g, c.b); }
inline Color fromRgb(gfx::Rgb c) { return color(c.r, c.g, c.b); }

// Pixels per cell and the pixel shape for a Graphicx pixel mode (a cell
// is about twice as tall as it is wide).
void cellPixels(gfx::ui::PixelMode mode, int& across, int& down, float& pixelAspect);
const char* pixelModeName(gfx::ui::PixelMode mode);
bool parsePixelMode(const std::string& name, gfx::ui::PixelMode& mode);

// A mesh rendered into columns x rows cells and returned as text with
// colour escapes (truecolor or 256), ready to print.  The camera is framed
// on the mesh from `view` unless `camera` is given.
std::string printMesh(const Mesh& mesh, int columns, int rows, const RenderOptions& options,
                      gfx::ui::PixelMode mode = gfx::ui::PixelMode::HalfBlocks, View view = View::Iso,
                      const Camera* camera = 0, gfx::ColorMode colors = gfx::ColorMode::TrueColor, int supersample = 2);

class MeshView : public gfx::ui::Widget {
public:
    MeshView();
    ~MeshView();

    // ---- what is shown
    // The mesh (not owned; 0 = none).  reframe: fit the camera to it.
    void setMesh(const Mesh* mesh, bool reframe = true);
    const Mesh* mesh() const { return mesh_; }

    Camera camera;
    RenderOptions options;
    gfx::ui::PixelMode pixelMode;  // default HalfBlocks
    int supersample;               // 1..4 samples per pixel side when idle (default 2)
    bool adaptive;                 // fast preview while moving (default true)
    size_t proxyTriangles;         // above this, moves use a simplified copy (default 250 000; 0 = never)
    bool autoRotate;               // turntable
    float autoRotateSpeed;         // degrees per second (default 25)
    bool showGizmo;                // the axis triad in the corner (default true)
    bool showStats;                // render time and triangles in the corner (default false)
    bool measuring;                // clicks add measurement points (two = a distance)
    bool useThemeBackground;       // the theme's colours behind the model (default true)

    // ---- camera helpers (the next frame shows them)
    void frame();                  // fit the whole mesh
    void setView(View v, bool reframe = true);
    void orbit(float dYaw, float dPitch);
    void pan(float dx, float dy);
    void zoom(float factor);
    void resetCamera();

    // ---- measurement
    struct Measure {
        Vec3 a, b;
        bool hasA, hasB;
        float distance() const { return stlx::distance(a, b); }
    };
    const Measure& measurement() const { return measure_; }
    void clearMeasurement();

    // ---- picking: what is under cell (x, y) of the widget (local)
    bool pickCell(int x, int y, PickResult& out);

    // ---- callbacks
    std::function<void(const PickResult&)> onPick;     // a click on the model
    std::function<void()> onPickNothing;               // a click on the background
    std::function<void(const Measure&)> onMeasure;     // a measurement changed
    std::function<void()> onCameraChange;

    // ---- offscreen: the current view rendered at width x height pixels
    // (any size, e.g. for a PNG), supersampled `samples` times.
    gfx::Image renderImage(int width, int height, int samples = 2);
    // Forces a new render on the next draw.
    void invalidate() { dirty_ = true; }
    // Last render: time and what the renderer reported.
    const RenderStats& stats() const { return renderer_.stats(); }
    double fps() const { return fps_; }
    bool moving() const;

    // ---- Widget
    bool focusable() const { return enabled; }
    void draw(gfx::ui::Painter& p, const gfx::Theme& theme, bool focused);
    bool handle(const gfx::ui::Event& e);

private:
    struct State;
    bool changed(const gfx::ui::Painter& p, const gfx::Theme& t);
    void drawGizmo(gfx::ui::Painter& p, const gfx::Theme& t);
    void drawMeasure(gfx::ui::Painter& p, const gfx::Theme& t);
    double now() const;
    void touch();

    const Mesh* mesh_;
    std::unique_ptr<Mesh> proxy_;
    std::uint64_t proxyRev_;
    const Mesh* proxyFor_;
    Renderer renderer_;
    Framebuffer fb_;
    gfx::Image image_;
    std::unique_ptr<State> last_;
    bool dirty_;
    int dragButton_;   // 0 none, 1 orbit, 2 pan
    int lastX_, lastY_, pressX_, pressY_;
    bool dragged_;
    double lastMove_, lastFrame_, lastClick_;
    int lastClickX_, lastClickY_;
    double fps_;
    int renderedScale_;  // supersampling of the image now shown
    bool renderedProxy_;
    Measure measure_;
};

}  // namespace stlx

#endif

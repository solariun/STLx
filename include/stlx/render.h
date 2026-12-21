// ============================================================================
//  STLx - load, analyse and render STL meshes.  C++11, no dependencies.
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/render.h
//
//  What this file does
//  -------------------
//  A software renderer for meshes, into a Framebuffer of RGB pixels with a
//  depth and a triangle id per pixel.  It knows nothing about terminals:
//  stlx/gfx/ turns a Framebuffer into Graphicx cells, and any other program
//  can save it, blit it or send it anywhere.
//
//  Pipeline (all of it on every core, in bands of rows):
//    1. every vertex to clip space once
//    2. triangles clipped at the near plane and rasterised into depth +
//       triangle id + perspective-correct barycentrics (no shading yet, so
//       millions of overlapping triangles cost little)
//    3. each pixel shaded once: material or colour mode, three lights
//       (Blinn-Phong in linear light), back faces in their own colour
//    4. screen-space ambient occlusion and outlines from the depth buffer
//    5. lines on top with a depth test: edges, silhouettes, grid, axes,
//       bounding box; a floor shadow
//
//  RenderMode says how the geometry looks (shaded, wireframe, hidden line,
//  points, x-ray); ColorMode says where colour comes from (a material,
//  the file's colours, normals, height, depth, slope, shells, overhangs).
//
//      stlx::Framebuffer fb(320, 200);
//      stlx::Renderer renderer;
//      stlx::RenderOptions options;           // shaded, "clay", studio light
//      camera.frame(mesh.bounds(), fb.aspect());
//      renderer.render(mesh, camera, options, fb);
// ============================================================================
#ifndef STLX_RENDER_H
#define STLX_RENDER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "camera.h"
#include "mesh.h"

namespace stlx {

// --------------------------------------------------------------- choices --

enum class RenderMode {
    Shaded,      // smooth shading (corner normals with a crease angle)
    Flat,        // one normal per triangle: facets visible
    ShadedWire,  // shaded with every edge drawn on top
    HiddenLine,  // flat paper surfaces, feature edges and silhouettes (technical drawing)
    Wireframe,   // every edge, see-through, dimmer with depth
    Points,      // the vertices
    XRay         // see-through glow: brighter where surfaces are edge-on
};
enum class ColorMode {
    Material,    // the material's colour
    FileColors,  // the colours stored in the STL (the material where none)
    Normals,     // the world normal as RGB
    Height,      // a colormap along Z
    Depth,       // a colormap by distance from the camera
    Slope,       // a colormap by the angle from horizontal
    Shells,      // a colour per connected part
    Overhang     // the material, overhangs (needing support) in red
};
enum class Colormap { Turbo, Viridis, Magma, Ocean, Heat, Gray };
enum class LightRig {
    Studio,     // key light upper left, fill right, rim behind
    Headlight,  // one light from the camera
    Top,        // from above (world Z), soft
    Dramatic    // one hard light from the side, little fill
};

const char* renderModeName(RenderMode m);
const char* colorModeName(ColorMode m);
const char* colormapName(Colormap m);
const char* lightRigName(LightRig r);
// Parse the names above ("shaded", "hidden-line", "file-colors" ...).
bool parseRenderMode(const std::string& s, RenderMode& out);
bool parseColorMode(const std::string& s, ColorMode& out);
bool parseColormap(const std::string& s, Colormap& out);
bool parseLightRig(const std::string& s, LightRig& out);

// t in 0..1.
Color colormap(Colormap map, float t);

// --------------------------------------------------------------- material --

struct Material {
    std::string name;
    Color base;          // surface colour (sRGB)
    Color back;          // inside / back faces (cut views, open meshes)
    float ambient;       // 0..1
    float specular;      // 0..1
    float shininess;     // Blinn exponent
    bool metal;          // highlights tinted by the base colour
};
// clay, white, orange, red, gray, steel, gold, copper, jade, obsidian,
// ivory, blue, purple, amber.
const std::vector<Material>& materials();
// By name; false (and clay) when unknown.
bool findMaterial(const std::string& name, Material& out);

// ---------------------------------------------------------------- options --

struct RenderOptions {
    RenderOptions();
    RenderMode mode;
    ColorMode colorMode;
    Colormap colormap;      // Height, Depth, Slope
    Material material;
    LightRig lights;
    float lightIntensity;   // multiplies every light (default 1)
    float exposure;         // multiplies the result (default 1)

    float pixelAspect;      // pixel width / height (half blocks 1; quadrants 0.5)
    float creaseAngle;      // Shaded: smooth across edges sharper than this? no: smooth below it (default 40)
    float featureAngle;     // feature edges: dihedral angle above this (default 30)
    bool cullBackFaces;     // skip triangles facing away (faster; wrong for open meshes)
    bool ambientOcclusion;  // screen-space AO (default on)
    float aoStrength;       // 0..1 (default 0.6)
    bool outline;           // dark contours where depth jumps (default on)
    bool showEdges;         // feature edges over shaded modes
    // Every triangle edge drawn over any render mode (the Wireframe and
    // Shaded + wire modes always draw them), depth-tested, in edgeColor at
    // wireOpacity; open edges in red.
    bool showWireframe;
    float wireOpacity;      // 0..1 (default 0.55)
    bool showGrid;          // a floor grid under the model
    bool showShadow;        // the model's shadow straight down on the floor
    bool showBounds;        // bounding box
    bool showAxes;          // X (red), Y (green), Z (blue) from the origin
    // A cut: hides everything on the far side of a plane across one axis
    // at `clipPosition` (0..1 of the model's size); the inside shows in the
    // back colour.
    bool clip;
    int clipAxis;           // 0 x, 1 y, 2 z
    float clipPosition;     // 0..1
    bool clipFlip;          // keep the other side
    float overhangAngle;    // degrees from vertical (default 45)
    // Slicer preview: the model as printed up to the layer whose top is at
    // world z = layerZ.  Everything above is cut away (this replaces the
    // cut plane while on), the inside shows in layerColor, the current
    // layer's band is tinted with it and outlined (sliceZ), printed layers
    // are striped every layerHeight where they are at least 3 pixels tall,
    // and the whole model's box stays as a faint frame.
    bool layerPreview;
    float layerHeight;      // default 0.2
    float layerZ;           // world z of the current layer's top
    Color layerColor;
    // A box around every object (labelObjects: the separate parts) in its own
    // colour (the Shells palette), and a larger dashed box around every
    // group (the solids of a multi-solid file, Mesh::groupNames) in
    // groupColor; objects inside a group keep their own boxes.  At most
    // maxObjectBoxes objects (the largest).
    bool showObjects;
    bool colorObjects;      // with showObjects and the Material colour mode: each object painted in its colour (default true)
    Color groupColor;
    int maxObjectBoxes;     // default 256
    // In the Material colour mode, the triangles of this group
    // (Mesh::groupOf) in highlightGroupColor, e.g. the supports of a model
    // (withSupports) — -1 = none.
    int highlightGroup;
    Color highlightGroupColor;

    Color background;       // top
    Color background2;      // bottom (a vertical gradient; = background for flat)
    Color edgeColor;        // edges and wireframe (Wireframe uses the material colour)
    Color gridColor;
    Color highlightColor;   // the highlighted triangle
    std::int64_t highlight; // a triangle drawn in highlightColor (-1 none)
    int threads;            // 0 = every core
};

// ------------------------------------------------------------ framebuffer --

class Framebuffer {
public:
    Framebuffer(int width = 0, int height = 0);
    void resize(int width, int height);
    int width() const { return width_; }
    int height() const { return height_; }
    // Image aspect (width / height) for pixels `pixelAspect` wide.
    float aspect(float pixelAspect = 1) const {
        return height_ > 0 ? width_ * pixelAspect / height_ : 1;
    }
    Color& at(int x, int y) { return color_[static_cast<size_t>(y) * width_ + x]; }
    const Color& at(int x, int y) const { return color_[static_cast<size_t>(y) * width_ + x]; }
    const std::vector<Color>& colors() const { return color_; }
    // NDC depth (-1 near .. 1 far; > 1 = nothing).
    float depth(int x, int y) const { return depth_[static_cast<size_t>(y) * width_ + x]; }
    // The triangle seen at a pixel (kNoTriangle = background).
    std::uint32_t triangle(int x, int y) const { return id_[static_cast<size_t>(y) * width_ + x]; }
    // Each block of factor x factor pixels averaged into one (supersampling).
    Framebuffer downsampled(int factor) const;
    // Binary PPM (P6), the simplest picture format, for programs without
    // Graphicx.
    std::string ppm() const;

    static const std::uint32_t kNoTriangle = 0xFFFFFFFFu;

private:
    friend class Renderer;
    int width_, height_;
    std::vector<Color> color_;
    std::vector<float> depth_;
    std::vector<std::uint32_t> id_;
    std::vector<float> baryU_, baryV_;
};

struct RenderStats {
    RenderStats() : triangles(0), drawn(0), edges(0), milliseconds(0), threads(1) {}
    size_t triangles;     // in the mesh
    size_t drawn;         // reached the raster stage
    size_t edges;         // lines drawn
    double milliseconds;  // the whole render
    int threads;
};

struct PickResult {
    std::uint32_t triangle;
    Vec3 position;  // world
    Vec3 normal;    // the triangle's
    float distance; // from the eye
};

// ---------------------------------------------------------------- Renderer --

class Renderer {
public:
    Renderer();
    ~Renderer();

    void render(const Mesh& mesh, const Camera& camera, const RenderOptions& options, Framebuffer& fb);
    const RenderStats& stats() const { return stats_; }

    // After render(): where a world point lands in the framebuffer (pixel
    // coordinates, 0,0 top-left); false behind the camera.
    bool project(const Vec3& world, float& px, float& py) const;
    // What is under pixel (px, py) of the last framebuffer.
    bool pick(const Mesh& mesh, const Framebuffer& fb, int px, int py, PickResult& out) const;
    // The shell index of every triangle (cached; the Shells colour mode).
    // Per triangle, its object (labelObjects: the Shells colours, the object
    // boxes), cached per mesh revision.
    const std::vector<std::uint32_t>& shells(const Mesh& mesh, size_t* count = 0);
    // Drops cached data (smooth normals, edges, shells).
    void invalidate();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    RenderStats stats_;
    Renderer(const Renderer&);
    Renderer& operator=(const Renderer&);
};

// ------------------------------------------------------------- one layer --
// A layer seen from straight above, as the printer lays it down: the
// slice at the middle of the layer, its inside filled (even-odd, so holes
// stay open) and its outline drawn, over a grid.  The model's whole
// footprint fits the picture, so a layer keeps its place and scale while
// stepping through them.  With showBelow the layer under it shows as a
// faint ghost, and the parts of this layer with nothing under them
// (overhangs: they need support or bridging) are drawn in `overhang`.
struct LayerStyle {
    LayerStyle();
    Color background, grid, fill, outline, overhang, below;
    float pixelAspect;  // width / height of a pixel of fb (terminal pixels are tall)
    bool showBelow;
};
struct LayerPicture {
    float area;          // printed area of the layer (from the picture's pixels)
    float overhangArea;  // of it, with nothing under it
    float gridStep;      // world size of a grid square
    LayerPicture() : area(0), overhangArea(0), gridStep(0) {}
};
// The layer [z - layerHeight, z] of `mesh` into fb (fb keeps its size).
LayerPicture renderLayer(const Mesh& mesh, float z, float layerHeight, Framebuffer& fb,
                         const LayerStyle& style = LayerStyle());

}  // namespace stlx

#endif

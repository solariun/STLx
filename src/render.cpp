// STLx - src/render.cpp: the software renderer (deferred, banded across threads).
// SPDX-License-Identifier: MIT
#include "stlx/render.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <cstdio>
#include <cstring>
#include <thread>

#include "stlx/analysis.h"

namespace stlx {

// ------------------------------------------------------------------ names --

namespace {
struct NamePair {
    const char* name;
    int value;
};
const NamePair kModes[] = {{"shaded", 0}, {"flat", 1}, {"shaded-wire", 2}, {"hidden-line", 3}, {"wireframe", 4}, {"points", 5}, {"xray", 6}};
const NamePair kColors[] = {{"material", 0}, {"file-colors", 1}, {"normals", 2}, {"height", 3},
                            {"depth", 4},    {"slope", 5},       {"shells", 6},  {"overhang", 7}};
const NamePair kMaps[] = {{"turbo", 0}, {"viridis", 1}, {"magma", 2}, {"ocean", 3}, {"heat", 4}, {"gray", 5}};
const NamePair kRigs[] = {{"studio", 0}, {"headlight", 1}, {"top", 2}, {"dramatic", 3}};

template <size_t N>
const char* nameOf(const NamePair (&t)[N], int v) {
    for (size_t i = 0; i < N; ++i)
        if (t[i].value == v) return t[i].name;
    return "?";
}
template <size_t N>
bool parseName(const NamePair (&t)[N], const std::string& s, int& v) {
    for (size_t i = 0; i < N; ++i)
        if (s == t[i].name) {
            v = t[i].value;
            return true;
        }
    return false;
}
}  // namespace

const char* renderModeName(RenderMode m) { return nameOf(kModes, static_cast<int>(m)); }
const char* colorModeName(ColorMode m) { return nameOf(kColors, static_cast<int>(m)); }
const char* colormapName(Colormap m) { return nameOf(kMaps, static_cast<int>(m)); }
const char* lightRigName(LightRig r) { return nameOf(kRigs, static_cast<int>(r)); }
bool parseRenderMode(const std::string& s, RenderMode& o) {
    int v;
    if (!parseName(kModes, s, v)) return false;
    o = static_cast<RenderMode>(v);
    return true;
}
bool parseColorMode(const std::string& s, ColorMode& o) {
    int v;
    if (!parseName(kColors, s, v)) return false;
    o = static_cast<ColorMode>(v);
    return true;
}
bool parseColormap(const std::string& s, Colormap& o) {
    int v;
    if (!parseName(kMaps, s, v)) return false;
    o = static_cast<Colormap>(v);
    return true;
}
bool parseLightRig(const std::string& s, LightRig& o) {
    int v;
    if (!parseName(kRigs, s, v)) return false;
    o = static_cast<LightRig>(v);
    return true;
}

// -------------------------------------------------------------- colormaps --

namespace {
Color ramp(const unsigned* stops, int n, float t) {
    t = clampf(t, 0, 1) * (n - 1);
    int i = std::min(n - 2, static_cast<int>(t));
    return mix(hexColor(stops[i]), hexColor(stops[i + 1]), t - i);
}
}  // namespace

Color colormap(Colormap m, float t) {
    if (!(t == t)) t = 0;
    t = clampf(t, 0, 1);
    switch (m) {
        case Colormap::Turbo: {
            // Google's polynomial approximation of Turbo.
            float r = 0.13572138f + t * (4.61539260f + t * (-42.66032258f + t * (132.13108234f + t * (-152.94239396f + t * 59.28637943f))));
            float g = 0.09140261f + t * (2.19418839f + t * (4.84296658f + t * (-14.18503333f + t * (4.27729857f + t * 2.82956604f))));
            float b = 0.10667330f + t * (12.64194608f + t * (-60.58204836f + t * (110.36276771f + t * (-89.90310912f + t * 27.34824973f))));
            return color(static_cast<int>(clampf(r, 0, 1) * 255), static_cast<int>(clampf(g, 0, 1) * 255),
                         static_cast<int>(clampf(b, 0, 1) * 255));
        }
        case Colormap::Viridis: {
            static const unsigned s[] = {0x440154, 0x414487, 0x2A788E, 0x22A884, 0x7AD151, 0xFDE725};
            return ramp(s, 6, t);
        }
        case Colormap::Magma: {
            static const unsigned s[] = {0x000004, 0x3B0F70, 0x8C2981, 0xDE4968, 0xFE9F6D, 0xFCFDBF};
            return ramp(s, 6, t);
        }
        case Colormap::Ocean: {
            static const unsigned s[] = {0x081D58, 0x225EA8, 0x41B6C4, 0xA1DAB4, 0xFFFFCC};
            return ramp(s, 5, t);
        }
        case Colormap::Heat: {
            static const unsigned s[] = {0x200000, 0x900000, 0xFF3000, 0xFFB000, 0xFFFFA0};
            return ramp(s, 5, t);
        }
        case Colormap::Gray: {
            int v = static_cast<int>(t * 255 + 0.5f);
            return color(v, v, v);
        }
    }
    return color(0, 0, 0);
}

// -------------------------------------------------------------- materials --

const std::vector<Material>& materials() {
    static std::vector<Material> list;
    if (list.empty()) {
        struct M {
            const char* name;
            unsigned base, back;
            float ambient, spec, shin;
            bool metal;
        };
        static const M m[] = {
            {"clay", 0xC9B7A2, 0x7A4E3A, 0.30f, 0.10f, 10, false},
            {"white", 0xEDEDED, 0x8A5A5A, 0.28f, 0.45f, 40, false},
            {"orange", 0xFF7A1A, 0x6E3A1A, 0.28f, 0.35f, 30, false},
            {"red", 0xD62828, 0x5E1A1A, 0.28f, 0.40f, 35, false},
            {"gray", 0x9AA0A6, 0x5A4040, 0.28f, 0.40f, 50, false},
            {"steel", 0xB4BAC2, 0x50505A, 0.22f, 0.80f, 60, true},
            {"gold", 0xFFC34D, 0x6A4A10, 0.22f, 0.90f, 50, true},
            {"copper", 0xD9825B, 0x5A2A1A, 0.22f, 0.85f, 40, true},
            {"jade", 0x3FAE7A, 0x1A4A3A, 0.30f, 0.60f, 60, false},
            {"obsidian", 0x3A3052, 0x1A1426, 0.30f, 0.90f, 90, false},
            {"ivory", 0xF2E8D0, 0x8A7A5A, 0.30f, 0.25f, 20, false},
            {"blue", 0x3B82F6, 0x1A2A5A, 0.28f, 0.50f, 50, false},
            {"purple", 0x8B5CF6, 0x3A1A5A, 0.28f, 0.50f, 50, false},
            {"amber", 0xFFB000, 0x6A4A00, 0.28f, 0.45f, 40, false},
        };
        for (size_t i = 0; i < sizeof m / sizeof m[0]; ++i) {
            Material x;
            x.name = m[i].name;
            x.base = hexColor(m[i].base);
            x.back = hexColor(m[i].back);
            x.ambient = m[i].ambient;
            x.specular = m[i].spec;
            x.shininess = m[i].shin;
            x.metal = m[i].metal;
            list.push_back(x);
        }
    }
    return list;
}

bool findMaterial(const std::string& name, Material& out) {
    const std::vector<Material>& l = materials();
    for (size_t i = 0; i < l.size(); ++i)
        if (l[i].name == name) {
            out = l[i];
            return true;
        }
    out = l[0];
    return false;
}

RenderOptions::RenderOptions()
    : mode(RenderMode::Shaded), colorMode(ColorMode::Material), colormap(Colormap::Turbo), lights(LightRig::Studio),
      lightIntensity(1), exposure(1), pixelAspect(1), creaseAngle(40), featureAngle(30), cullBackFaces(false),
      ambientOcclusion(true), aoStrength(0.6f), outline(true), showEdges(false), showWireframe(false),
      wireOpacity(0.55f), showGrid(true), showShadow(true),
      showBounds(false), showAxes(false), clip(false), clipAxis(0), clipPosition(0.5f), clipFlip(false),
      overhangAngle(45), layerPreview(false), layerHeight(0.2f), layerZ(0), layerColor(hexColor(0xFF8A1E)),
      showObjects(false), colorObjects(true), groupColor(hexColor(0xF4F4F4)), maxObjectBoxes(256), highlightGroup(-1), highlightGroupColor(hexColor(0x6EC1FF)), background(hexColor(0x2A2F3A)), background2(hexColor(0x0E1014)), edgeColor(hexColor(0x101014)),
      gridColor(hexColor(0x6A7080)), highlightColor(hexColor(0xFFD000)), highlight(-1), threads(0) {
    findMaterial("clay", material);
}

// ------------------------------------------------------------ framebuffer --

const std::uint32_t Framebuffer::kNoTriangle;

Framebuffer::Framebuffer(int w, int h) : width_(0), height_(0) { resize(w, h); }

void Framebuffer::resize(int w, int h) {
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    width_ = w;
    height_ = h;
    size_t n = static_cast<size_t>(w) * h;
    color_.assign(n, color(0, 0, 0));
    depth_.assign(n, 2.0f);
    id_.assign(n, kNoTriangle);
    baryU_.assign(n, 0);
    baryV_.assign(n, 0);
}

Framebuffer Framebuffer::downsampled(int f) const {
    if (f <= 1) return *this;
    Framebuffer o(width_ / f, height_ / f);
    for (int y = 0; y < o.height_; ++y)
        for (int x = 0; x < o.width_; ++x) {
            int r = 0, g = 0, b = 0;
            float d = 2;
            std::uint32_t id = kNoTriangle;
            for (int j = 0; j < f; ++j)
                for (int i = 0; i < f; ++i) {
                    const Color& c = at(x * f + i, y * f + j);
                    r += c.r;
                    g += c.g;
                    b += c.b;
                    float dd = depth(x * f + i, y * f + j);
                    if (dd < d) {
                        d = dd;
                        id = triangle(x * f + i, y * f + j);
                    }
                }
            int n = f * f;
            size_t k = static_cast<size_t>(y) * o.width_ + x;
            o.color_[k] = color(r / n, g / n, b / n);
            o.depth_[k] = d;
            o.id_[k] = id;
        }
    return o;
}

std::string Framebuffer::ppm() const {
    char head[64];
    std::snprintf(head, sizeof head, "P6\n%d %d\n255\n", width_, height_);
    std::string s(head);
    s.reserve(s.size() + color_.size() * 3);
    for (size_t i = 0; i < color_.size(); ++i) {
        s.push_back(static_cast<char>(color_[i].r));
        s.push_back(static_cast<char>(color_[i].g));
        s.push_back(static_cast<char>(color_[i].b));
    }
    return s;
}

// ---------------------------------------------------------------- helpers --

namespace {

struct Linear {
    float toLin[256];
    unsigned char toSrgb[4096];
    Linear() {
        for (int i = 0; i < 256; ++i) {
            float c = i / 255.0f;
            toLin[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        for (int i = 0; i < 4096; ++i) {
            float c = i / 4095.0f;
            float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f;
            toSrgb[i] = static_cast<unsigned char>(clampf(s, 0, 1) * 255 + 0.5f);
        }
    }
};
const Linear& lin() {
    static Linear l;
    return l;
}
Vec3 toLinear(Color c) {
    const Linear& l = lin();
    return Vec3(l.toLin[c.r], l.toLin[c.g], l.toLin[c.b]);
}
Color toSrgb(const Vec3& v) {
    const Linear& l = lin();
    int r = static_cast<int>(clampf(v.x, 0, 1) * 4095 + 0.5f), g = static_cast<int>(clampf(v.y, 0, 1) * 4095 + 0.5f),
        b = static_cast<int>(clampf(v.z, 0, 1) * 4095 + 0.5f);
    return color(l.toSrgb[r], l.toSrgb[g], l.toSrgb[b]);
}

Color shellColor(std::uint32_t i) {
    float h = std::fmod(i * 0.61803398875f + 0.1f, 1.0f) * 6;
    int k = static_cast<int>(h);
    float f = h - k, s = 0.6f, v = 0.92f;
    float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    float r, g, b;
    switch (k % 6) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return color(static_cast<int>(r * 255), static_cast<int>(g * 255), static_cast<int>(b * 255));
}

float niceStep(float span) {
    if (!(span > 0)) return 1;
    float e = std::pow(10.0f, std::floor(std::log10(span)));
    float m = span / e;
    return (m < 1.5f ? 1 : m < 3.5f ? 2 : m < 7.5f ? 5 : 10) * e;
}

// floor / ceil of a pixel coordinate clamped to lo..hi in float first (a
// vertex close to the eye can project to any value).
int floorPx(float v, int lo, int hi) {
    if (!(v > lo)) return lo;
    if (!(v < hi)) return hi;
    return static_cast<int>(std::floor(v));
}
int ceilPx(float v, int lo, int hi) {
    if (!(v > lo)) return lo;
    if (!(v < hi)) return hi;
    return static_cast<int>(std::ceil(v));
}

template <class F>
void bands(int height, int threads, F f) {
    if (threads <= 1 || height < threads * 4) {
        f(0, height);
        return;
    }
    std::vector<std::thread> pool;
    int per = (height + threads - 1) / threads;
    for (int t = 0; t < threads; ++t) {
        int y0 = t * per, y1 = std::min(height, y0 + per);
        if (y0 >= y1) break;
        pool.push_back(std::thread(f, y0, y1));
    }
    for (size_t i = 0; i < pool.size(); ++i) pool[i].join();
}

template <class F>
void chunks(size_t n, int threads, F f) {
    if (threads <= 1 || n < 20000) {
        f(size_t(0), n);
        return;
    }
    std::vector<std::thread> pool;
    size_t per = (n + threads - 1) / threads;
    for (int t = 0; t < threads; ++t) {
        size_t a = t * per, b = std::min(n, a + per);
        if (a >= b) break;
        pool.push_back(std::thread(f, a, b));
    }
    for (size_t i = 0; i < pool.size(); ++i) pool[i].join();
}

// A vertex of a clipped polygon: clip position and barycentrics (u, v) of
// the original triangle's corners b and c.
struct CV {
    Vec4 p;
    float u, v;
};

struct Light {
    Vec3 dir;    // world, towards the light
    Vec3 color;  // linear
};

}  // namespace

// ------------------------------------------------------------------ Impl --

struct Renderer::Impl {
    // caches
    const Mesh* mesh;
    std::uint64_t rev;
    std::vector<Vec3> corner;
    float cornerCrease;
    bool haveCorner;
    EdgeList edges;
    bool haveEdges;
    std::vector<std::uint32_t> feature;
    float featureAngle;
    bool haveFeature;
    std::vector<std::uint32_t> shellOf;
    size_t shellCount;
    bool haveShells;
    std::vector<Box3> objectBoxes, groupBoxes;  // per shell / per group
    bool haveBoxes;
    std::vector<Segment> contour;  // sliceZ at contourZ
    float contourZ;
    bool haveContour;

    // per frame
    Mat4 vp, view, proj;
    int W, H;
    Vec3 eye, fwd;
    bool ortho;
    float zn, zf;
    float viewHeight, tanHalf;  // world height of the view (ortho), tan(fovY / 2)
    std::vector<Vec4> clip;
    std::vector<float> sx, sy;  // screen position per vertex (sy NaN: behind the near plane), for edges
    std::vector<float> ao;
    std::vector<unsigned char> shadow;
    std::vector<float> glow;
    Box3 box;
    float radius;
    float modelNear, modelFar;  // linear depth range of the model
    int threads;

    Impl()
        : mesh(0), rev(0), cornerCrease(-1), haveCorner(false), haveEdges(false), featureAngle(-1), haveFeature(false),
          shellCount(0), haveShells(false), haveBoxes(false), contourZ(0), haveContour(false), W(0), H(0), ortho(false), zn(0.1f), zf(100), viewHeight(1), tanHalf(0.3f), radius(1), modelNear(0),
          modelFar(1), threads(1) {}

    void sync(const Mesh& m) {
        if (&m != mesh || m.revision() != rev) {
            mesh = &m;
            rev = m.revision();
            haveCorner = haveEdges = haveFeature = haveShells = haveBoxes = haveContour = false;
            corner.clear();
            feature.clear();
            shellOf.clear();
        }
    }
    const EdgeList& edgeList(const Mesh& m) {
        if (!haveEdges) {
            edges.build(m);
            haveEdges = true;
        }
        return edges;
    }

    float linearDepth(float z) const {
        if (ortho) return (z + 1) * 0.5f * (zf - zn) + zn;
        return 2 * zn * zf / (zf + zn - z * (zf - zn));
    }

    bool toScreen(const Vec4& c, float& x, float& y, float& z) const {
        if (!(c.w > 1e-12f)) return false;
        float iw = 1.0f / c.w;
        x = (c.x * iw * 0.5f + 0.5f) * W;
        y = (0.5f - c.y * iw * 0.5f) * H;
        z = c.z * iw;
        return true;
    }

    // ---- triangles into the G-buffer, rows y0..y1
    void rasterTriangle(Framebuffer& fb, const Mesh& m, const RenderOptions& o, std::uint32_t id, const CV& a,
                        const CV& b, const CV& c, int y0, int y1, bool clipOn, int axis, float plane, bool flip) {
        float x0, yy0, z0, x1, yy1, z1, x2, yy2, z2;
        if (!toScreen(a.p, x0, yy0, z0) || !toScreen(b.p, x1, yy1, z1) || !toScreen(c.p, x2, yy2, z2)) return;
        float area = (x1 - x0) * (yy2 - yy0) - (x2 - x0) * (yy1 - yy0);
        if (!(std::fabs(area) > 1e-12f)) return;
        if (o.cullBackFaces && area > 0) return;  // y down: front faces have negative area
        float minx = std::min(x0, std::min(x1, x2)), maxx = std::max(x0, std::max(x1, x2));
        float miny = std::min(yy0, std::min(yy1, yy2)), maxy = std::max(yy0, std::max(yy1, yy2));
        int ix0 = floorPx(minx, 0, W), ix1 = ceilPx(maxx, -1, W - 1);
        int iy0 = floorPx(miny, y0, y1), iy1 = ceilPx(maxy, y0 - 1, y1 - 1);
        if (ix0 > ix1 || iy0 > iy1) return;
        float inv = 1.0f / area;
        float w0i = 1.0f / a.p.w, w1i = 1.0f / b.p.w, w2i = 1.0f / c.p.w;
        const Vec3& A = m.vertices[m.triangles[id].a];
        const Vec3& B = m.vertices[m.triangles[id].b];
        const Vec3& C = m.vertices[m.triangles[id].c];
        for (int py = iy0; py <= iy1; ++py) {
            float cy = py + 0.5f;
            size_t row = static_cast<size_t>(py) * W;
            for (int px = ix0; px <= ix1; ++px) {
                float cx = px + 0.5f;
                float e0 = ((x2 - x1) * (cy - yy1) - (yy2 - yy1) * (cx - x1)) * inv;
                float e1 = ((x0 - x2) * (cy - yy2) - (yy0 - yy2) * (cx - x2)) * inv;
                float e2 = 1 - e0 - e1;
                if (e0 < 0 || e1 < 0 || e2 < 0) continue;
                float z = e0 * z0 + e1 * z1 + e2 * z2;
                size_t k = row + px;
                if (z < -1 || z >= fb.depth_[k]) continue;
                float q0 = e0 * w0i, q1 = e1 * w1i, q2 = e2 * w2i, qs = q0 + q1 + q2;
                if (!(qs > 0)) continue;
                float u = (q0 * a.u + q1 * b.u + q2 * c.u) / qs;
                float v = (q0 * a.v + q1 * b.v + q2 * c.v) / qs;
                if (clipOn) {
                    Vec3 P = A * (1 - u - v) + B * u + C * v;
                    float s = P[axis];
                    if (flip ? s < plane : s > plane) continue;
                }
                fb.depth_[k] = z;
                fb.id_[k] = id;
                fb.baryU_[k] = u;
                fb.baryV_[k] = v;
            }
        }
    }

    void rasterBand(Framebuffer& fb, const Mesh& m, const RenderOptions& o, int y0, int y1, size_t* drawn) {
        bool clipOn = o.clip;
        int axis = o.clipAxis < 0 ? 0 : (o.clipAxis > 2 ? 2 : o.clipAxis);
        float plane = box.min[axis] + (box.max[axis] - box.min[axis]) * clampf(o.clipPosition, 0, 1);
        bool flip = o.clipFlip;
        if (o.layerPreview) {  // printed up to the layer: cut above layerZ
            clipOn = true;
            axis = 2;
            plane = o.layerZ;
            flip = false;
        }
        float by0 = static_cast<float>(y0), by1 = static_cast<float>(y1);
        size_t count = 0;
        for (size_t i = 0; i < m.triangleCount(); ++i) {
            const Tri& t = m.triangles[i];
            const Vec4& a = clip[t.a];
            const Vec4& b = clip[t.b];
            const Vec4& c = clip[t.c];
            // Outside the frustum on one side: skip.
            if (a.x > a.w && b.x > b.w && c.x > c.w) continue;
            if (a.x < -a.w && b.x < -b.w && c.x < -c.w) continue;
            if (a.y > a.w && b.y > b.w && c.y > c.w) continue;
            if (a.y < -a.w && b.y < -b.w && c.y < -c.w) continue;
            if (a.z > a.w && b.z > b.w && c.z > c.w) continue;
            bool inA = a.z >= -a.w, inB = b.z >= -b.w, inC = c.z >= -c.w;
            if (!inA && !inB && !inC) continue;
            if (inA && inB && inC) {
                // Quick band test in screen rows.
                float ya = (0.5f - a.y / a.w * 0.5f) * H, yb = (0.5f - b.y / b.w * 0.5f) * H, yc = (0.5f - c.y / c.w * 0.5f) * H;
                if (std::max(ya, std::max(yb, yc)) < by0 || std::min(ya, std::min(yb, yc)) > by1) continue;
                CV ca = {a, 0, 0}, cb = {b, 1, 0}, cc = {c, 0, 1};
                ++count;
                rasterTriangle(fb, m, o, static_cast<std::uint32_t>(i), ca, cb, cc, y0, y1, clipOn, axis, plane, flip);
                continue;
            }
            // Near-plane clipping (Sutherland-Hodgman on z >= -w).
            CV in[3] = {{a, 0, 0}, {b, 1, 0}, {c, 0, 1}};
            CV out[4];
            int n = 0;
            for (int k = 0; k < 3; ++k) {
                const CV& p = in[k];
                const CV& q = in[(k + 1) % 3];
                float dp = p.p.z + p.p.w, dq = q.p.z + q.p.w;
                if (dp >= 0) out[n++] = p;
                if ((dp >= 0) != (dq >= 0)) {
                    float s = dp / (dp - dq);
                    CV r;
                    r.p = lerp(p.p, q.p, s);
                    r.u = lerpf(p.u, q.u, s);
                    r.v = lerpf(p.v, q.v, s);
                    out[n++] = r;
                }
            }
            ++count;
            for (int k = 1; k + 1 < n; ++k)
                rasterTriangle(fb, m, o, static_cast<std::uint32_t>(i), out[0], out[k], out[k + 1], y0, y1, clipOn, axis,
                               plane, flip);
        }
        if (drawn) *drawn = count;
    }

    // ---- a line in rows y0..y1; alpha < 1 blends; depthTest against the G-buffer
    void line(Framebuffer& fb, const Vec3& wa, const Vec3& wb, Color col, float alpha, bool depthTest, int y0, int y1) {
        lineClip(fb, vp * Vec4(wa, 1), vp * Vec4(wb, 1), col, alpha, depthTest, y0, y1);
    }
    // The same from clip-space ends (mesh vertices are transformed already).
    void lineClip(Framebuffer& fb, Vec4 a, Vec4 b, Color col, float alpha, bool depthTest, int y0, int y1) {
        float da = a.z + a.w, db = b.z + b.w;
        if (da < 0 && db < 0) return;
        if (da < 0) a = lerp(a, b, da / (da - db));
        else if (db < 0) b = lerp(b, a, db / (db - da));
        float xa, ya, za, xb, yb, zb;
        if (!toScreen(a, xa, ya, za) || !toScreen(b, xb, yb, zb)) return;
        // Clip to the screen (parametric), the same for every band, so the
        // pixels do not depend on how the rows are shared between threads.
        float t0 = 0, t1 = 1, dx = xb - xa, dy = yb - ya;
        float lims[4][2] = {{-dx, xa}, {dx, (W - 0.001f) - xa}, {-dy, ya}, {dy, (H - 0.001f) - ya}};
        for (int k = 0; k < 4; ++k) {
            float p = lims[k][0], q = lims[k][1];
            if (p == 0) {
                if (q < 0) return;
                continue;
            }
            float r = q / p;
            if (p < 0) {
                if (r > t1) return;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return;
                if (r < t1) t1 = r;
            }
        }
        float sx = xa + dx * t0, sy = ya + dy * t0, ex = xa + dx * t1, ey = ya + dy * t1;
        float sz = lerpf(za, zb, t0), ez = lerpf(za, zb, t1);
        int steps = static_cast<int>(std::max(std::fabs(ex - sx), std::fabs(ey - sy))) + 1;
        if (steps > 100000) steps = 100000;
        // Only the steps whose row can fall in this band.
        int s0 = 0, s1 = steps;
        if (std::fabs(ey - sy) > 1e-6f) {
            float a = (y0 - 1 - sy) / (ey - sy) * steps, b = (y1 + 1 - sy) / (ey - sy) * steps;
            if (a > b) std::swap(a, b);
            // Clamp in float first: a nearly flat line gives huge values.
            s0 = static_cast<int>(std::floor(clampf(a, 0, static_cast<float>(steps))));
            s1 = static_cast<int>(std::ceil(clampf(b, 0, static_cast<float>(steps))));
        } else if (sy < y0 - 1 || sy > y1 + 1) {
            return;
        }
        float bias = radius * 0.004f;
        Vec3 c = toLinear(col);
        for (int s = s0; s <= s1; ++s) {
            float t = steps ? static_cast<float>(s) / steps : 0;
            int px = static_cast<int>(sx + (ex - sx) * t), py = static_cast<int>(sy + (ey - sy) * t);
            if (px < 0 || px >= W || py < y0 || py >= y1) continue;
            size_t k = static_cast<size_t>(py) * W + px;
            if (depthTest && fb.depth_[k] <= 1) {
                float z = sz + (ez - sz) * t;
                if (linearDepth(z) > linearDepth(fb.depth_[k]) * 1.002f + bias) continue;
            }
            if (alpha >= 1)
                fb.color_[k] = col;
            else {
                Vec3 d = toLinear(fb.color_[k]);
                fb.color_[k] = toSrgb(d + (c - d) * alpha);
            }
        }
    }
};

// ----------------------------------------------------------------- render --

Renderer::Renderer() : impl_(new Impl) {}
Renderer::~Renderer() {}

void Renderer::invalidate() { impl_->mesh = 0; }

const std::vector<std::uint32_t>& Renderer::shells(const Mesh& mesh, size_t* count) {
    Impl& I = *impl_;
    I.sync(mesh);
    if (!I.haveShells) {
        if (mesh.hasObjects()) {  // worked out on load, and kept by the proxy
            I.shellOf = mesh.objectOf;
            std::uint32_t mx = 0;
            for (size_t i = 0; i < I.shellOf.size(); ++i) mx = std::max(mx, I.shellOf[i]);
            I.shellCount = I.shellOf.empty() ? 0 : mx + 1;
        } else {
            I.shellCount = labelObjects(mesh, I.edgeList(mesh), I.shellOf);
        }
        I.haveShells = true;
    }
    if (count) *count = I.shellCount;
    return I.shellOf;
}

void Renderer::render(const Mesh& mesh, const Camera& camIn, const RenderOptions& o, Framebuffer& fb) {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    Impl& I = *impl_;
    I.sync(mesh);
    stats_ = RenderStats();
    stats_.triangles = mesh.triangleCount();
    int W = fb.width_, H = fb.height_;
    I.W = W;
    I.H = H;
    int threads = o.threads > 0 ? o.threads : static_cast<int>(std::thread::hardware_concurrency());
    if (threads < 1) threads = 1;
    if (threads > 32) threads = 32;
    I.threads = threads;
    stats_.threads = threads;
    if (W <= 0 || H <= 0) return;

    I.box = mesh.bounds();
    if (I.box.empty()) I.box = Box3(Vec3(-1, -1, -1), Vec3(1, 1, 1));
    I.radius = std::max(I.box.radius(), 1e-6f);
    Camera cam = camIn;
    cam.fitDepth(I.box);
    float aspect = fb.aspect(o.pixelAspect);
    I.view = cam.view();
    I.proj = cam.projection(aspect);
    I.vp = I.proj * I.view;
    I.eye = cam.eye();
    I.fwd = cam.forward();
    I.ortho = cam.orthographic;
    I.viewHeight = cam.viewHeight();
    I.tanHalf = std::tan(radians(cam.fovY * 0.5f));
    I.zn = cam.nearPlane;
    I.zf = cam.farPlane;
    {
        float dmin = 1e30f, dmax = -1e30f;
        for (int i = 0; i < 8; ++i) {
            float d = dot(I.box.corner(i) - I.eye, I.fwd);
            dmin = std::min(dmin, d);
            dmax = std::max(dmax, d);
        }
        I.modelNear = std::max(dmin, I.zn);
        I.modelFar = std::max(dmax, I.modelNear + 1e-6f);
    }

    // 1. clear: gradient background
    for (int y = 0; y < H; ++y) {
        Color c = mix(o.background, o.background2, H > 1 ? static_cast<float>(y) / (H - 1) : 0);
        size_t row = static_cast<size_t>(y) * W;
        for (int x = 0; x < W; ++x) fb.color_[row + x] = c;
    }
    std::fill(fb.depth_.begin(), fb.depth_.end(), 2.0f);
    std::fill(fb.id_.begin(), fb.id_.end(), Framebuffer::kNoTriangle);

    // vertices to clip space
    I.clip.resize(mesh.vertexCount());
    {
        const Mat4 vp = I.vp;
        Impl* ip = &I;
        const Mesh* mp = &mesh;
        chunks(mesh.vertexCount(), threads, [ip, mp, vp](size_t a, size_t b) {
            for (size_t i = a; i < b; ++i) ip->clip[i] = vp * Vec4(mp->vertices[i], 1);
        });
    }

    bool faces = o.mode != RenderMode::Wireframe && o.mode != RenderMode::XRay;
    bool smooth = o.mode == RenderMode::Shaded || o.mode == RenderMode::ShadedWire;
    if (faces && smooth && (!I.haveCorner || I.cornerCrease != o.creaseAngle)) {
        cornerNormals(mesh, o.creaseAngle, I.corner);
        I.haveCorner = true;
        I.cornerCrease = o.creaseAngle;
    }
    const std::vector<std::uint32_t>* shellOf = 0;
    const bool objectPaint = o.showObjects && o.colorObjects && o.colorMode == ColorMode::Material;
    if (o.colorMode == ColorMode::Shells || objectPaint) shellOf = &shells(mesh);

    // 2. raster into the G-buffer
    if (faces && mesh.triangleCount()) {
        std::vector<size_t> drawn(threads + 1, 0);
        Impl* ip = &I;
        const Mesh* mp = &mesh;
        const RenderOptions* op = &o;
        Framebuffer* fp = &fb;
        int per = (H + threads - 1) / threads;
        bands(H, threads, [ip, mp, op, fp, per, &drawn](int y0, int y1) {
            ip->rasterBand(*fp, *mp, *op, y0, y1, &drawn[per > 0 ? y0 / per : 0]);
        });
        size_t mx = 0;
        for (size_t i = 0; i < drawn.size(); ++i) mx = std::max(mx, drawn[i]);
        stats_.drawn = mx;
    }

    // 3. ambient occlusion from linear depth
    bool doAO = faces && o.ambientOcclusion && o.mode != RenderMode::HiddenLine && o.mode != RenderMode::Points;
    if (doAO) {
        I.ao.assign(static_cast<size_t>(W) * H, 1.0f);
        std::vector<float> ld(static_cast<size_t>(W) * H, 1e30f);
        for (size_t k = 0; k < ld.size(); ++k)
            if (fb.id_[k] != Framebuffer::kNoTriangle) ld[k] = I.linearDepth(fb.depth_[k]);
        int r1 = std::max(2, std::min(W, H) / 40), r2 = r1 * 2 + 1;
        float range = I.radius * 0.12f, strength = clampf(o.aoStrength, 0, 1);
        static const int dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
        Impl* ip = &I;
        const std::vector<float>* ldp = &ld;
        bands(H, threads, [ip, ldp, r1, r2, range, strength, W, H](int y0, int y1) {
            const std::vector<float>& L = *ldp;
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < W; ++x) {
                    size_t k = static_cast<size_t>(y) * W + x;
                    float d = L[k];
                    if (d >= 1e29f) continue;
                    float occ = 0;
                    int n = 0;
                    for (int r = 0; r < 2; ++r) {
                        int rad = r ? r2 : r1;
                        for (int s = 0; s < 8; ++s) {
                            int sx = x + dirs[s][0] * rad, sy = y + dirs[s][1] * rad;
                            if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
                            float dn = L[static_cast<size_t>(sy) * W + sx];
                            ++n;
                            float diff = d - dn;
                            if (diff > range * 0.02f && diff < range) occ += 1 - diff / range;
                        }
                    }
                    if (n) ip->ao[k] = 1 - strength * std::min(1.0f, occ / n * 1.6f);
                }
        });
    }

    // 4. shading
    std::vector<Light> lights;
    {
        Vec3 r = cam.right(), u = cam.up(), f = cam.forward();
        float k = o.lightIntensity;
        Light l;
        switch (o.lights) {
            case LightRig::Studio:
                l.dir = normalize(-r * 0.6f + u * 0.8f - f * 0.7f);
                l.color = Vec3(1.0f, 0.96f, 0.9f) * (1.05f * k);
                lights.push_back(l);
                l.dir = normalize(r * 0.9f + u * 0.1f - f * 0.5f);
                l.color = Vec3(0.55f, 0.62f, 0.75f) * (0.45f * k);
                lights.push_back(l);
                l.dir = normalize(u * 0.4f + f * 0.9f);
                l.color = Vec3(1, 1, 1) * (0.5f * k);
                lights.push_back(l);
                break;
            case LightRig::Headlight:
                l.dir = normalize(-f + u * 0.15f);
                l.color = Vec3(1, 1, 1) * (1.15f * k);
                lights.push_back(l);
                break;
            case LightRig::Top:
                l.dir = normalize(Vec3(0.2f, -0.3f, 1));
                l.color = Vec3(1, 0.98f, 0.95f) * (1.0f * k);
                lights.push_back(l);
                l.dir = normalize(-f);
                l.color = Vec3(1, 1, 1) * (0.3f * k);
                lights.push_back(l);
                break;
            case LightRig::Dramatic:
                l.dir = normalize(r * 1.0f + u * 0.3f - f * 0.2f);
                l.color = Vec3(1, 0.92f, 0.8f) * (1.4f * k);
                lights.push_back(l);
                l.dir = normalize(-r * 0.5f + f * 0.8f);
                l.color = Vec3(0.4f, 0.5f, 0.9f) * (0.35f * k);
                lights.push_back(l);
                break;
        }
    }
    if (faces) {
        Impl* ip = &I;
        const Mesh* mp = &mesh;
        const RenderOptions* op = &o;
        Framebuffer* fp = &fb;
        const std::vector<Light>* lp = &lights;
        bool doAOc = doAO;
        float bedTol = I.radius * 2e-4f;
        bands(H, threads, [ip, mp, op, fp, lp, smooth, shellOf, doAOc, bedTol, W](int y0, int y1) {
            const Mesh& m = *mp;
            const RenderOptions& o = *op;
            Framebuffer& fb = *fp;
            const Impl& I = *ip;
            Vec3 baseL = toLinear(o.material.base), backL = toLinear(o.material.back), layerL = toLinear(o.layerColor), highlightL = toLinear(o.highlightGroupColor);
            Vec3 sky(0.95f, 0.97f, 1.0f), ground(0.45f, 0.40f, 0.36f);
            float cosOver = std::cos(radians(o.overhangAngle));
            float zSpan = std::max(I.box.max.z - I.box.min.z, 1e-6f);
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < W; ++x) {
                    size_t k = static_cast<size_t>(y) * W + x;
                    std::uint32_t id = fb.id_[k];
                    if (id == Framebuffer::kNoTriangle) continue;
                    if (o.mode == RenderMode::Points) {
                        // Points: the faces only hide what is behind.
                        continue;
                    }
                    float u = fb.baryU_[k], v = fb.baryV_[k], w = 1 - u - v;
                    const Tri& t = m.triangles[id];
                    Vec3 P = m.vertices[t.a] * w + m.vertices[t.b] * u + m.vertices[t.c] * v;
                    Vec3 Nf = m.normals[id];
                    Vec3 N = smooth ? normalize(I.corner[id * 3] * w + I.corner[id * 3 + 1] * u + I.corner[id * 3 + 2] * v) : Nf;
                    Vec3 V = I.ortho ? -I.fwd : normalize(I.eye - P);
                    bool front = dot(Nf, V) >= 0;
                    if (!front) N = -N;
                    if (o.mode == RenderMode::HiddenLine) {
                        Vec3 paper = toLinear(mix(o.material.base, color(255, 255, 255), 0.8f));
                        float d = std::max(0.0f, dot(N, V));
                        Vec3 c = front ? paper * (0.82f + 0.18f * d) : toLinear(mix(o.material.back, color(255, 255, 255), 0.5f));
                        fb.color_[k] = toSrgb(c);
                        continue;
                    }
                    Vec3 albedo = baseL;
                    switch (o.colorMode) {
                        case ColorMode::Material:
                            if (shellOf && id < shellOf->size()) albedo = toLinear(shellColor((*shellOf)[id]));  // object colours
                            if (o.highlightGroup >= 0 && m.hasGroups() &&
                                m.groupOf[id] == static_cast<std::uint32_t>(o.highlightGroup))
                                albedo = highlightL;
                            break;
                        case ColorMode::FileColors:
                            if (m.hasColors()) albedo = toLinear(m.colors[id]);
                            break;
                        case ColorMode::Normals: {
                            Vec3 n = front ? (smooth ? N : Nf) : -N;
                            albedo = toLinear(color(static_cast<int>((n.x * 0.5f + 0.5f) * 255), static_cast<int>((n.y * 0.5f + 0.5f) * 255),
                                                    static_cast<int>((n.z * 0.5f + 0.5f) * 255)));
                            break;
                        }
                        case ColorMode::Height:
                            albedo = toLinear(colormap(o.colormap, (P.z - I.box.min.z) / zSpan));
                            break;
                        case ColorMode::Depth: {
                            float d = I.linearDepth(fb.depth_[k]);
                            albedo = toLinear(colormap(o.colormap, 1 - (d - I.modelNear) / (I.modelFar - I.modelNear)));
                            break;
                        }
                        case ColorMode::Slope: {
                            float s = degrees(std::acos(clampf(std::fabs(Nf.z), 0, 1)));  // 0 flat, 90 wall
                            albedo = toLinear(colormap(o.colormap, s / 90));
                            break;
                        }
                        case ColorMode::Shells:
                            if (shellOf && id < shellOf->size()) albedo = toLinear(shellColor((*shellOf)[id]));
                            break;
                        case ColorMode::Overhang:
                            if (Nf.z < -cosOver) {
                                // On the bed only when its centre is (as isOverhang).
                                float mid = (m.vertices[t.a].z + m.vertices[t.b].z + m.vertices[t.c].z) / 3.0f;
                                if (mid > I.box.min.z + bedTol) {
                                    float sev = clampf((-Nf.z - cosOver) / std::max(1e-3f, 1 - cosOver), 0, 1);
                                    albedo = toLinear(mix(hexColor(0xFF9030), hexColor(0xE01818), sev));
                                }
                            }
                            break;
                    }
                    if (o.layerPreview) {
                        float h = o.layerHeight > 0 ? o.layerHeight : 0.2f;
                        if (!front) {
                            albedo = layerL;  // the inside, seen through the cut: the layer's cross-section
                        } else if (P.z > o.layerZ - h) {
                            albedo = albedo + (layerL - albedo) * 0.55f;  // the layer being printed
                        } else {
                            // Printed layers, where a layer spans 3+ pixels.
                            float dist = I.ortho ? 1.0f : std::max(1e-6f, dot(P - I.eye, I.fwd));
                            float px = (I.ortho ? I.viewHeight : dist * I.tanHalf * 2) / static_cast<float>(I.H);
                            if (h >= px * 3) {
                                float f = (P.z - I.box.min.z) / h;
                                if (f - std::floor(f) < 0.18f) albedo = albedo * 0.78f;
                            }
                        }
                    } else if (!front) {
                        albedo = backL;
                    }
                    if (o.highlight >= 0 && static_cast<std::int64_t>(id) == o.highlight) albedo = toLinear(o.highlightColor);
                    float occl = doAOc ? I.ao[k] : 1.0f;
                    float hemi = 0.5f + 0.5f * N.z;
                    Vec3 amb = (ground + (sky - ground) * hemi) * (o.material.ambient * occl);
                    Vec3 diff(0, 0, 0), spec(0, 0, 0);
                    const std::vector<Light>& L = *lp;
                    for (size_t i = 0; i < L.size(); ++i) {
                        float nd = dot(N, L[i].dir);
                        if (nd <= 0) continue;
                        diff += L[i].color * nd;
                        Vec3 Hh = normalize(L[i].dir + V);
                        float s = std::pow(std::max(0.0f, dot(N, Hh)), o.material.shininess);
                        spec += L[i].color * (s * o.material.specular);
                    }
                    diff *= (0.35f + 0.65f * occl);
                    Vec3 c(albedo.x * (amb.x + diff.x), albedo.y * (amb.y + diff.y), albedo.z * (amb.z + diff.z));
                    Vec3 sc = o.material.metal ? Vec3(spec.x * albedo.x, spec.y * albedo.y, spec.z * albedo.z) * 1.6f : spec;
                    c = (c + sc * occl) * o.exposure;
                    // Soft shoulder instead of a hard clip.
                    c = Vec3(c.x / (1 + c.x * 0.15f), c.y / (1 + c.y * 0.15f), c.z / (1 + c.z * 0.15f)) * 1.15f;
                    fb.color_[k] = toSrgb(c);
                }
        });
    }

    // 5. outlines where the depth jumps (and against the background)
    if (faces && o.outline && o.mode != RenderMode::Points) {
        std::vector<Color> src(fb.color_);
        Impl* ip = &I;
        Framebuffer* fp = &fb;
        const std::vector<Color>* sp = &src;
        float thr = I.radius * 0.06f;
        Color ec = o.mode == RenderMode::HiddenLine ? o.edgeColor : o.edgeColor;
        bands(H, threads, [ip, fp, sp, thr, ec, W, H](int y0, int y1) {
            Framebuffer& fb = *fp;
            for (int y = y0; y < y1; ++y)
                for (int x = 0; x < W; ++x) {
                    size_t k = static_cast<size_t>(y) * W + x;
                    if (fb.id_[k] == Framebuffer::kNoTriangle) continue;
                    float d = ip->linearDepth(fb.depth_[k]);
                    bool edge = false;
                    static const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (int i = 0; i < 4 && !edge; ++i) {
                        int sx = x + nb[i][0], sy = y + nb[i][1];
                        if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
                        size_t j = static_cast<size_t>(sy) * W + sx;
                        if (fb.id_[j] == Framebuffer::kNoTriangle) edge = true;
                        else if (ip->linearDepth(fb.depth_[j]) - d > thr) edge = true;
                    }
                    if (edge) fb.color_[k] = mix((*sp)[k], ec, 0.7f);
                }
        });
    }

    // 6. floor: shadow, then grid
    float floorZ = I.box.min.z;
    bool above = I.eye.z > floorZ;
    // In the overhang colour mode the floor also shows where support would
    // stand: every overhang flattened onto the bed, in red (overhangs face
    // down, so from above this is how they show).
    bool supports = o.colorMode == ColorMode::Overhang;
    if ((o.showShadow || supports) && above && faces && mesh.triangleCount() && o.mode != RenderMode::Points) {
        I.shadow.assign(static_cast<size_t>(W) * H, 0);
        Impl* ip = &I;
        const Mesh* mp = &mesh;
        Framebuffer* fp = &fb;
        float cosOver = std::cos(radians(o.overhangAngle)), bedTol = I.radius * 2e-4f;
        bool shadowOn = o.showShadow;
        float cutZ = o.layerPreview ? o.layerZ : std::numeric_limits<float>::max();  // not printed yet: no shadow
        bands(H, threads, [ip, mp, fp, floorZ, W, supports, shadowOn, cosOver, bedTol, cutZ](int y0, int y1) {
            const Mesh& m = *mp;
            Framebuffer& fb = *fp;
            // Every triangle flattened on the floor; stride through huge
            // meshes (a shadow does not need every sliver).  Mask: bit 1
            // shadow, bit 2 support.
            // Overhangs are all drawn (support must not look patchy).
            size_t step = m.triangleCount() > 400000 ? m.triangleCount() / 400000 + 1 : 1;
            for (size_t i = 0; i < m.triangleCount(); ++i) {
                const Tri& t = m.triangles[i];
                if (m.vertices[t.a].z > cutZ && m.vertices[t.b].z > cutZ && m.vertices[t.c].z > cutZ) continue;
                unsigned char bit = shadowOn && i % step == 0 ? 1 : 0;
                if (supports && m.normals[i].z < -cosOver &&
                    (m.vertices[t.a].z + m.vertices[t.b].z + m.vertices[t.c].z) / 3.0f > floorZ + bedTol)
                    bit |= 2;
                if (!bit) continue;
                Vec3 p[3] = {m.vertices[t.a], m.vertices[t.b], m.vertices[t.c]};
                float sx[3], sy[3], sz[3];
                bool ok = true;
                for (int k = 0; k < 3 && ok; ++k) {
                    p[k].z = floorZ;
                    Vec4 c = ip->vp * Vec4(p[k], 1);
                    if (c.z < -c.w) ok = false;
                    else ok = ip->toScreen(c, sx[k], sy[k], sz[k]);
                }
                if (!ok) continue;
                float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
                if (std::fabs(area) < 1.0f) {
                    // Smaller than a pixel: its centre's pixel.
                    float cx = (sx[0] + sx[1] + sx[2]) / 3, cy = (sy[0] + sy[1] + sy[2]) / 3;
                    int px = static_cast<int>(clampf(cx, -1, static_cast<float>(W))), py = static_cast<int>(clampf(cy, -1, 1e9f));
                    if (cx >= 0 && px < W && cy >= y0 && py < y1) {
                        size_t k = static_cast<size_t>(py) * W + px;
                        if ((sz[0] + sz[1] + sz[2]) / 3 < fb.depth_[k]) ip->shadow[k] |= bit;
                    }
                    continue;
                }
                int ix0 = floorPx(std::min(sx[0], std::min(sx[1], sx[2])), 0, W),
                    ix1 = ceilPx(std::max(sx[0], std::max(sx[1], sx[2])), -1, W - 1),
                    iy0 = floorPx(std::min(sy[0], std::min(sy[1], sy[2])), y0, y1),
                    iy1 = ceilPx(std::max(sy[0], std::max(sy[1], sy[2])), y0 - 1, y1 - 1);
                float inv = 1 / area;
                for (int py = iy0; py <= iy1; ++py)
                    for (int px = ix0; px <= ix1; ++px) {
                        float cx = px + 0.5f, cy = py + 0.5f;
                        float e0 = ((sx[2] - sx[1]) * (cy - sy[1]) - (sy[2] - sy[1]) * (cx - sx[1])) * inv;
                        float e1 = ((sx[0] - sx[2]) * (cy - sy[2]) - (sy[0] - sy[2]) * (cx - sx[2])) * inv;
                        float e2 = 1 - e0 - e1;
                        if (e0 < -0.02f || e1 < -0.02f || e2 < -0.02f) continue;
                        size_t k = static_cast<size_t>(py) * W + px;
                        float z = e0 * sz[0] + e1 * sz[1] + e2 * sz[2];
                        if (z < fb.depth_[k]) ip->shadow[k] |= bit;
                    }
            }
        });
        // Soften: 3x3 average of the mask, darken (shadow) and tint red
        // (support).
        const Color red = hexColor(0xE02828);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                int s = 0, sup = 0, n = 0;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i) {
                        int sx = x + i, sy = y + j;
                        if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
                        unsigned char v = I.shadow[static_cast<size_t>(sy) * W + sx];
                        s += v & 1;
                        sup += (v >> 1) & 1;
                        ++n;
                    }
                if (s || sup) {
                    size_t k = static_cast<size_t>(y) * W + x;
                    if (fb.id_[k] != Framebuffer::kNoTriangle) continue;
                    Color c = scale(fb.color_[k], 1 - 0.5f * s / n);
                    if (sup) c = mix(c, red, std::min(1.0f, 1.2f * sup / n) * 0.75f);
                    fb.color_[k] = c;
                }
            }
    }

    // Lines, all in one banded pass.
    struct L {
        Vec3 a, b;
        Color c;
        float alpha;
        bool depth;
    };
    std::vector<L> lines;
    if (o.showGrid) {
        Vec3 c = I.box.center(), s = I.box.size();
        float span = std::max(s.x, s.y) * 1.3f + I.radius * 0.1f;
        // About one line per 12 pixels of the picture at most.
        float step = niceStep(span / std::max(4.0f, std::min(12.0f, std::min(W, H) / 12.0f)));
        float x0 = std::floor((c.x - span / 2) / step) * step, x1 = std::ceil((c.x + span / 2) / step) * step;
        float y0 = std::floor((c.y - span / 2) / step) * step, y1 = std::ceil((c.y + span / 2) / step) * step;
        for (float x = x0; x <= x1 + step * 0.5f; x += step) {
            bool major = std::fabs(std::fmod(std::fabs(x) + step * 0.25f, step * 5)) < step * 0.5f;
            L l = {Vec3(x, y0, floorZ), Vec3(x, y1, floorZ), o.gridColor, major ? 0.32f : 0.12f, true};
            lines.push_back(l);
        }
        for (float y = y0; y <= y1 + step * 0.5f; y += step) {
            bool major = std::fabs(std::fmod(std::fabs(y) + step * 0.25f, step * 5)) < step * 0.5f;
            L l = {Vec3(x0, y, floorZ), Vec3(x1, y, floorZ), o.gridColor, major ? 0.32f : 0.12f, true};
            lines.push_back(l);
        }
    }
    // Mesh edges.
    std::vector<std::uint32_t> edgeIdx;
    bool allEdges = o.mode == RenderMode::Wireframe || o.mode == RenderMode::ShadedWire || o.showWireframe;
    bool hidden = o.mode == RenderMode::HiddenLine;
    if (mesh.triangleCount() && (allEdges || hidden || (o.showEdges && faces && o.mode != RenderMode::Points))) {
        const EdgeList& el = I.edgeList(mesh);
        if (!allEdges) {
            if (!I.haveFeature || I.featureAngle != o.featureAngle) {
                I.feature = el.featureEdges(mesh, o.featureAngle);
                I.featureAngle = o.featureAngle;
                I.haveFeature = true;
            }
            edgeIdx = I.feature;
            if (hidden) {
                // Silhouettes: one side faces the eye, the other away.
                for (size_t i = 0; i < el.size(); ++i) {
                    const Edge& e = el.edges()[i];
                    if (e.faces != 2) continue;
                    Vec3 v = I.ortho ? -I.fwd : I.eye - mesh.vertices[e.v0];
                    bool f0 = dot(mesh.normals[e.f0], v) > 0, f1 = dot(mesh.normals[e.f1], v) > 0;
                    if (f0 != f1) edgeIdx.push_back(static_cast<std::uint32_t>(i));
                }
            }
        }
    }
    if (o.showBounds) {
        static const int e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (int i = 0; i < 12; ++i) {
            L l = {I.box.corner(e[i][0]), I.box.corner(e[i][1]), hexColor(0x40C0FF), 0.8f, false};
            lines.push_back(l);
        }
    }
    if (o.layerPreview && mesh.triangleCount()) {
        // The layer's outline, and the whole model's box as a faint frame.
        if (!I.haveContour || I.contourZ != o.layerZ) {
            // Just under the top, so a layer ending on a flat face still cuts it.
            float h = o.layerHeight > 0 ? o.layerHeight : 0.2f;
            I.contour = sliceZ(mesh, o.layerZ - std::min(h * 0.01f, I.radius * 1e-5f));
            I.contourZ = o.layerZ;
            I.haveContour = true;
        }
        Color lc = mix(o.layerColor, color(255, 255, 255), 0.45f);
        for (size_t i = 0; i < I.contour.size(); ++i) {
            L l = {I.contour[i].a, I.contour[i].b, lc, 1, true};
            lines.push_back(l);
        }
        static const int e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (int i = 0; i < 12; ++i) {
            L l = {I.box.corner(e[i][0]), I.box.corner(e[i][1]), o.layerColor, 0.25f, false};
            lines.push_back(l);
        }
    }
    if (o.showObjects && mesh.triangleCount()) {
        if (!I.haveBoxes) {
            size_t n = 0;
            const std::vector<std::uint32_t>& so = shells(mesh, &n);
            I.objectBoxes.assign(n, Box3());
            I.groupBoxes.assign(mesh.hasGroups() ? mesh.groupNames.size() : 0, Box3());
            for (size_t i = 0; i < mesh.triangleCount(); ++i)
                for (int k = 0; k < 3; ++k) {
                    const Vec3& p = mesh.corner(i, k);
                    if (so[i] < n) I.objectBoxes[so[i]].extend(p);
                    if (!I.groupBoxes.empty() && mesh.groupOf[i] < I.groupBoxes.size()) I.groupBoxes[mesh.groupOf[i]].extend(p);
                }
            I.haveBoxes = true;
        }
        static const int e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        // Objects: the largest maxObjectBoxes, each in its shell colour.
        std::vector<std::pair<float, size_t> > order;
        for (size_t s = 0; s < I.objectBoxes.size(); ++s)
            if (!I.objectBoxes[s].empty()) order.push_back(std::make_pair(-I.objectBoxes[s].diagonal(), s));
        size_t keep = std::min(order.size(), static_cast<size_t>(std::max(0, o.maxObjectBoxes)));
        std::partial_sort(order.begin(), order.begin() + keep, order.end());
        for (size_t j = 0; j < keep; ++j) {
            const Box3& b = I.objectBoxes[order[j].second];
            Color c = shellColor(static_cast<std::uint32_t>(order[j].second));
            for (int i = 0; i < 12; ++i) {
                L l = {b.corner(e[i][0]), b.corner(e[i][1]), c, 0.9f, false};
                lines.push_back(l);
            }
        }
        // Groups: a little larger, dashed, in groupColor.
        float pad = I.radius * 0.03f;
        for (size_t g = 0; g < I.groupBoxes.size(); ++g) {
            if (I.groupBoxes[g].empty()) continue;
            Box3 b(I.groupBoxes[g].min - Vec3(pad, pad, pad), I.groupBoxes[g].max + Vec3(pad, pad, pad));
            for (int i = 0; i < 12; ++i) {
                Vec3 a = b.corner(e[i][0]), d = b.corner(e[i][1]);
                const int dashes = 24;
                for (int k = 0; k < dashes; k += 2) {
                    L l = {a + (d - a) * (static_cast<float>(k) / dashes), a + (d - a) * (static_cast<float>(k + 1) / dashes),
                           o.groupColor, 0.95f, false};
                    lines.push_back(l);
                }
            }
        }
    }
    if (o.showAxes) {
        float len = I.radius * 0.7f;
        L x = {Vec3(), Vec3(len, 0, 0), hexColor(0xFF4040), 1, false};
        L y = {Vec3(), Vec3(0, len, 0), hexColor(0x40E040), 1, false};
        L z = {Vec3(), Vec3(0, 0, len), hexColor(0x4080FF), 1, false};
        lines.push_back(x);
        lines.push_back(y);
        lines.push_back(z);
    }
    bool points = o.mode == RenderMode::Points;
    // XRay accumulation.
    if (o.mode == RenderMode::XRay && mesh.triangleCount()) {
        I.glow.assign(static_cast<size_t>(W) * H, 0);
        Impl* ip = &I;
        const Mesh* mp = &mesh;
        bands(H, threads, [ip, mp, W](int y0, int y1) {
            const Mesh& m = *mp;
            for (size_t i = 0; i < m.triangleCount(); ++i) {
                const Tri& t = m.triangles[i];
                const Vec4& a = ip->clip[t.a];
                const Vec4& b = ip->clip[t.b];
                const Vec4& c = ip->clip[t.c];
                if (a.z < -a.w || b.z < -b.w || c.z < -c.w) continue;
                float sx[3], sy[3], sz[3];
                ip->toScreen(a, sx[0], sy[0], sz[0]);
                ip->toScreen(b, sx[1], sy[1], sz[1]);
                ip->toScreen(c, sx[2], sy[2], sz[2]);
                float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
                if (std::fabs(area) < 1e-12f) continue;
                Vec3 P = (m.vertices[t.a] + m.vertices[t.b] + m.vertices[t.c]) / 3.0f;
                Vec3 V = ip->ortho ? -ip->fwd : normalize(ip->eye - P);
                float edgeOn = 1 - std::fabs(dot(m.normals[i], V));
                float g = 0.04f + edgeOn * edgeOn * 0.5f;
                int ix0 = floorPx(std::min(sx[0], std::min(sx[1], sx[2])), 0, W),
                    ix1 = ceilPx(std::max(sx[0], std::max(sx[1], sx[2])), -1, W - 1),
                    iy0 = floorPx(std::min(sy[0], std::min(sy[1], sy[2])), y0, y1),
                    iy1 = ceilPx(std::max(sy[0], std::max(sy[1], sy[2])), y0 - 1, y1 - 1);
                float inv = 1 / area;
                for (int py = iy0; py <= iy1; ++py)
                    for (int px = ix0; px <= ix1; ++px) {
                        float cx = px + 0.5f, cy = py + 0.5f;
                        float e0 = ((sx[2] - sx[1]) * (cy - sy[1]) - (sy[2] - sy[1]) * (cx - sx[1])) * inv;
                        float e1 = ((sx[0] - sx[2]) * (cy - sy[2]) - (sy[0] - sy[2]) * (cx - sx[2])) * inv;
                        if (e0 < 0 || e1 < 0 || e0 + e1 > 1) continue;
                        ip->glow[static_cast<size_t>(py) * W + px] += g;
                    }
            }
        });
        Vec3 tint = toLinear(o.colorMode == ColorMode::Material ? o.material.base : hexColor(0x60C0FF));
        for (size_t k = 0; k < I.glow.size(); ++k) {
            if (I.glow[k] <= 0) continue;
            float a = 1 - std::exp(-I.glow[k]);
            Vec3 d = toLinear(fb.color_[k]);
            fb.color_[k] = toSrgb(d + (tint * 1.4f - d) * a);
        }
    }

    {
        Impl* ip = &I;
        Framebuffer* fp = &fb;
        const std::vector<L>* lp = &lines;
        const std::vector<std::uint32_t>* ep = &edgeIdx;
        const Mesh* mp = &mesh;
        const RenderOptions* op = &o;
        bool drawAll = allEdges && mesh.triangleCount();
        // Wireframe look (see-through, depth-cued material colour) in the
        // Wireframe mode, and for the overlay where no surface is drawn.
        bool wire = o.mode == RenderMode::Wireframe ||
                    (o.showWireframe && (o.mode == RenderMode::XRay || o.mode == RenderMode::Points));
        if (drawAll) {
            // Screen positions once, so each band skips the edges outside
            // its rows without transforming them again.
            I.sx.resize(mesh.vertexCount());
            I.sy.resize(mesh.vertexCount());
            chunks(mesh.vertexCount(), threads, [ip](size_t a, size_t b) {
                for (size_t i = a; i < b; ++i) {
                    const Vec4& c = ip->clip[i];
                    float x, y, z;
                    if (c.z >= -c.w && ip->toScreen(c, x, y, z)) {
                        ip->sx[i] = x;
                        ip->sy[i] = y;
                    } else {
                        ip->sx[i] = 0;
                        ip->sy[i] = std::numeric_limits<float>::quiet_NaN();
                    }
                }
            });
        }
        const EdgeList* el = (drawAll || !edgeIdx.empty()) ? &I.edgeList(mesh) : 0;
        bands(H, threads, [ip, fp, lp, ep, mp, op, drawAll, wire, el, points](int y0, int y1) {
            const std::vector<L>& ls = *lp;
            const Mesh& m = *mp;
            const RenderOptions& o = *op;
            // Grid first (under edges), then edges, then overlays.
            for (size_t i = 0; i < ls.size(); ++i)
                if (ls[i].depth) ip->line(*fp, ls[i].a, ls[i].b, ls[i].c, ls[i].alpha, true, y0, y1);
            if (el) {
                const std::vector<Edge>& E = el->edges();
                Color base = o.colorMode == ColorMode::Material ? o.material.base : hexColor(0x60C0FF);
                float span = ip->modelFar - ip->modelNear;
                if (drawAll) {
                    const float* SX = &ip->sx[0];
                    const float* SY = &ip->sy[0];
                    float lo = static_cast<float>(y0 - 2), hi = static_cast<float>(y1 + 2), right = ip->W + 2.0f;
                    for (size_t i = 0; i < E.size(); ++i) {
                        // Both ends in front of the eye and on one side of
                        // this band (or of the screen): nothing to draw here.
                        float ya = SY[E[i].v0], yb = SY[E[i].v1];
                        if (ya == ya && yb == yb) {
                            if ((ya < lo && yb < lo) || (ya > hi && yb > hi)) continue;
                            float xa = SX[E[i].v0], xb = SX[E[i].v1];
                            if ((xa < -2 && xb < -2) || (xa > right && xb > right)) continue;
                        }
                        const Vec3& a = m.vertices[E[i].v0];
                        const Vec3& b = m.vertices[E[i].v1];
                        if (wire) {
                            float d = dot((a + b) * 0.5f - ip->eye, ip->fwd);
                            float t = clampf((d - ip->modelNear) / span, 0, 1);
                            Color c = E[i].faces != 2 ? hexColor(0xFF5050) : scale(base, 1.0f - 0.7f * t);
                            ip->lineClip(*fp, ip->clip[E[i].v0], ip->clip[E[i].v1], c, 1, false, y0, y1);
                        } else {
                            Color c = E[i].faces != 2 ? hexColor(0xFF4040) : o.edgeColor;
                            ip->lineClip(*fp, ip->clip[E[i].v0], ip->clip[E[i].v1], c, o.wireOpacity, true, y0, y1);
                        }
                    }
                } else {
                    for (size_t j = 0; j < ep->size(); ++j) {
                        const Edge& e = E[(*ep)[j]];
                        Color c = e.faces != 2 ? hexColor(0xFF4040) : o.edgeColor;
                        ip->line(*fp, m.vertices[e.v0], m.vertices[e.v1], c, 0.9f, true, y0, y1);
                    }
                }
            }
            if (points) {
                Color c = o.colorMode == ColorMode::Material ? o.material.base : hexColor(0x60C0FF);
                size_t step = m.vertexCount() > 600000 ? m.vertexCount() / 600000 + 1 : 1;
                for (size_t i = 0; i < m.vertexCount(); i += step) ip->line(*fp, m.vertices[i], m.vertices[i], c, 1, true, y0, y1);
            }
            for (size_t i = 0; i < ls.size(); ++i)
                if (!ls[i].depth) ip->line(*fp, ls[i].a, ls[i].b, ls[i].c, ls[i].alpha, false, y0, y1);
        });
        stats_.edges = lines.size() + edgeIdx.size() + (drawAll ? I.edgeList(mesh).size() : 0);
    }

    stats_.milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

bool Renderer::project(const Vec3& w, float& px, float& py) const {
    const Impl& I = *impl_;
    Vec4 c = I.vp * Vec4(w, 1);
    if (c.z < -c.w || !(c.w > 0)) return false;
    float z;
    return I.toScreen(c, px, py, z);
}

bool Renderer::pick(const Mesh& mesh, const Framebuffer& fb, int px, int py, PickResult& out) const {
    if (px < 0 || py < 0 || px >= fb.width() || py >= fb.height()) return false;
    size_t k = static_cast<size_t>(py) * fb.width() + px;
    std::uint32_t id = fb.id_[k];
    if (id == Framebuffer::kNoTriangle || id >= mesh.triangleCount()) return false;
    float u = fb.baryU_.empty() ? 0 : fb.baryU_[k], v = fb.baryV_.empty() ? 0 : fb.baryV_[k];
    const Tri& t = mesh.triangles[id];
    out.triangle = id;
    out.position = mesh.vertices[t.a] * (1 - u - v) + mesh.vertices[t.b] * u + mesh.vertices[t.c] * v;
    out.normal = mesh.normals[id];
    out.distance = distance(out.position, impl_->eye);
    return true;
}

// ------------------------------------------------------------- one layer --

LayerStyle::LayerStyle()
    : background(hexColor(0x12161C)), grid(hexColor(0x26303C)), fill(hexColor(0xFF8A1E)), outline(hexColor(0xFFE0A0)),
      overhang(hexColor(0xE8414B)), below(hexColor(0x3C4656)), pixelAspect(1), showBelow(true) {}

namespace {

// Even-odd coverage of closed contours, one row of pixels at a time.
void fillContours(const std::vector<Segment>& segs, int W, int H, double x0, double ytop, double sx, double sy,
                  std::vector<unsigned char>& mask) {
    mask.assign(static_cast<size_t>(W) * H, 0);
    std::vector<double> xs;
    for (int j = 0; j < H; ++j) {
        double y = ytop - (j + 0.5) * sy;
        xs.clear();
        for (size_t i = 0; i < segs.size(); ++i) {
            const Vec3 &a = segs[i].a, &b = segs[i].b;
            if ((a.y <= y) == (b.y <= y)) continue;
            xs.push_back(a.x + (b.x - a.x) * (y - a.y) / (static_cast<double>(b.y) - a.y));
        }
        if (xs.size() < 2) continue;
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            // Pixels whose centre lies between the two crossings.
            int i0 = static_cast<int>(std::ceil((xs[k] - x0) / sx - 0.5));
            int i1 = static_cast<int>(std::floor((xs[k + 1] - x0) / sx - 0.5));
            i0 = std::max(0, i0);
            i1 = std::min(W - 1, i1);
            for (int i = i0; i <= i1; ++i) mask[static_cast<size_t>(j) * W + i] = 1;
        }
    }
}

double niceGrid(double raw) {
    if (!(raw > 0)) return 1;
    double p = std::pow(10.0, std::floor(std::log10(raw)));
    double m = raw / p;
    return (m <= 1 ? 1 : (m <= 2 ? 2 : (m <= 5 ? 5 : 10))) * p;
}

}  // namespace

LayerPicture renderLayer(const Mesh& mesh, float z, float h, Framebuffer& fb, const LayerStyle& st) {
    LayerPicture out;
    const int W = fb.width(), H = fb.height();
    if (W <= 0 || H <= 0) return out;
    if (!(h > 0)) h = 0.2f;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) fb.at(x, y) = st.background;
    if (mesh.empty()) return out;
    Box3 b = mesh.bounds();
    double bw = std::max(1e-6f, b.max.x - b.min.x), bh = std::max(1e-6f, b.max.y - b.min.y);
    double pad = std::max(bw, bh) * 0.04;
    bw += 2 * pad;
    bh += 2 * pad;
    double pa = st.pixelAspect > 0 ? st.pixelAspect : 1;
    // World size of a pixel: sx across, sy = sx / pa down.
    double sx = std::max(bw / W, bh * pa / H), sy = sx / pa;
    double cx = (b.min.x + b.max.x) * 0.5, cy = (b.min.y + b.max.y) * 0.5;
    double x0 = cx - W * sx * 0.5, ytop = cy + H * sy * 0.5;
    // Grid: about ten squares across the footprint, lines on round values.
    double step = niceGrid(std::max(bw, bh) / 10);
    out.gridStep = static_cast<float>(step);
    for (int i = 0; i < W; ++i) {
        double xa = x0 + i * sx, xb = xa + sx;
        if (std::floor(xb / step) != std::floor(xa / step))
            for (int j = 0; j < H; ++j) fb.at(i, j) = st.grid;
    }
    for (int j = 0; j < H; ++j) {
        double ya = ytop - j * sy, yb = ya - sy;
        if (std::floor(ya / step) != std::floor(yb / step))
            for (int i = 0; i < W; ++i) fb.at(i, j) = st.grid;
    }
    float mid = std::min(z, b.max.z) - h * 0.5f;
    std::vector<Segment> cur = sliceZ(mesh, mid);
    std::vector<unsigned char> mc, mb;
    fillContours(cur, W, H, x0, ytop, sx, sy, mc);
    bool haveBelow = st.showBelow && mid - h > b.min.z;
    if (haveBelow) fillContours(sliceZ(mesh, mid - h), W, H, x0, ytop, sx, sy, mb);
    size_t inside = 0, over = 0;
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) {
            size_t k = static_cast<size_t>(j) * W + i;
            bool c = mc[k] != 0, u = haveBelow && mb[k] != 0;
            if (c) {
                ++inside;
                bool hang = haveBelow && !u;
                if (hang) ++over;
                fb.at(i, j) = hang ? st.overhang : st.fill;
            } else if (u) {
                fb.at(i, j) = mix(fb.at(i, j), st.below, 0.7f);
            }
        }
    out.area = static_cast<float>(inside * sx * sy);
    out.overhangArea = static_cast<float>(over * sx * sy);
    // Outlines on top.
    for (size_t s = 0; s < cur.size(); ++s) {
        double ax = (cur[s].a.x - x0) / sx, ay = (ytop - cur[s].a.y) / sy;
        double bx = (cur[s].b.x - x0) / sx, by = (ytop - cur[s].b.y) / sy;
        int n = static_cast<int>(std::ceil(std::max(std::fabs(bx - ax), std::fabs(by - ay)))) + 1;
        n = std::min(n, 4 * (W + H));
        for (int k = 0; k <= n; ++k) {
            double t = static_cast<double>(k) / n;
            int px = static_cast<int>(std::floor(ax + (bx - ax) * t)), py = static_cast<int>(std::floor(ay + (by - ay) * t));
            if (px >= 0 && py >= 0 && px < W && py < H) fb.at(px, py) = st.outline;
        }
    }
    return out;
}

}  // namespace stlx

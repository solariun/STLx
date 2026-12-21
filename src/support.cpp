// ============================================================================
//  STLx - support structures (see include/stlx/support.h).
//  SPDX-License-Identifier: MIT
// ============================================================================
#include "stlx/support.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>

#include "stlx/analysis.h"
#include "stlx/primitives.h"

namespace stlx {

const char* supportTypeName(SupportType t) {
    switch (t) {
        case SupportType::Tree: return "tree";
        case SupportType::Resin: return "resin";
        default: return "normal";
    }
}

bool parseSupportType(const std::string& n, SupportType& t) {
    if (n == "normal" || n == "pillars" || n == "fdm") t = SupportType::Normal;
    else if (n == "tree") t = SupportType::Tree;
    else if (n == "resin" || n == "sla") t = SupportType::Resin;
    else return false;
    return true;
}

SupportOptions::SupportOptions()
    : type(SupportType::Normal), overhangDegrees(45), spacing(3), diameter(1.6f), tipDiameter(0.6f), tipLength(1.2f),
      gap(0.2f), elevation(0), raft(false), raftThickness(1), raftMargin(2), baseDiameter(0), buildPlateOnly(false),
      islands(true), braces(false), sides(6), maxPoints(20000) {}

SupportOptions SupportOptions::preset(SupportType t) {
    SupportOptions o;
    o.type = t;
    if (t == SupportType::Tree) {
        o.spacing = 2.5f;
        o.diameter = 1.4f;
        o.tipDiameter = 0.5f;
        o.tipLength = 1.0f;
    } else if (t == SupportType::Resin) {
        o.spacing = 2.0f;
        o.diameter = 0.8f;
        o.tipDiameter = 0.35f;
        o.tipLength = 1.5f;
        o.gap = 0;
        o.elevation = 5;
        o.raft = true;
        o.raftThickness = 1;
        o.raftMargin = 2;
        o.braces = true;
        o.overhangDegrees = 50;
    }
    return o;
}

SupportResult::SupportResult()
    : points(0), pillars(0), onModel(0), skipped(0), branches(0), braces(0), spacing(0), volume(0), contactArea(0) {}

namespace {


// ---------------------------------------------------------------- geometry

// A closed frustum (prism with tapered ends) from a (radius ra) to b (radius
// rb); a radius of 0 makes a point.  Returns its volume.
double addStrut(Mesh& out, const Vec3& a, float ra, const Vec3& b, float rb, int sides) {
    Vec3 d = b - a;
    float len = length(d);
    if (!(len > 1e-5f)) return 0;
    Vec3 w = d / len;
    Vec3 ref = std::fabs(w.z) < 0.9f ? Vec3(0, 0, 1) : Vec3(1, 0, 0);
    Vec3 u = normalize(cross(w, ref)), v = cross(w, u);
    sides = std::max(3, std::min(32, sides));
    std::uint32_t ca = out.addVertex(a), cb = out.addVertex(b);
    std::vector<std::uint32_t> ia(static_cast<size_t>(sides)), ib(static_cast<size_t>(sides));
    for (int k = 0; k < sides; ++k) {
        float t = 2 * kPi * k / sides;
        Vec3 dir = u * std::cos(t) + v * std::sin(t);
        ia[static_cast<size_t>(k)] = ra > 0 ? out.addVertex(a + dir * ra) : ca;
        ib[static_cast<size_t>(k)] = rb > 0 ? out.addVertex(b + dir * rb) : cb;
    }
    for (int k = 0; k < sides; ++k) {
        int n = (k + 1) % sides;
        std::uint32_t a0 = ia[static_cast<size_t>(k)], a1 = ia[static_cast<size_t>(n)];
        std::uint32_t b0 = ib[static_cast<size_t>(k)], b1 = ib[static_cast<size_t>(n)];
        // Side quad a0 a1 b1 b0, facing out (the rings run counter-clockwise
        // round w); a point end leaves one triangle of it.
        if (ra > 0) out.addTriangle(a0, a1, b1);
        if (rb > 0) out.addTriangle(a0, b1, b0);
        // Caps.
        if (ra > 0) out.addTriangle(ca, a1, a0);
        if (rb > 0) out.addTriangle(cb, b0, b1);
    }
    // A polygon of `sides` sides has area sides/2 · r² · sin(2π/sides).
    double f = sides * 0.5 * std::sin(2 * kPi / sides);
    return len / 3.0 * f * (ra * ra + ra * rb + rb * rb);
}

// ------------------------------------------------------------ down caster

// The highest surface under a point: a grid over x / y holding the
// triangles that cover each cell.  Only faces looking up count: coming
// down through air, the first thing a support meets is the top of
// something (a face looking down below it would mean being inside the
// model), and a top that touches the face above it (two parts stacked)
// is found too.
class DownCaster {
public:
    explicit DownCaster(const Mesh& m) : m_(m), nx_(1), ny_(1), cell_(1) {
        Box3 b = m.bounds();
        x0_ = b.min.x;
        y0_ = b.min.y;
        double w = std::max(1e-4f, b.max.x - b.min.x), h = std::max(1e-4f, b.max.y - b.min.y);
        double n = std::max<double>(1, static_cast<double>(m.triangleCount()) / 4);
        cell_ = std::max(std::sqrt(w * h / n), std::max(w, h) / 2048.0);
        nx_ = std::max(1, std::min(2048, static_cast<int>(std::ceil(w / cell_)) + 1));
        ny_ = std::max(1, std::min(2048, static_cast<int>(std::ceil(h / cell_)) + 1));
        std::vector<std::uint32_t> count(static_cast<size_t>(nx_) * ny_ + 1, 0);
        for (int pass = 0; pass < 2; ++pass) {
            for (size_t i = 0; i < m.triangleCount(); ++i) {
                const Vec3 &a = m.corner(i, 0), &b = m.corner(i, 1), &c = m.corner(i, 2);
                if (!(cross(b - a, c - a).z > 0)) continue;  // not looking up
                int ix0, iy0, ix1, iy1;
                range(i, ix0, iy0, ix1, iy1);
                for (int y = iy0; y <= iy1; ++y)
                    for (int x = ix0; x <= ix1; ++x) {
                        size_t c = static_cast<size_t>(y) * nx_ + x;
                        if (pass == 0) ++count[c + 1];
                        else items_[fill_[c]++] = static_cast<std::uint32_t>(i);
                    }
            }
            if (pass == 0) {
                for (size_t c = 1; c < count.size(); ++c) count[c] += count[c - 1];
                start_ = count;
                fill_.assign(count.begin(), count.end() - 1);
                items_.resize(count.back());
            }
        }
    }
    // The highest z at or below zmax of an upward face over (x, y); -inf when none.
    float below(float x, float y, float zmax) const {
        int ix = static_cast<int>((x - x0_) / cell_), iy = static_cast<int>((y - y0_) / cell_);
        float best = -std::numeric_limits<float>::infinity();
        if (ix < 0 || iy < 0 || ix >= nx_ || iy >= ny_) return best;
        size_t c = static_cast<size_t>(iy) * nx_ + ix;
        for (std::uint32_t k = start_[c]; k < start_[c + 1]; ++k) {
            size_t i = items_[k];
            const Vec3 &a = m_.corner(i, 0), &b = m_.corner(i, 1), &cc = m_.corner(i, 2);
            float z;
            if (!zAt(a, b, cc, x, y, z)) continue;
            if (z <= zmax && z > best) best = z;
        }
        return best;
    }
    static bool zAt(const Vec3& a, const Vec3& b, const Vec3& c, float x, float y, float& z) {
        double d = (static_cast<double>(b.y) - c.y) * (a.x - c.x) + (static_cast<double>(c.x) - b.x) * (a.y - c.y);
        if (std::fabs(d) < 1e-12) return false;
        double l1 = ((static_cast<double>(b.y) - c.y) * (x - c.x) + (static_cast<double>(c.x) - b.x) * (y - c.y)) / d;
        double l2 = ((static_cast<double>(c.y) - a.y) * (x - c.x) + (static_cast<double>(a.x) - c.x) * (y - c.y)) / d;
        double l3 = 1 - l1 - l2;
        const double e = -1e-7;
        if (l1 < e || l2 < e || l3 < e) return false;
        z = static_cast<float>(l1 * a.z + l2 * b.z + l3 * c.z);
        return true;
    }

private:
    void range(size_t i, int& ix0, int& iy0, int& ix1, int& iy1) const {
        const Vec3 &a = m_.corner(i, 0), &b = m_.corner(i, 1), &c = m_.corner(i, 2);
        float xl = std::min(a.x, std::min(b.x, c.x)), xh = std::max(a.x, std::max(b.x, c.x));
        float yl = std::min(a.y, std::min(b.y, c.y)), yh = std::max(a.y, std::max(b.y, c.y));
        ix0 = clampi(static_cast<int>((xl - x0_) / cell_));
        ix1 = clampi(static_cast<int>((xh - x0_) / cell_));
        iy0 = clampj(static_cast<int>((yl - y0_) / cell_));
        iy1 = clampj(static_cast<int>((yh - y0_) / cell_));
    }
    int clampi(int v) const { return std::max(0, std::min(nx_ - 1, v)); }
    int clampj(int v) const { return std::max(0, std::min(ny_ - 1, v)); }
    const Mesh& m_;
    double x0_, y0_;
    int nx_, ny_;
    double cell_;
    std::vector<std::uint32_t> start_, fill_, items_;
};

// ----------------------------------------------------------------- points

struct Point {
    float x, y, z;  // where the support meets the model (on its surface)
    int ix, iy;     // grid cell (islands: the nearest)
};

long long cellKey(int ix, int iy) {
    // Both halves as unsigned bits: no shift of a negative number.
    return static_cast<long long>((static_cast<unsigned long long>(static_cast<unsigned int>(ix)) << 32) |
                                  static_cast<unsigned int>(iy));
}

// Points on the downward faces, one per grid cell and surface, and the
// lowest points of islands.
std::vector<Point> samplePoints(const Mesh& m, const SupportOptions& o, float s, float baseZ, float tol) {
    std::vector<Point> pts;
    for (size_t i = 0; i < m.triangleCount(); ++i) {
        if (!isOverhang(m, i, o.overhangDegrees, baseZ, tol)) continue;
        const Vec3 &a = m.corner(i, 0), &b = m.corner(i, 1), &c = m.corner(i, 2);
        float xl = std::min(a.x, std::min(b.x, c.x)), xh = std::max(a.x, std::max(b.x, c.x));
        float yl = std::min(a.y, std::min(b.y, c.y)), yh = std::max(a.y, std::max(b.y, c.y));
        int ix0 = static_cast<int>(std::ceil(xl / s - 0.5)), ix1 = static_cast<int>(std::floor(xh / s - 0.5));
        int iy0 = static_cast<int>(std::ceil(yl / s - 0.5)), iy1 = static_cast<int>(std::floor(yh / s - 0.5));
        for (int iy = iy0; iy <= iy1; ++iy)
            for (int ix = ix0; ix <= ix1; ++ix) {
                float x = (ix + 0.5f) * s, y = (iy + 0.5f) * s, z;
                if (!DownCaster::zAt(a, b, c, x, y, z)) continue;
                Point p = {x, y, z, ix, iy};
                pts.push_back(p);
            }
    }
    // One point per cell and surface: points of a cell closer than a
    // spacing in z are the same surface (shared edges, a fold); keep the lowest.
    std::sort(pts.begin(), pts.end(), [](const Point& p, const Point& q) {
        if (p.ix != q.ix) return p.ix < q.ix;
        if (p.iy != q.iy) return p.iy < q.iy;
        return p.z < q.z;
    });
    std::vector<Point> out;
    for (size_t k = 0; k < pts.size(); ++k) {
        if (!out.empty() && out.back().ix == pts[k].ix && out.back().iy == pts[k].iy && pts[k].z - out.back().z < s) continue;
        out.push_back(pts[k]);
    }
    if (o.islands) {
        // Lowest points: vertices below all their neighbours, above the bed.
        std::vector<float> nbMin(m.vertexCount(), std::numeric_limits<float>::infinity());
        for (size_t i = 0; i < m.triangleCount(); ++i) {
            const Tri& t = m.triangles[i];
            std::uint32_t v[3] = {t.a, t.b, t.c};
            for (int k = 0; k < 3; ++k) {
                float z1 = m.vertices[v[(k + 1) % 3]].z, z2 = m.vertices[v[(k + 2) % 3]].z;
                nbMin[v[k]] = std::min(nbMin[v[k]], std::min(z1, z2));
            }
        }
        std::unordered_map<long long, std::vector<float> > byCell;
        for (size_t k = 0; k < out.size(); ++k) byCell[cellKey(out[k].ix, out[k].iy)].push_back(out[k].z);
        for (size_t v = 0; v < m.vertexCount(); ++v) {
            const Vec3& p = m.vertices[v];
            if (!(nbMin[v] > p.z + tol * 0.01f) || !(p.z > baseZ + tol)) continue;
            int ix = static_cast<int>(std::floor(p.x / s)), iy = static_cast<int>(std::floor(p.y / s));
            bool near = false;  // a grid point close by already holds it
            for (int dy = -1; dy <= 1 && !near; ++dy)
                for (int dx = -1; dx <= 1 && !near; ++dx) {
                    std::unordered_map<long long, std::vector<float> >::const_iterator it = byCell.find(cellKey(ix + dx, iy + dy));
                    if (it == byCell.end()) continue;
                    for (size_t j = 0; j < it->second.size(); ++j)
                        if (std::fabs(it->second[j] - p.z) < s) near = true;
                }
            if (near) continue;
            Point q = {p.x, p.y, p.z, ix, iy};
            out.push_back(q);
            byCell[cellKey(ix, iy)].push_back(p.z);
        }
    }
    return out;
}

struct Pillar {
    float x, y;
    float top;     // where its tip ends (under the model by the gap)
    float bottom;  // the bed / raft, or the model under it (plus the gap)
    bool onModel;
    int ix, iy;
};

}  // namespace

// ---------------------------------------------------------------- generate

SupportResult generateSupports(const Mesh& model, const SupportOptions& oIn) {
    SupportResult r;
    SupportOptions o = oIn;
    o.spacing = std::max(0.2f, o.spacing);
    o.diameter = std::max(0.05f, o.diameter);
    o.tipDiameter = std::max(0.0f, std::min(o.tipDiameter, o.diameter));
    o.tipLength = std::max(0.0f, o.tipLength);
    o.gap = std::max(0.0f, o.gap);
    o.elevation = std::max(0.0f, o.elevation);
    o.raftThickness = std::max(0.1f, o.raftThickness);
    o.raftMargin = std::max(0.0f, o.raftMargin);
    r.supports.name = "supports";
    if (model.empty()) return r;
    Box3 b0 = model.bounds();
    float baseZ = o.raft ? o.raftThickness : 0;
    r.lift = Vec3(0, 0, baseZ + o.elevation - b0.min.z);
    Mesh m = model;
    m.translate(r.lift);
    if (m.normals.size() != m.triangleCount()) m.computeNormals();
    Box3 b = m.bounds();
    float tol = std::max(1e-4f, b.radius() * 1e-4f);
    // Faces resting on the bed need nothing (only without elevation).
    float bedZ = o.elevation > 0 ? baseZ - 1 : baseZ;
    // Sample; grow the spacing when there would be too many points.
    float s = o.spacing;
    std::vector<Point> pts;
    for (int tries = 0; tries < 6; ++tries) {
        pts = samplePoints(m, o, s, bedZ, tol);
        if (o.maxPoints == 0 || pts.size() <= o.maxPoints) break;
        s *= static_cast<float>(std::sqrt(static_cast<double>(pts.size()) / o.maxPoints)) * 1.05f;
    }
    if (o.maxPoints && pts.size() > o.maxPoints) pts.resize(o.maxPoints);
    r.spacing = s;
    DownCaster cast(m);
    const float rD = o.diameter * 0.5f, rT = o.tipDiameter * 0.5f;
    const float rBase = (o.baseDiameter > 0 ? o.baseDiameter : o.diameter * 2) * 0.5f;
    const float eps = std::max(tol, 1e-3f);
    // A pillar under each point, down to the first thing under it.
    std::vector<Pillar> pillars;
    for (size_t k = 0; k < pts.size(); ++k) {
        const Point& p = pts[k];
        float top = p.z - o.gap;
        float hit = cast.below(p.x, p.y, p.z + eps);
        bool onModel = hit > baseZ + eps;
        float bottom = onModel ? hit + o.gap : baseZ;
        if (onModel && o.buildPlateOnly) {
            ++r.skipped;
            continue;
        }
        // Too short to build: the model under it is about as good as a support.
        if (top - bottom < std::max(o.tipLength * (onModel ? 2.0f : 1.0f), o.diameter) * 0.75f) {
            ++r.skipped;
            continue;
        }
        Pillar pl = {p.x, p.y, top, bottom, onModel, p.ix, p.iy};
        pillars.push_back(pl);
        r.contactArea += kPi * rT * rT;
    }
    r.points = pillars.size();
    Mesh& out = r.supports;
    out.reserve(pillars.size() * static_cast<size_t>(o.sides) * 8);
    const int sides = o.sides;
    // One straight pillar: tip at the top, foot or tip at the bottom.
    double vol = 0;
    struct Build {
        static void pillar(Mesh& out, const Pillar& p, float rD, float rT, float rBase, float tipLen, int sides, double& vol) {
            float len = p.top - p.bottom;
            float tip = std::min(tipLen, len * 0.45f);
            float foot = p.onModel ? std::min(tipLen, len * 0.3f) : std::min(rBase * 1.5f, len * 0.3f);
            Vec3 top(p.x, p.y, p.top), a(p.x, p.y, p.top - tip), bot(p.x, p.y, p.bottom), c(p.x, p.y, p.bottom + foot);
            vol += addStrut(out, a, rD, top, rT, sides);
            vol += addStrut(out, c, rD, a, rD, sides);
            vol += addStrut(out, bot, p.onModel ? rT : rBase, c, rD, sides);
        }
    };
    if (o.type == SupportType::Tree) {
        // Clusters of points in cells of four spacings become a trunk at
        // their middle with a branch from each tip, at 45° or steeper.
        float cs = s * 4;
        std::unordered_map<long long, std::vector<size_t> > clusters;
        std::vector<long long> order;
        for (size_t k = 0; k < pillars.size(); ++k) {
            long long key = cellKey(static_cast<int>(std::floor(pillars[k].x / cs)), static_cast<int>(std::floor(pillars[k].y / cs)));
            std::vector<size_t>& v = clusters[key];
            if (v.empty()) order.push_back(key);
            v.push_back(k);
        }
        for (size_t c = 0; c < order.size(); ++c) {
            const std::vector<size_t>& idx = clusters[order[c]];
            float cx = 0, cy = 0;
            for (size_t j = 0; j < idx.size(); ++j) {
                cx += pillars[idx[j]].x;
                cy += pillars[idx[j]].y;
            }
            cx /= idx.size();
            cy /= idx.size();
            float tipLen = o.tipLength;
            float trunkTop = std::numeric_limits<float>::max();
            for (size_t j = 0; j < idx.size(); ++j) {
                const Pillar& p = pillars[idx[j]];
                float d = std::sqrt((p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy));
                trunkTop = std::min(trunkTop, p.top - std::min(tipLen, (p.top - p.bottom) * 0.45f) - d);
            }
            float hit = cast.below(cx, cy, trunkTop);
            bool onModel = hit > baseZ + eps;
            // A branch must not pass through the model: walking down it, no
            // surface may lie between one step's height and the next.
            std::vector<size_t> keep, alone;
            for (size_t j = 0; j < idx.size(); ++j) {
                const Pillar& p = pillars[idx[j]];
                float az = p.top - std::min(tipLen, (p.top - p.bottom) * 0.45f);
                bool crosses = false;
                const int steps = 12;
                float pz = az;
                for (int k = 1; k <= steps && !crosses; ++k) {
                    float t = static_cast<float>(k) / steps;
                    float x = p.x + (cx - p.x) * t, y = p.y + (cy - p.y) * t, z = az + (trunkTop - az) * t;
                    if (cast.below(x, y, pz + eps) > z - eps) crosses = true;
                    pz = z;
                }
                (crosses ? alone : keep).push_back(idx[j]);
            }
            for (size_t j = 0; j < alone.size(); ++j) {  // those stand on their own
                Build::pillar(out, pillars[alone[j]], rD, rT, rBase, o.tipLength, sides, vol);
                ++r.pillars;
                if (pillars[alone[j]].onModel) ++r.onModel;
            }
            if (alone.size()) {
                if (keep.empty()) continue;
                // Recentre on the branches left.
                std::vector<size_t> rest = keep;
                cx = cy = 0;
                for (size_t j = 0; j < rest.size(); ++j) {
                    cx += pillars[rest[j]].x;
                    cy += pillars[rest[j]].y;
                }
                cx /= rest.size();
                cy /= rest.size();
                trunkTop = std::numeric_limits<float>::max();
                for (size_t j = 0; j < rest.size(); ++j) {
                    const Pillar& p = pillars[rest[j]];
                    float d = std::sqrt((p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy));
                    trunkTop = std::min(trunkTop, p.top - std::min(tipLen, (p.top - p.bottom) * 0.45f) - d);
                }
                hit = cast.below(cx, cy, trunkTop);
                onModel = hit > baseZ + eps;
            }
            const std::vector<size_t>& use = keep;
            float bottom = onModel ? hit + o.gap : baseZ;
            bool trunkOk = use.size() > 1 && trunkTop - bottom > o.diameter * 2 && !(onModel && o.buildPlateOnly);
            if (!trunkOk) {
                for (size_t j = 0; j < use.size(); ++j) {
                    Build::pillar(out, pillars[use[j]], rD, rT, rBase, o.tipLength, sides, vol);
                    ++r.pillars;
                    if (pillars[use[j]].onModel) ++r.onModel;
                }
                continue;
            }
            float rTrunk = rD * std::min(2.0f, 0.9f + 0.15f * static_cast<float>(use.size()));
            Vec3 tt(cx, cy, trunkTop);
            for (size_t j = 0; j < use.size(); ++j) {
                const Pillar& p = pillars[use[j]];
                float tip = std::min(tipLen, (p.top - p.bottom) * 0.45f);
                Vec3 top(p.x, p.y, p.top), a(p.x, p.y, p.top - tip);
                vol += addStrut(out, a, rD, top, rT, sides);
                vol += addStrut(out, tt, rTrunk * 0.85f, a, rD, sides);
                ++r.branches;
            }
            float foot = onModel ? std::min(o.tipLength, (trunkTop - bottom) * 0.3f) : std::min(rBase * 2, (trunkTop - bottom) * 0.3f);
            Vec3 bot(cx, cy, bottom), cTop(cx, cy, bottom + foot);
            vol += addStrut(out, cTop, rTrunk, tt, rTrunk, sides);
            vol += addStrut(out, bot, onModel ? rT : std::max(rBase, rTrunk * 1.6f), cTop, rTrunk, sides);
            ++r.pillars;
            if (onModel) ++r.onModel;
        }
    } else {
        for (size_t k = 0; k < pillars.size(); ++k) {
            Build::pillar(out, pillars[k], rD, rT, rBase, o.tipLength, sides, vol);
            ++r.pillars;
            if (pillars[k].onModel) ++r.onModel;
        }
        if (o.braces) {
            // Zigzag braces between pillars on the plate that are grid
            // neighbours, every ~1.5 spacings of height.
            std::unordered_map<long long, size_t> grid;
            for (size_t k = 0; k < pillars.size(); ++k)
                if (!pillars[k].onModel) {
                    long long key = cellKey(pillars[k].ix, pillars[k].iy);
                    std::unordered_map<long long, size_t>::iterator it = grid.find(key);
                    if (it == grid.end() || pillars[it->second].top < pillars[k].top) grid[key] = k;
                }
            float step = s * 1.5f, rB = rD * 0.6f;
            for (std::unordered_map<long long, size_t>::const_iterator it = grid.begin(); it != grid.end(); ++it) {
                const Pillar& p = pillars[it->second];
                const int nb[2][2] = {{1, 0}, {0, 1}};
                for (int n = 0; n < 2; ++n) {
                    std::unordered_map<long long, size_t>::const_iterator jt = grid.find(cellKey(p.ix + nb[n][0], p.iy + nb[n][1]));
                    if (jt == grid.end()) continue;
                    const Pillar& q = pillars[jt->second];
                    // From just over the feet to just under the tips, in as many
                    // zigzag segments of about `step` as fit (at least one when
                    // there is room for a useful diagonal).
                    float lo = baseZ + std::min(rBase * 1.5f, (p.top - baseZ) * 0.3f) + rB;
                    float hi = std::min(p.top, q.top) - o.tipLength - rD;
                    float span = hi - lo;
                    if (span < s * 0.4f) continue;
                    int segs = std::max(1, static_cast<int>(span / step));
                    float dz = span / segs;
                    for (int k = 0; k < segs; ++k) {
                        float z = lo + k * dz;
                        bool flip = k % 2 == 1;
                        Vec3 a(p.x, p.y, flip ? z + dz : z), c(q.x, q.y, flip ? z : z + dz);
                        vol += addStrut(out, a, rB, c, rB, std::max(4, sides - 2));
                        ++r.braces;
                    }
                }
            }
        }
    }
    if (o.raft && (!out.empty() || o.elevation > 0)) {
        // Under the supports and the model, past them by the margin.
        Box3 fp;
        for (size_t v = 0; v < out.vertexCount(); ++v) fp.extend(out.vertices[v]);
        fp.extend(Vec3(b.min.x, b.min.y, 0));
        fp.extend(Vec3(b.max.x, b.max.y, 0));
        float mg = o.raftMargin;
        Vec3 size(fp.max.x - fp.min.x + 2 * mg, fp.max.y - fp.min.y + 2 * mg, o.raftThickness);
        Mesh raft = makeBox(size);
        raft.translate(Vec3((fp.min.x + fp.max.x) * 0.5f, (fp.min.y + fp.max.y) * 0.5f, o.raftThickness * 0.5f));
        out.append(raft);
        vol += static_cast<double>(size.x) * size.y * size.z;
    }
    out.name = "supports";
    out.computeNormals();
    r.volume = vol;
    return r;
}

Mesh withSupports(const Mesh& model, const SupportResult& r) {
    Mesh out = model;
    out.translate(r.lift);
    if (!r.supports.empty()) {
        if (out.name.empty()) out.name = "model";
        out.append(r.supports, true);
    }
    return out;
}

}  // namespace stlx

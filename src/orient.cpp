// ==========================================================================
//  File:   src/orient.cpp  -  best orientations for 3D printing.
//
//  Score of one direction (down = the model direction onto the bed,
//  up = -down, heights h(p) = dot(p, up)):
//    * overhangs: triangles facing down more steeply than the overhang
//      angle whose centre is above the bed; their support volume is
//      estimated as area x |cos(normal, up)| x centroid height above the
//      bed;
//    * contact: triangles within 10 degrees of facing straight down whose
//      highest corner is within 0.3 % of the diagonal of the bed;
//    * score = support / (surface x diagonal)
//              + 0.004 x (1 - min(contact / (2 % of the surface), 1))
//              + 0.002 x height / diagonal.
//  Support dominates; a real face on the bed beats balancing on a point;
//  height only separates otherwise equal choices.
// ==========================================================================
#include "stlx/orient.h"

#include <algorithm>
#include <cmath>
#include <thread>
#include <unordered_map>

namespace stlx {

OrientOptions::OrientOptions()
    : overhangDegrees(45), samples(256), flatFaces(48), results(6), minSeparation(20), threads(0) {}

PrintOrientation::PrintOrientation()
    : down(0, 0, -1), overhangArea(0), supportVolume(0), contactArea(0), height(0), score(0), overhangShare(0) {}

Mat4 rotationToBed(const Vec3& downIn) {
    Vec3 d = normalize(downIn);
    const Vec3 target(0, 0, -1);
    float c = dot(d, target);
    if (c > 0.999999f) return Mat4::identity();
    if (c < -0.999999f) return Mat4::rotateX(180);
    Vec3 axis = cross(d, target);
    float deg = std::acos(std::max(-1.0f, std::min(1.0f, c))) * 180.0f / 3.14159265358979f;
    return Mat4::rotate(axis, deg);
}

namespace {

struct Prep {
    const Mesh* mesh;
    std::vector<float> area;  // per triangle
    double surface;
    float diagonal;
};

Prep prepare(const Mesh& m) {
    Prep p;
    p.mesh = &m;
    p.area.resize(m.triangleCount());
    double s = 0;
    for (size_t i = 0; i < m.triangleCount(); ++i) {
        const Tri& t = m.triangles[i];
        float a = 0.5f * length(cross(m.vertices[t.b] - m.vertices[t.a], m.vertices[t.c] - m.vertices[t.a]));
        p.area[i] = a;
        s += a;
    }
    p.surface = s;
    p.diagonal = m.bounds().diagonal();
    return p;
}

// Scores `down` over every `stride`-th triangle and vertex (stride 1 = exact).
PrintOrientation evaluate(const Prep& p, const Vec3& downIn, float overhangDeg, size_t stride) {
    const Mesh& m = *p.mesh;
    PrintOrientation o;
    o.down = normalize(downIn);
    o.rotation = rotationToBed(o.down);
    if (!m.triangleCount() || p.surface <= 0) return o;
    Vec3 up = -o.down;
    float lo = 1e30f, hi = -1e30f;
    for (size_t i = 0; i < m.vertexCount(); i += stride) {
        float h = dot(m.vertices[i], up);
        lo = std::min(lo, h);
        hi = std::max(hi, h);
    }
    float D = std::max(p.diagonal, 1e-9f);
    float overTol = D * 1e-4f, contactTol = D * 3e-3f;
    float cosOver = std::cos(radians(overhangDeg)), cosFlat = std::cos(radians(10.0f));
    double over = 0, support = 0, contact = 0;
    double weight = static_cast<double>(stride);
    for (size_t i = 0; i < m.triangleCount(); i += stride) {
        float nz = dot(m.normals[i], up);
        if (!(nz < -cosOver)) continue;
        const Tri& t = m.triangles[i];
        float ha = dot(m.vertices[t.a], up), hb = dot(m.vertices[t.b], up), hc = dot(m.vertices[t.c], up);
        float tmax = std::max(ha, std::max(hb, hc));
        double a = p.area[i] * weight;
        if (nz < -cosFlat && tmax - lo <= contactTol) {
            contact += a;
        } else if ((ha + hb + hc) / 3.0f > lo + overTol) {  // the same rule as isOverhang
            over += a;
            support += a * (-nz) * ((ha + hb + hc) / 3.0f - lo);
        }
    }
    o.overhangArea = over;
    o.supportVolume = support;
    o.contactArea = contact;
    o.height = hi - lo;
    o.overhangShare = over / p.surface;
    o.score = support / (p.surface * D) + 0.004 * (1 - std::min(contact / (0.02 * p.surface), 1.0)) + 0.002 * o.height / D;
    return o;
}

// Directions to try: the axes, an even spread, and the largest flat areas.
std::vector<Vec3> candidates(const Prep& p, const OrientOptions& opt) {
    std::vector<Vec3> dirs;
    static const float ax[6][3] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    for (int i = 0; i < 6; ++i) dirs.push_back(Vec3(ax[i][0], ax[i][1], ax[i][2]));
    int n = std::max(0, opt.samples);
    const float golden = 3.14159265358979f * (3 - std::sqrt(5.0f));
    for (int i = 0; i < n; ++i) {
        float z = 1 - 2 * (i + 0.5f) / n, r = std::sqrt(std::max(0.0f, 1 - z * z)), a = golden * i;
        dirs.push_back(Vec3(r * std::cos(a), r * std::sin(a), z));
    }
    // Flat areas: normals bucketed on a 1/24 grid, area-weighted.
    const Mesh& m = *p.mesh;
    struct Bucket {
        double area;
        Vec3 sum;
    };
    std::unordered_map<long long, Bucket> buckets;
    for (size_t i = 0; i < m.triangleCount(); ++i) {
        const Vec3& nn = m.normals[i];
        long long kx = static_cast<long long>(std::floor(nn.x * 24 + 0.5f)) + 32;
        long long ky = static_cast<long long>(std::floor(nn.y * 24 + 0.5f)) + 32;
        long long kz = static_cast<long long>(std::floor(nn.z * 24 + 0.5f)) + 32;
        Bucket& b = buckets[(kx << 16) | (ky << 8) | kz];
        b.area += p.area[i];
        b.sum = b.sum + nn * p.area[i];
    }
    std::vector<std::pair<double, Vec3> > flat;
    flat.reserve(buckets.size());
    for (std::unordered_map<long long, Bucket>::const_iterator it = buckets.begin(); it != buckets.end(); ++it)
        if (length(it->second.sum) > 0) flat.push_back(std::make_pair(it->second.area, normalize(it->second.sum)));
    size_t keep = std::min(flat.size(), static_cast<size_t>(std::max(0, opt.flatFaces)));
    std::partial_sort(flat.begin(), flat.begin() + keep, flat.end(),
                      [](const std::pair<double, Vec3>& a, const std::pair<double, Vec3>& b) { return a.first > b.first; });
    for (size_t i = 0; i < keep; ++i) dirs.push_back(flat[i].second);
    return dirs;
}

template <class F>
void parallelFor(size_t n, int threads, F f) {
    if (threads <= 1 || n < 2) {
        for (size_t i = 0; i < n; ++i) f(i);
        return;
    }
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.push_back(std::thread([t, threads, n, &f]() {
            for (size_t i = static_cast<size_t>(t); i < n; i += static_cast<size_t>(threads)) f(i);
        }));
    for (size_t i = 0; i < pool.size(); ++i) pool[i].join();
}

int threadCount(int wanted) {
    if (wanted > 0) return wanted;
    unsigned h = std::thread::hardware_concurrency();
    return h ? static_cast<int>(h) : 4;
}

// Hill climb from `o`: tilt by `step` degrees in 8 directions, keep any
// improvement, halve the step when none helps (8 down to 0.5 degrees).
PrintOrientation refine(const Prep& p, PrintOrientation o, float overhangDeg, size_t stride) {
    float step = 8;
    for (int iter = 0; iter < 60 && step >= 0.5f; ++iter) {
        Vec3 d = o.down;
        Vec3 helper = std::fabs(d.z) < 0.9f ? Vec3(0, 0, 1) : Vec3(1, 0, 0);
        Vec3 e1 = normalize(cross(d, helper)), e2 = cross(d, e1);
        float c = std::cos(radians(step)), sn = std::sin(radians(step));
        bool better = false;
        for (int k = 0; k < 8; ++k) {
            float a = radians(45.0f * k);
            Vec3 dir = normalize(d * c + (e1 * std::cos(a) + e2 * std::sin(a)) * sn);
            PrintOrientation t = evaluate(p, dir, overhangDeg, stride);
            if (t.score < o.score - 1e-12) {
                o = t;
                better = true;
            }
        }
        if (!better) step *= 0.5f;
    }
    return o;
}

bool byScore(const PrintOrientation& a, const PrintOrientation& b) {
    if (a.score != b.score) return a.score < b.score;
    // Deterministic order for equal scores.
    if (a.down.z != b.down.z) return a.down.z < b.down.z;
    if (a.down.y != b.down.y) return a.down.y < b.down.y;
    return a.down.x < b.down.x;
}

}  // namespace

PrintOrientation evaluatePrintOrientation(const Mesh& mesh, const Vec3& down, const OrientOptions& options) {
    Prep p = prepare(mesh);
    return evaluate(p, down, options.overhangDegrees, 1);
}

std::vector<PrintOrientation> findPrintOrientations(const Mesh& mesh, const OrientOptions& opt) {
    std::vector<PrintOrientation> out;
    if (!mesh.triangleCount()) return out;
    Prep p = prepare(mesh);
    std::vector<Vec3> dirs = candidates(p, opt);
    int threads = threadCount(opt.threads);
    const size_t kSample = 200000;
    size_t stride = mesh.triangleCount() > kSample ? (mesh.triangleCount() + kSample - 1) / kSample : 1;
    std::vector<PrintOrientation> scored(dirs.size());
    parallelFor(dirs.size(), threads, [&](size_t i) { scored[i] = evaluate(p, dirs[i], opt.overhangDegrees, stride); });
    std::sort(scored.begin(), scored.end(), byScore);
    // The best directions, refined: the true optimum usually lies between
    // the directions tried (a torus lying exactly flat, a tilted base).
    {
        size_t top = std::min(scored.size(), static_cast<size_t>(std::max(8, opt.results * 2)));
        std::vector<PrintOrientation> better(top);
        parallelFor(top, threads, [&](size_t i) { better[i] = refine(p, scored[i], opt.overhangDegrees, stride); });
        scored.insert(scored.end(), better.begin(), better.end());
        std::sort(scored.begin(), scored.end(), byScore);
    }
    if (stride > 1) {
        // The best of the sample, scored exactly.
        size_t top = std::min(scored.size(), static_cast<size_t>(std::max(24, opt.results * 4)));
        scored.resize(top);
        parallelFor(top, threads, [&](size_t i) { scored[i] = evaluate(p, scored[i].down, opt.overhangDegrees, 1); });
        std::sort(scored.begin(), scored.end(), byScore);
    }
    float minCos = std::cos(radians(std::max(0.0f, opt.minSeparation)));
    for (size_t i = 0; i < scored.size() && static_cast<int>(out.size()) < std::max(1, opt.results); ++i) {
        bool near = false;
        for (size_t k = 0; k < out.size() && !near; ++k) near = dot(out[k].down, scored[i].down) > minCos;
        if (!near) out.push_back(scored[i]);
    }
    return out;
}

void orientForPrint(Mesh& mesh, const PrintOrientation& o) {
    mesh.transform(o.rotation);
    mesh.placeOnBed();
}

}  // namespace stlx

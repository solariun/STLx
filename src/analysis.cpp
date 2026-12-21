// STLx - src/analysis.cpp: edges, statistics, repairs, smooth normals, slicing.
// SPDX-License-Identifier: MIT
#include "stlx/analysis.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace stlx {

namespace {

std::uint64_t edgeKey(std::uint32_t a, std::uint32_t b) {
    if (a > b) std::swap(a, b);
    return (static_cast<std::uint64_t>(a) << 32) | b;
}

std::uint32_t vtx(const Tri& t, int k) { return k == 0 ? t.a : (k == 1 ? t.b : t.c); }

}  // namespace

// ---------------------------------------------------------------- EdgeList --

void EdgeList::build(const Mesh& mesh) {
    edges_.clear();
    boundary_ = nonManifold_ = inconsistent_ = 0;
    size_t nt = mesh.triangleCount();
    neighbours_.assign(nt * 3, kNone);
    // Sort (key, face*3+k) pairs: faster and smaller than a hash map for
    // millions of edges.
    std::vector<std::pair<std::uint64_t, std::uint32_t> > half(nt * 3);
    for (size_t i = 0; i < nt; ++i)
        for (int k = 0; k < 3; ++k)
            half[i * 3 + k] = std::make_pair(edgeKey(vtx(mesh.triangles[i], k), vtx(mesh.triangles[i], (k + 1) % 3)),
                                             static_cast<std::uint32_t>(i * 3 + k));
    std::sort(half.begin(), half.end());
    edges_.reserve(nt * 3 / 2 + 1);
    for (size_t i = 0; i < half.size();) {
        size_t j = i + 1;
        while (j < half.size() && half[j].first == half[i].first) ++j;
        Edge e;
        e.v0 = static_cast<std::uint32_t>(half[i].first >> 32);
        e.v1 = static_cast<std::uint32_t>(half[i].first & 0xFFFFFFFFu);
        e.f0 = half[i].second / 3;
        e.f1 = j - i >= 2 ? half[i + 1].second / 3 : kNone;
        e.faces = static_cast<std::uint32_t>(j - i);
        e.sameDirection = false;
        if (e.faces == 1) ++boundary_;
        if (e.faces > 2) ++nonManifold_;
        if (e.faces == 2) {
            std::uint32_t h0 = half[i].second, h1 = half[i + 1].second;
            const Tri& t0 = mesh.triangles[h0 / 3];
            const Tri& t1 = mesh.triangles[h1 / 3];
            std::uint32_t a0 = vtx(t0, h0 % 3), a1 = vtx(t1, h1 % 3);
            e.sameDirection = a0 == a1;
            if (e.sameDirection) ++inconsistent_;
            neighbours_[h0] = h1 / 3;
            neighbours_[h1] = h0 / 3;
        }
        edges_.push_back(e);
        i = j;
    }
}

std::vector<std::uint32_t> EdgeList::featureEdges(const Mesh& mesh, float deg) const {
    std::vector<std::uint32_t> out;
    float c = std::cos(radians(deg));
    for (size_t i = 0; i < edges_.size(); ++i) {
        const Edge& e = edges_[i];
        if (e.faces != 2 || dot(mesh.normals[e.f0], mesh.normals[e.f1]) < c) out.push_back(static_cast<std::uint32_t>(i));
    }
    return out;
}

// --------------------------------------------------------------- MeshStats --

MeshStats::MeshStats()
    : triangles(0), vertices(0), edges(0), boundaryEdges(0), nonManifoldEdges(0), inconsistentEdges(0), degenerate(0),
      flippedNormals(0), shells(0), objects(0), smallObjects(0), surfaceArea(0), volume(0), watertight(false), consistent(false), outward(false),
      eulerCharacteristic(0), genus(-1), minEdge(0), maxEdge(0), meanEdge(0), overhangArea(0), overhangDegrees(45) {}

std::string MeshStats::verdict() const {
    if (triangles == 0) return "empty";
    std::string s;
    char b[96];
    if (watertight && consistent && outward)
        s = "watertight";
    else {
        if (boundaryEdges) {
            std::snprintf(b, sizeof b, "%zu open edges", boundaryEdges);
            s += b;
        }
        if (nonManifoldEdges) {
            std::snprintf(b, sizeof b, "%s%zu non-manifold edges", s.empty() ? "" : ", ", nonManifoldEdges);
            s += b;
        }
        if (!consistent) {
            std::snprintf(b, sizeof b, "%s%zu flipped neighbours", s.empty() ? "" : ", ", inconsistentEdges);
            s += b;
        }
        if (watertight && consistent && !outward) s += "inside out";
    }
    return s;
}

bool isOverhang(const Mesh& mesh, size_t i, float deg, float bedZ, float tol) {
    const Vec3& n = mesh.normals[i];
    if (!(n.z < -std::cos(radians(deg)))) return false;
    // On the bed only when its centre is: a face touching the bed with one
    // corner but rising from it still needs support along its length.
    float mid = (mesh.corner(i, 0).z + mesh.corner(i, 1).z + mesh.corner(i, 2).z) / 3.0f;
    return mid > bedZ + tol;
}

size_t labelShells(const Mesh& mesh, const EdgeList& edges, std::vector<std::uint32_t>& shellOf) {
    // Union-find over vertices joined by triangles (also joins shells that
    // touch only at non-manifold edges or vertices, as slicers do).
    (void)edges;
    std::vector<std::uint32_t> parent(mesh.vertexCount());
    for (size_t i = 0; i < parent.size(); ++i) parent[i] = static_cast<std::uint32_t>(i);
    struct F {
        static std::uint32_t find(std::vector<std::uint32_t>& p, std::uint32_t x) {
            while (p[x] != x) {
                p[x] = p[p[x]];
                x = p[x];
            }
            return x;
        }
    };
    for (size_t i = 0; i < mesh.triangleCount(); ++i) {
        const Tri& t = mesh.triangles[i];
        std::uint32_t ra = F::find(parent, t.a), rb = F::find(parent, t.b), rc = F::find(parent, t.c);
        if (ra != rb) parent[rb] = ra;
        rc = F::find(parent, rc);
        ra = F::find(parent, ra);
        if (ra != rc) parent[rc] = ra;
    }
    std::vector<std::uint32_t> id(parent.size(), kNone);
    size_t count = 0;
    shellOf.resize(mesh.triangleCount());
    for (size_t i = 0; i < mesh.triangleCount(); ++i) {
        std::uint32_t r = F::find(parent, mesh.triangles[i].a);
        if (id[r] == kNone) id[r] = static_cast<std::uint32_t>(count++);
        shellOf[i] = id[r];
    }
    return count;
}

size_t labelObjects(const Mesh& mesh, const EdgeList& edges, std::vector<std::uint32_t>& objectOf) {
    const size_t n = mesh.triangleCount();
    objectOf.assign(n, 0);
    if (!n) return 0;
    const std::vector<std::uint32_t>& nb = edges.neighbours();
    const bool groups = mesh.hasGroups();
    std::vector<std::uint32_t> parent(n);
    for (size_t i = 0; i < n; ++i) parent[i] = static_cast<std::uint32_t>(i);
    struct F {
        static std::uint32_t find(std::vector<std::uint32_t>& p, std::uint32_t x) {
            while (p[x] != x) {
                p[x] = p[p[x]];
                x = p[x];
            }
            return x;
        }
    };
    if (nb.size() == n * 3) {
        for (size_t i = 0; i < n; ++i)
            for (int k = 0; k < 3; ++k) {
                std::uint32_t j = nb[i * 3 + k];
                if (j == kNone || j >= n) continue;
                if (groups && mesh.groupOf[i] != mesh.groupOf[j]) continue;
                std::uint32_t a = F::find(parent, static_cast<std::uint32_t>(i)), b = F::find(parent, j);
                if (a != b) parent[std::max(a, b)] = std::min(a, b);
            }
    }
    // Number the roots by size, largest first.
    std::vector<std::uint32_t> size(n, 0);
    for (size_t i = 0; i < n; ++i) ++size[F::find(parent, static_cast<std::uint32_t>(i))];
    std::vector<std::uint32_t> roots;
    for (size_t i = 0; i < n; ++i)
        if (parent[i] == i) roots.push_back(static_cast<std::uint32_t>(i));
    std::stable_sort(roots.begin(), roots.end(),
                     [&size](std::uint32_t a, std::uint32_t b) { return size[a] > size[b]; });
    std::vector<std::uint32_t> id(n, kNone);
    for (size_t r = 0; r < roots.size(); ++r) id[roots[r]] = static_cast<std::uint32_t>(r);
    for (size_t i = 0; i < n; ++i) objectOf[i] = id[F::find(parent, static_cast<std::uint32_t>(i))];
    return roots.size();
}

MeshStats analyze(const Mesh& mesh, const AnalyzeOptions& o, std::vector<std::uint32_t>* objectOut) {
    MeshStats s;
    s.triangles = mesh.triangleCount();
    s.vertices = mesh.vertexCount();
    s.overhangDegrees = o.overhangDegrees;
    if (s.triangles == 0) return s;
    s.bounds = mesh.bounds();
    s.size = s.bounds.size();
    EdgeList el;
    el.build(mesh);
    s.edges = el.size();
    s.boundaryEdges = el.boundaryCount();
    s.nonManifoldEdges = el.nonManifoldCount();
    s.inconsistentEdges = el.inconsistentCount();
    s.watertight = s.boundaryEdges == 0 && s.nonManifoldEdges == 0;
    s.consistent = s.inconsistentEdges == 0;
    // Area, volume, centroids: about a reference point (the box centre)
    // for precision far from the origin.
    Vec3 ref = s.bounds.center();
    double vol = 0, area = 0, cx = 0, cy = 0, cz = 0, ax = 0, ay = 0, az = 0;
    float tol = s.bounds.diagonal() * 1e-4f;
    for (size_t i = 0; i < s.triangles; ++i) {
        Vec3 a = mesh.corner(i, 0) - ref, b = mesh.corner(i, 1) - ref, c = mesh.corner(i, 2) - ref;
        double ar = 0.5 * length(cross(b - a, c - a));
        if (!(ar > 0)) ++s.degenerate;
        area += ar;
        double v = dot(a, cross(b, c)) / 6.0;
        vol += v;
        cx += v * (a.x + b.x + c.x) / 4.0;
        cy += v * (a.y + b.y + c.y) / 4.0;
        cz += v * (a.z + b.z + c.z) / 4.0;
        ax += ar * (a.x + b.x + c.x) / 3.0;
        ay += ar * (a.y + b.y + c.y) / 3.0;
        az += ar * (a.z + b.z + c.z) / 3.0;
        if (i < mesh.fileNormals.size() && length(mesh.fileNormals[i]) > 0.5f && dot(mesh.fileNormals[i], mesh.normals[i]) < 0)
            ++s.flippedNormals;
        if (isOverhang(mesh, i, o.overhangDegrees, s.bounds.min.z, tol)) s.overhangArea += ar;
    }
    s.surfaceArea = area;
    s.volume = vol;
    s.outward = vol > 0;
    if (area > 0) s.areaCentroid = ref + Vec3(static_cast<float>(ax / area), static_cast<float>(ay / area), static_cast<float>(az / area));
    if (std::fabs(vol) > 1e-12 * std::max(1.0, static_cast<double>(s.bounds.diagonal())))
        s.centerOfMass = ref + Vec3(static_cast<float>(cx / vol), static_cast<float>(cy / vol), static_cast<float>(cz / vol));
    else
        s.centerOfMass = s.areaCentroid;
    double mn = 1e300, mx = 0, sum = 0;
    for (size_t i = 0; i < el.size(); ++i) {
        double l = distance(mesh.vertices[el.edges()[i].v0], mesh.vertices[el.edges()[i].v1]);
        mn = std::min(mn, l);
        mx = std::max(mx, l);
        sum += l;
    }
    s.minEdge = el.size() ? mn : 0;
    s.maxEdge = mx;
    s.meanEdge = el.size() ? sum / el.size() : 0;
    std::vector<std::uint32_t> shellOf;
    s.shells = labelShells(mesh, el, shellOf);
    s.objects = labelObjects(mesh, el, shellOf);
    {
        // Tiny: under 0.5 % of the surface (slivers and chips left by a modeller).
        std::vector<double> area(s.objects, 0.0);
        double total = 0;
        for (size_t i = 0; i < shellOf.size(); ++i) {
            const Tri& t = mesh.triangles[i];
            double a = triangleArea(mesh.vertices[t.a], mesh.vertices[t.b], mesh.vertices[t.c]);
            area[shellOf[i]] += a;
            total += a;
        }
        for (size_t k = 0; k < area.size(); ++k)
            if (s.objects > 1 && area[k] < total * 0.005) ++s.smallObjects;
    }
    if (objectOut) objectOut->swap(shellOf);
    s.eulerCharacteristic = static_cast<long>(s.vertices) - static_cast<long>(s.edges) + static_cast<long>(s.triangles);
    if (s.watertight && s.shells == 1) s.genus = (2 - s.eulerCharacteristic) / 2;
    return s;
}

// ----------------------------------------------------------------- repairs --

std::string RepairReport::summary() const {
    char b[256];
    std::snprintf(b, sizeof b, "%zu vertices welded, %zu degenerate removed, %zu flipped, %zu shells turned outward, %zu unused vertices",
                  welded, degenerateRemoved, flipped, shellsInverted, unusedRemoved);
    return b;
}

size_t orientConsistently(Mesh& mesh, size_t* shellsInverted) {
    size_t nt = mesh.triangleCount();
    if (shellsInverted) *shellsInverted = 0;
    if (!nt) return 0;
    // Edges -> the half-edges on them; flood fill flipping neighbours that
    // run a shared edge the same way.
    std::vector<std::pair<std::uint64_t, std::uint32_t> > half(nt * 3);
    for (size_t i = 0; i < nt; ++i)
        for (int k = 0; k < 3; ++k)
            half[i * 3 + k] = std::make_pair(edgeKey(vtx(mesh.triangles[i], k), vtx(mesh.triangles[i], (k + 1) % 3)),
                                             static_cast<std::uint32_t>(i * 3 + k));
    std::sort(half.begin(), half.end());
    std::vector<std::uint32_t> partner(nt * 3, kNone);
    for (size_t i = 0; i + 1 < half.size();) {
        size_t j = i + 1;
        while (j < half.size() && half[j].first == half[i].first) ++j;
        if (j - i == 2) {
            partner[half[i].second] = half[i + 1].second;
            partner[half[i + 1].second] = half[i].second;
        }
        i = j;
    }
    std::vector<signed char> state(nt, 0);  // 0 unseen, 1 keep, -1 flip
    std::vector<std::uint32_t> stack, shell;
    size_t flipped = 0;
    for (size_t seed = 0; seed < nt; ++seed) {
        if (state[seed]) continue;
        state[seed] = 1;
        stack.push_back(static_cast<std::uint32_t>(seed));
        shell.clear();
        bool closed = true;
        while (!stack.empty()) {
            std::uint32_t f = stack.back();
            stack.pop_back();
            shell.push_back(f);
            for (int k = 0; k < 3; ++k) {
                std::uint32_t h = f * 3 + k, p = partner[h];
                if (p == kNone) {
                    closed = false;
                    continue;
                }
                std::uint32_t g = p / 3;
                // Directions as the triangles are now, with f's decision applied.
                const Tri& tf = mesh.triangles[f];
                const Tri& tg = mesh.triangles[g];
                std::uint32_t fa = vtx(tf, k), ga = vtx(tg, p % 3);
                bool same = fa == ga;           // same direction before flips
                bool fFlip = state[f] < 0;
                bool wantFlip = same ? !fFlip : fFlip;
                if (!state[g]) {
                    state[g] = wantFlip ? -1 : 1;
                    stack.push_back(g);
                }
            }
        }
        for (size_t i = 0; i < shell.size(); ++i)
            if (state[shell[i]] < 0) {
                std::swap(mesh.triangles[shell[i]].b, mesh.triangles[shell[i]].c);
                ++flipped;
                state[shell[i]] = 2;  // done (keeps it non-zero)
            }
        if (closed) {
            double vol = 0;
            for (size_t i = 0; i < shell.size(); ++i) {
                const Tri& t = mesh.triangles[shell[i]];
                vol += dot(mesh.vertices[t.a], cross(mesh.vertices[t.b], mesh.vertices[t.c]));
            }
            if (vol < 0) {
                for (size_t i = 0; i < shell.size(); ++i) std::swap(mesh.triangles[shell[i]].b, mesh.triangles[shell[i]].c);
                if (shellsInverted) ++*shellsInverted;
            }
        }
    }
    mesh.computeNormals();
    return flipped;
}

RepairReport repair(Mesh& mesh, float tol) {
    RepairReport r;
    if (tol > 0) r.welded = mesh.weld(tol);
    r.degenerateRemoved = mesh.removeDegenerate();
    r.unusedRemoved = mesh.removeUnusedVertices();
    r.flipped = orientConsistently(mesh, &r.shellsInverted);
    return r;
}

// ----------------------------------------------------------------- shading --

void cornerNormals(const Mesh& mesh, float crease, std::vector<Vec3>& out) {
    size_t nt = mesh.triangleCount(), nv = mesh.vertexCount();
    out.assign(nt * 3, Vec3());
    // Vertex -> triangles (CSR).
    std::vector<std::uint32_t> start(nv + 1, 0);
    for (size_t i = 0; i < nt; ++i) {
        ++start[mesh.triangles[i].a + 1];
        ++start[mesh.triangles[i].b + 1];
        ++start[mesh.triangles[i].c + 1];
    }
    for (size_t v = 0; v < nv; ++v) start[v + 1] += start[v];
    std::vector<std::uint32_t> fill(start.begin(), start.end() - 1), list(nt * 3);
    for (size_t i = 0; i < nt; ++i) {
        list[fill[mesh.triangles[i].a]++] = static_cast<std::uint32_t>(i);
        list[fill[mesh.triangles[i].b]++] = static_cast<std::uint32_t>(i);
        list[fill[mesh.triangles[i].c]++] = static_cast<std::uint32_t>(i);
    }
    std::vector<float> area(nt);
    for (size_t i = 0; i < nt; ++i) area[i] = triangleArea(mesh.corner(i, 0), mesh.corner(i, 1), mesh.corner(i, 2));
    float c = std::cos(radians(crease));
    bool smoothAll = crease >= 180;
    for (size_t i = 0; i < nt; ++i) {
        const Vec3& n = mesh.normals[i];
        for (int k = 0; k < 3; ++k) {
            std::uint32_t v = vtx(mesh.triangles[i], k);
            Vec3 sum;
            for (std::uint32_t j = start[v]; j < start[v + 1]; ++j) {
                std::uint32_t f = list[j];
                const Vec3& m = mesh.normals[f];
                if (smoothAll || f == i || dot(n, m) >= c) sum += m * area[f];
            }
            Vec3 r = normalize(sum);
            out[i * 3 + k] = length(r) > 0 ? r : n;
        }
    }
}

// ---------------------------------------------------------- simplification --

Mesh simplify(const Mesh& mesh, size_t target) {
    if (mesh.triangleCount() <= target || target < 4) return mesh;
    Box3 b = mesh.bounds();
    Vec3 s = b.size();
    float longest = std::max(s.x, std::max(s.y, s.z));
    if (!(longest > 0)) return mesh;
    // A surface crossing a g^3 grid touches about 3 g^2 cells (2 triangles each).
    double g = std::sqrt(static_cast<double>(target) / 5.0);
    g = std::max(4.0, std::min(4096.0, g));
    float cell = static_cast<float>(longest / g);
    std::unordered_map<std::uint64_t, std::uint32_t> cellOf;
    cellOf.reserve(mesh.vertexCount() / 2 + 16);
    std::vector<std::uint32_t> remap(mesh.vertexCount());
    std::vector<Vec3> sum;
    std::vector<std::uint32_t> count;
    for (size_t i = 0; i < mesh.vertexCount(); ++i) {
        Vec3 q = (mesh.vertices[i] - b.min) / cell;
        std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(q.x) & 0x1FFFFF) << 42) |
                            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(q.y) & 0x1FFFFF) << 21) |
                            static_cast<std::uint64_t>(static_cast<std::uint32_t>(q.z) & 0x1FFFFF);
        std::unordered_map<std::uint64_t, std::uint32_t>::iterator it = cellOf.find(key);
        std::uint32_t id;
        if (it == cellOf.end()) {
            id = static_cast<std::uint32_t>(sum.size());
            cellOf.insert(std::make_pair(key, id));
            sum.push_back(Vec3());
            count.push_back(0);
        } else {
            id = it->second;
        }
        sum[id] += mesh.vertices[i];
        ++count[id];
        remap[i] = id;
    }
    Mesh out;
    out.name = mesh.name;
    out.vertices.resize(sum.size());
    for (size_t i = 0; i < sum.size(); ++i) out.vertices[i] = sum[i] / static_cast<float>(count[i]);
    bool col = mesh.hasColors(), grp = mesh.hasGroups(), obj = mesh.hasObjects();
    if (grp) out.groupNames = mesh.groupNames;
    out.triangles.reserve(target * 2);
    for (size_t i = 0; i < mesh.triangleCount(); ++i) {
        std::uint32_t a = remap[mesh.triangles[i].a], c1 = remap[mesh.triangles[i].b], c2 = remap[mesh.triangles[i].c];
        if (a == c1 || c1 == c2 || a == c2) continue;
        Tri t = {a, c1, c2};
        out.triangles.push_back(t);
        if (col) out.colors.push_back(mesh.colors[i]);
        if (grp) out.groupOf.push_back(mesh.groupOf[i]);
        if (obj) out.objectOf.push_back(mesh.objectOf[i]);  // the proxy keeps the original's objects
    }
    out.computeNormals();
    return out;
}

// ----------------------------------------------------------------- slicing --

std::vector<Segment> sliceZ(const Mesh& mesh, float h) {
    std::vector<Segment> out;
    for (size_t i = 0; i < mesh.triangleCount(); ++i) {
        Vec3 p[3] = {mesh.corner(i, 0), mesh.corner(i, 1), mesh.corner(i, 2)};
        Vec3 hit[2];
        int n = 0;
        for (int k = 0; k < 3 && n < 2; ++k) {
            const Vec3& a = p[k];
            const Vec3& b = p[(k + 1) % 3];
            bool sa = a.z >= h, sb = b.z >= h;
            if (sa == sb) continue;
            float t = (h - a.z) / (b.z - a.z);
            hit[n++] = lerp(a, b, t);
        }
        if (n == 2) {
            Segment s = {hit[0], hit[1]};
            out.push_back(s);
        }
    }
    return out;
}

LayerInfo layerAt(const Box3& b, float h, int index) {
    LayerInfo li;
    float height = b.empty() ? 0 : b.max.z - b.min.z;
    if (!(h > 0)) h = 0.2f;
    double n = std::ceil(height / h - 1e-4);
    li.count = n < 1 ? 1 : (n > 1e8 ? 100000000 : static_cast<int>(n));
    li.index = index <= 0 || index > li.count ? li.count : index;
    float base = b.empty() ? 0 : b.min.z;
    li.top = std::min(base + li.index * h, base + height);
    li.bottom = std::max(base, li.top - h);
    if (li.index == li.count) li.top = base + height;
    return li;
}

std::vector<float> layerAreas(const Mesh& mesh, float h) {
    if (!(h > 0)) h = 0.2f;
    Box3 b = mesh.bounds();
    LayerInfo all = layerAt(b, h, 0);
    std::vector<double> area(static_cast<size_t>(all.count), 0.0);
    if (mesh.empty()) return std::vector<float>(area.size(), 0.0f);
    const double base = b.min.z;
    for (size_t i = 0; i < mesh.triangleCount(); ++i) {
        const Vec3 &p0 = mesh.corner(i, 0), &p1 = mesh.corner(i, 1), &p2 = mesh.corner(i, 2);
        float lo = std::min(p0.z, std::min(p1.z, p2.z)), hi = std::max(p0.z, std::max(p1.z, p2.z));
        if (!(hi > lo)) continue;  // flat: no segment
        // Layers whose middle plane lies in [lo, hi).
        long first = static_cast<long>(std::ceil((lo - base) / h - 0.5));
        long last = static_cast<long>(std::ceil((hi - base) / h - 0.5)) - 1;
        if (first < 0) first = 0;
        if (last >= all.count) last = all.count - 1;
        if (first > last) continue;
        Vec3 n = cross(p1 - p0, p2 - p0);
        // The contour runs counter-clockwise (seen from above) round the
        // outside: along up x n.
        double tx = -n.y, ty = n.x;
        const Vec3* v[3] = {&p0, &p1, &p2};
        for (long k = first; k <= last; ++k) {
            double z = base + (k + 0.5) * h;
            double px[2], py[2];
            int m = 0;
            for (int e = 0; e < 3 && m < 2; ++e) {
                const Vec3& a = *v[e];
                const Vec3& c = *v[(e + 1) % 3];
                if ((a.z <= z) == (c.z <= z)) continue;  // half-open: each crossing once
                double t = (z - a.z) / (static_cast<double>(c.z) - a.z);
                px[m] = a.x + (c.x - a.x) * t;
                py[m] = a.y + (c.y - a.y) * t;
                ++m;
            }
            if (m < 2) continue;
            double dx = px[1] - px[0], dy = py[1] - py[0];
            double cr = px[0] * py[1] - px[1] * py[0];
            area[static_cast<size_t>(k)] += (dx * tx + dy * ty >= 0 ? cr : -cr) * 0.5;
        }
    }
    std::vector<float> out(area.size());
    for (size_t k = 0; k < area.size(); ++k) out[k] = static_cast<float>(std::max(0.0, area[k]));
    return out;
}

}  // namespace stlx

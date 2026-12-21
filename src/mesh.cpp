// STLx - src/mesh.cpp: the indexed mesh and its edits.
// SPDX-License-Identifier: MIT
#include "stlx/mesh.h"

#include <cmath>
#include <cstring>
#include <unordered_map>

namespace stlx {

namespace {

struct VecKey {
    std::uint32_t x, y, z;
    bool operator==(const VecKey& o) const { return x == o.x && y == o.y && z == o.z; }
};
struct VecKeyHash {
    size_t operator()(const VecKey& k) const {
        std::uint64_t h = k.x * 0x9E3779B97F4A7C15ull;
        h ^= (k.y + 0x7F4A7C15ull + (h << 6) + (h >> 2)) * 0xBF58476D1CE4E5B9ull;
        h ^= (k.z + 0x94D049BBull + (h << 6) + (h >> 2)) * 0x94D049BB133111EBull;
        return static_cast<size_t>(h ^ (h >> 31));
    }
};

std::uint32_t bits(float f) {
    if (f == 0) f = 0;  // -0 == +0
    std::uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

VecKey keyOf(const Vec3& p) {
    VecKey k = {bits(p.x), bits(p.y), bits(p.z)};
    return k;
}

}  // namespace

struct Mesh::WeldTable {
    std::unordered_map<VecKey, std::uint32_t, VecKeyHash> map;
};

Mesh::Mesh() : weld_(0), revision_(1), group_(0) {}
Mesh::~Mesh() { delete weld_; }
Mesh::Mesh(const Mesh& o)
    : name(o.name), vertices(o.vertices), triangles(o.triangles), normals(o.normals), fileNormals(o.fileNormals),
      colors(o.colors), groupOf(o.groupOf), groupNames(o.groupNames), objectOf(o.objectOf), weld_(0), revision_(o.revision_), group_(o.group_) {}
Mesh& Mesh::operator=(const Mesh& o) {
    if (this != &o) {
        name = o.name;
        vertices = o.vertices;
        triangles = o.triangles;
        normals = o.normals;
        fileNormals = o.fileNormals;
        colors = o.colors;
        groupOf = o.groupOf;
        groupNames = o.groupNames;
        objectOf = o.objectOf;
        group_ = o.group_;
        delete weld_;
        weld_ = 0;
        revision_ = o.revision_ + 1;
    }
    return *this;
}

void Mesh::reserve(size_t n) {
    triangles.reserve(n);
    normals.reserve(n);
    vertices.reserve(n / 2 + 3);
}

void Mesh::clear() {
    vertices.clear();
    triangles.clear();
    normals.clear();
    fileNormals.clear();
    colors.clear();
    groupOf.clear();
    groupNames.clear();
    objectOf.clear();
    group_ = 0;
    delete weld_;
    weld_ = 0;
    ++revision_;
}

void Mesh::beginGroup(const std::string& groupName) {
    if (groupNames.empty() && !triangles.empty()) groupNames.push_back(name);
    if (groupOf.size() != triangles.size()) groupOf.assign(triangles.size(), 0);
    groupNames.push_back(groupName);
    group_ = static_cast<std::uint32_t>(groupNames.size() - 1);
}

void Mesh::compactGroups() {
    if (groupNames.empty()) return;
    if (groupOf.size() != triangles.size()) {
        clearGroups();
        return;
    }
    // Groups without triangles go; one group left is no grouping.
    std::vector<std::uint32_t> remap(groupNames.size(), 0xFFFFFFFFu);
    std::vector<std::string> names;
    for (size_t i = 0; i < groupOf.size(); ++i) {
        std::uint32_t g = groupOf[i] < groupNames.size() ? groupOf[i] : 0;
        if (remap[g] == 0xFFFFFFFFu) {
            remap[g] = static_cast<std::uint32_t>(names.size());
            names.push_back(groupNames[g]);
        }
        groupOf[i] = remap[g];
    }
    if (names.size() <= 1) {
        clearGroups();
        return;
    }
    groupNames.swap(names);
    group_ = static_cast<std::uint32_t>(groupNames.size() - 1);
    ++revision_;
}

void Mesh::clearGroups() {
    groupOf.clear();
    groupNames.clear();
    group_ = 0;
    ++revision_;
}

std::uint32_t Mesh::addVertex(const Vec3& p) {
    vertices.push_back(p);
    return static_cast<std::uint32_t>(vertices.size() - 1);
}

void Mesh::addTriangle(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    Tri t = {a, b, c};
    triangles.push_back(t);
    normals.push_back(triangleNormal(vertices[a], vertices[b], vertices[c]));
    if (!fileNormals.empty()) fileNormals.push_back(Vec3());
    if (!colors.empty()) colors.push_back(colors.back());
    if (!groupNames.empty()) groupOf.push_back(group_);
    ++revision_;
}

size_t Mesh::addTriangle(const Vec3& a, const Vec3& b, const Vec3& c) {
    if (!weld_) {
        weld_ = new WeldTable;
        weld_->map.reserve(vertices.size() * 2 + 16);
        for (size_t i = 0; i < vertices.size(); ++i)
            weld_->map.insert(std::make_pair(keyOf(vertices[i]), static_cast<std::uint32_t>(i)));
    }
    std::uint32_t idx[3];
    const Vec3* p[3] = {&a, &b, &c};
    for (int k = 0; k < 3; ++k) {
        VecKey key = keyOf(*p[k]);
        std::unordered_map<VecKey, std::uint32_t, VecKeyHash>::iterator it = weld_->map.find(key);
        if (it != weld_->map.end()) {
            idx[k] = it->second;
        } else {
            idx[k] = addVertex(*p[k]);
            weld_->map.insert(std::make_pair(key, idx[k]));
        }
    }
    Tri t = {idx[0], idx[1], idx[2]};
    triangles.push_back(t);
    normals.push_back(triangleNormal(a, b, c));
    if (!fileNormals.empty()) fileNormals.push_back(Vec3());
    if (!colors.empty()) colors.push_back(colors.back());
    if (!groupNames.empty()) groupOf.push_back(group_);
    ++revision_;
    return triangles.size() - 1;
}

size_t Mesh::addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& n) {
    if (fileNormals.size() != triangles.size()) fileNormals.resize(triangles.size());
    size_t i = addTriangle(a, b, c);
    if (fileNormals.size() <= i) fileNormals.resize(i + 1);
    fileNormals[i] = n;
    return i;
}

size_t Mesh::addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& n, Color col) {
    if (colors.size() != triangles.size()) colors.resize(triangles.size(), color(200, 200, 200));
    size_t i = addTriangle(a, b, c, n);
    if (colors.size() <= i) colors.resize(i + 1);
    colors[i] = col;
    return i;
}

void Mesh::finishBuilding() {
    delete weld_;
    weld_ = 0;
    compactGroups();
}

void Mesh::computeNormals() {
    normals.resize(triangles.size());
    for (size_t i = 0; i < triangles.size(); ++i) normals[i] = triangleNormal(corner(i, 0), corner(i, 1), corner(i, 2));
    ++revision_;
}

Box3 Mesh::bounds() const {
    Box3 b;
    for (size_t i = 0; i < vertices.size(); ++i) b.extend(vertices[i]);
    return b;
}

void Mesh::transform(const Mat4& m) {
    for (size_t i = 0; i < vertices.size(); ++i) vertices[i] = m.transformPoint(vertices[i]);
    // A mirroring matrix (negative determinant of the 3x3 part) turns the
    // triangles inside out: flip them back.
    float det = m.m[0][0] * (m.m[1][1] * m.m[2][2] - m.m[1][2] * m.m[2][1]) -
                m.m[0][1] * (m.m[1][0] * m.m[2][2] - m.m[1][2] * m.m[2][0]) +
                m.m[0][2] * (m.m[1][0] * m.m[2][1] - m.m[1][1] * m.m[2][0]);
    if (det < 0)
        for (size_t i = 0; i < triangles.size(); ++i) std::swap(triangles[i].b, triangles[i].c);
    if (!fileNormals.empty()) {
        Mat4 nm = m.inverse().transposed();
        for (size_t i = 0; i < fileNormals.size(); ++i) fileNormals[i] = normalize(nm.transformDirection(fileNormals[i]));
    }
    delete weld_;
    weld_ = 0;
    computeNormals();
}

void Mesh::centerAtOrigin() {
    Box3 b = bounds();
    if (!b.empty()) translate(-b.center());
}

void Mesh::placeOnBed() {
    Box3 b = bounds();
    if (b.empty()) return;
    Vec3 c = b.center();
    translate(Vec3(-c.x, -c.y, -b.min.z));
}

void Mesh::flipWinding() {
    for (size_t i = 0; i < triangles.size(); ++i) std::swap(triangles[i].b, triangles[i].c);
    for (size_t i = 0; i < fileNormals.size(); ++i) fileNormals[i] = -fileNormals[i];
    computeNormals();
}

size_t Mesh::weld(float tol) {
    if (!(tol > 0) || vertices.empty()) return 0;
    // Grid cells of size tol; a vertex joins an earlier one within tol in
    // its cell or the 26 around it.
    struct CellKey {
        long long x, y, z;
        bool operator==(const CellKey& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct CellHash {
        size_t operator()(const CellKey& k) const {
            std::uint64_t h = static_cast<std::uint64_t>(k.x) * 73856093ull ^ static_cast<std::uint64_t>(k.y) * 19349663ull ^
                              static_cast<std::uint64_t>(k.z) * 83492791ull;
            return static_cast<size_t>(h ^ (h >> 29));
        }
    };
    std::unordered_map<CellKey, std::vector<std::uint32_t>, CellHash> grid;
    std::vector<std::uint32_t> remap(vertices.size());
    std::vector<Vec3> kept;
    float t2 = tol * tol;
    for (size_t i = 0; i < vertices.size(); ++i) {
        const Vec3& p = vertices[i];
        CellKey k = {static_cast<long long>(std::floor(p.x / tol)), static_cast<long long>(std::floor(p.y / tol)),
                     static_cast<long long>(std::floor(p.z / tol))};
        long found = -1;
        for (int dx = -1; dx <= 1 && found < 0; ++dx)
            for (int dy = -1; dy <= 1 && found < 0; ++dy)
                for (int dz = -1; dz <= 1 && found < 0; ++dz) {
                    CellKey n = {k.x + dx, k.y + dy, k.z + dz};
                    std::unordered_map<CellKey, std::vector<std::uint32_t>, CellHash>::const_iterator it = grid.find(n);
                    if (it == grid.end()) continue;
                    for (size_t j = 0; j < it->second.size(); ++j) {
                        Vec3 d = kept[it->second[j]] - p;
                        if (dot(d, d) <= t2) {
                            found = it->second[j];
                            break;
                        }
                    }
                }
        if (found < 0) {
            found = static_cast<long>(kept.size());
            kept.push_back(p);
            grid[k].push_back(static_cast<std::uint32_t>(found));
        }
        remap[i] = static_cast<std::uint32_t>(found);
    }
    size_t removed = vertices.size() - kept.size();
    vertices.swap(kept);
    for (size_t i = 0; i < triangles.size(); ++i) {
        triangles[i].a = remap[triangles[i].a];
        triangles[i].b = remap[triangles[i].b];
        triangles[i].c = remap[triangles[i].c];
    }
    delete weld_;
    weld_ = 0;
    removeDegenerate();
    computeNormals();
    return removed;
}

size_t Mesh::removeDegenerate(float minArea) {
    size_t out = 0;
    bool fn = fileNormals.size() == triangles.size(), co = colors.size() == triangles.size();
    bool gr = !groupOf.empty() && groupOf.size() == triangles.size();
    bool ob = hasObjects();
    for (size_t i = 0; i < triangles.size(); ++i) {
        const Tri& t = triangles[i];
        bool bad = t.a == t.b || t.b == t.c || t.a == t.c;
        if (!bad) {
            float area = triangleArea(vertices[t.a], vertices[t.b], vertices[t.c]);
            bad = !(area > minArea);
        }
        if (bad) continue;
        triangles[out] = t;
        if (fn) fileNormals[out] = fileNormals[i];
        if (co) colors[out] = colors[i];
        if (gr) groupOf[out] = groupOf[i];
        if (ob) objectOf[out] = objectOf[i];
        ++out;
    }
    size_t removed = triangles.size() - out;
    triangles.resize(out);
    if (fn) fileNormals.resize(out);
    if (co) colors.resize(out);
    if (gr) groupOf.resize(out);
    if (ob) objectOf.resize(out);
    computeNormals();
    return removed;
}

size_t Mesh::removeUnusedVertices() {
    std::vector<std::uint32_t> remap(vertices.size(), 0xFFFFFFFFu);
    std::vector<Vec3> kept;
    for (size_t i = 0; i < triangles.size(); ++i) {
        std::uint32_t* v[3] = {&triangles[i].a, &triangles[i].b, &triangles[i].c};
        for (int k = 0; k < 3; ++k) {
            if (remap[*v[k]] == 0xFFFFFFFFu) {
                remap[*v[k]] = static_cast<std::uint32_t>(kept.size());
                kept.push_back(vertices[*v[k]]);
            }
            *v[k] = remap[*v[k]];
        }
    }
    size_t removed = vertices.size() - kept.size();
    vertices.swap(kept);
    delete weld_;
    weld_ = 0;
    ++revision_;
    return removed;
}

void Mesh::append(const Mesh& o, bool asGroup) {
    std::uint32_t base = static_cast<std::uint32_t>(vertices.size());
    objectOf.clear();  // the parts may join: not known any more
    // Groups: kept from both, the other mesh as a new group when asked.
    bool groups = asGroup || hasGroups() || o.hasGroups();
    std::uint32_t groupBase = 0;
    if (groups) {
        if (!hasGroups()) {
            groupNames.assign(1, name);
            groupOf.assign(triangles.size(), 0);
        }
        groupBase = static_cast<std::uint32_t>(groupNames.size());
        if (o.hasGroups())
            groupNames.insert(groupNames.end(), o.groupNames.begin(), o.groupNames.end());
        else
            groupNames.push_back(o.name);
    }
    bool fn = !fileNormals.empty() || !o.fileNormals.empty();
    bool co = hasColors() || o.hasColors();
    if (fn) {
        fileNormals.resize(triangles.size());
    }
    if (co) colors.resize(triangles.size(), color(200, 200, 200));
    vertices.insert(vertices.end(), o.vertices.begin(), o.vertices.end());
    for (size_t i = 0; i < o.triangles.size(); ++i) {
        Tri t = {o.triangles[i].a + base, o.triangles[i].b + base, o.triangles[i].c + base};
        triangles.push_back(t);
        if (fn) fileNormals.push_back(o.fileNormals.size() == o.triangles.size() ? o.fileNormals[i] : Vec3());
        if (co) colors.push_back(o.hasColors() ? o.colors[i] : color(200, 200, 200));
        if (groups) groupOf.push_back(groupBase + (o.hasGroups() ? o.groupOf[i] : 0));
    }
    if (groups) group_ = static_cast<std::uint32_t>(groupNames.size() - 1);
    delete weld_;
    weld_ = 0;
    computeNormals();
}

}  // namespace stlx

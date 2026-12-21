// ============================================================================
//  STLx - load, analyse and render STL meshes.  C++11, no dependencies.
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/mesh.h
//
//  What this file does
//  -------------------
//  stlx::Mesh, an indexed triangle mesh:
//    vertices      unique positions (STL triangles are welded on load:
//                  corners with exactly the same coordinates share one)
//    triangles     3 vertex indices each, counter-clockwise seen from
//                  outside (the STL rule)
//    normals       one unit normal per triangle, computed from the corners
//    fileNormals   the normals the file stored (may be zero or wrong)
//    colors        per-triangle colours when the file had them
//  and the operations that change it: transform, centre, place on the bed,
//  flip, weld with a tolerance, remove degenerate triangles, merge.
//  Every change bumps revision(), so caches (the renderer's edges and
//  smooth normals) know when to rebuild; call touch() after editing the
//  public vectors yourself.
// ============================================================================
#ifndef STLX_MESH_H
#define STLX_MESH_H

#include <cstdint>
#include <string>
#include <vector>

#include "math.h"

namespace stlx {

struct Tri {
    std::uint32_t a, b, c;  // vertex indices
};

class Mesh {
public:
    Mesh();

    std::string name;              // "solid <name>" or the file's name
    std::vector<Vec3> vertices;
    std::vector<Tri> triangles;
    std::vector<Vec3> normals;     // per triangle, computed (computeNormals)
    std::vector<Vec3> fileNormals; // per triangle, as stored in the file (may be empty)
    std::vector<Color> colors;     // per triangle, empty when the file had none
    // Groups: the solids of a multi-solid ASCII file ("solid wheels" ...
    // "endsolid wheels") or meshes appended as groups.  groupOf[i] is the
    // group of triangle i and groupNames[g] its name; both empty for a mesh
    // of one group.  (Objects, the connected parts, are found by
    // labelShells in analysis.h.)
    std::vector<std::uint32_t> groupOf;
    std::vector<std::string> groupNames;
    // Objects (labelObjects in analysis.h: the separate parts, e.g. for
    // different filaments), when someone worked them out: stlview does on
    // every load and edit (analyze(mesh, options, &mesh.objectOf)).  Kept by
    // copies, removeDegenerate and simplify; dropped by append.  Valid only
    // while objectOf.size() == triangleCount(); otherwise not known.
    std::vector<std::uint32_t> objectOf;
    bool hasObjects() const { return !objectOf.empty() && objectOf.size() == triangles.size(); }

    size_t vertexCount() const { return vertices.size(); }
    size_t triangleCount() const { return triangles.size(); }
    bool empty() const { return triangles.empty(); }
    bool hasColors() const { return !colors.empty() && colors.size() == triangles.size(); }
    bool hasGroups() const { return groupNames.size() > 1 && groupOf.size() == triangles.size(); }
    size_t groupCount() const { return hasGroups() ? groupNames.size() : (triangles.empty() ? 0 : 1); }
    // Triangles added from now on belong to a new group called `name`.
    void beginGroup(const std::string& name);
    // Forgets the groups (one group).
    void clearGroups();
    // Drops groups without triangles (finishBuilding does it); one group
    // left means no groups.
    void compactGroups();

    // The three corners of triangle i.
    const Vec3& corner(size_t i, int k) const {
        const Tri& t = triangles[i];
        return vertices[k == 0 ? t.a : (k == 1 ? t.b : t.c)];
    }

    // ---- building
    // Adds a triangle by its corners; corners equal to an earlier corner
    // (bit for bit, -0 == +0) reuse that vertex.  Returns its index.
    size_t addTriangle(const Vec3& a, const Vec3& b, const Vec3& c);
    // Same with a stored normal and colour.
    size_t addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& fileNormal);
    size_t addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& fileNormal, Color color);
    // Adds a vertex without welding; returns its index (indexed builders).
    std::uint32_t addVertex(const Vec3& p);
    void addTriangle(std::uint32_t a, std::uint32_t b, std::uint32_t c);
    // Frees the welding table (done by loaders; addTriangle then rebuilds it).
    void finishBuilding();
    void reserve(size_t triangles);
    void clear();

    // ---- derived data
    void computeNormals();
    Box3 bounds() const;
    std::uint64_t revision() const { return revision_; }
    void touch() { ++revision_; }

    // ---- changes (each recomputes normals and bumps the revision)
    void transform(const Mat4& m);       // flips the winding if m mirrors
    void translate(const Vec3& t) { transform(Mat4::translate(t)); }
    void scale(float s) { transform(Mat4::scale(s)); }
    void rotate(const Vec3& axis, float degrees) { transform(Mat4::rotate(axis, degrees)); }
    void centerAtOrigin();               // bounding box centre to (0, 0, 0)
    void placeOnBed();                   // centred in x / y, lowest point at z = 0
    void flipWinding();                  // turns every triangle inside out
    // Merges vertices closer than `tolerance` (grid hashing); returns how
    // many were removed.  Triangles that collapse are removed too.
    size_t weld(float tolerance);
    // Removes triangles with repeated corners or (near) zero area; returns
    // how many.
    size_t removeDegenerate(float minArea = 0);
    // Removes vertices no triangle uses; returns how many.
    size_t removeUnusedVertices();
    // Appends `other` (its vertices are not welded to ours).
    // Adds another mesh's triangles; asGroup makes them a group of their
    // own (named after other.name; this mesh's triangles become the first
    // group when it had none).  Groups of either mesh are kept.
    void append(const Mesh& other, bool asGroup = false);

private:
    struct WeldTable;
    WeldTable* weld_;
    std::uint64_t revision_;
    std::uint32_t group_;  // the group new triangles join (with groupNames not empty)

public:
    ~Mesh();
    Mesh(const Mesh& o);
    Mesh& operator=(const Mesh& o);
};

}  // namespace stlx

#endif

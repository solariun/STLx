// ============================================================================
//  STLx - load, analyse and render STL meshes.  C++11, no dependencies.
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/analysis.h
//
//  What this file does
//  -------------------
//  What a mesh is made of and whether it can be printed:
//    EdgeList      every unique edge with the (up to two) triangles on it;
//                  boundary edges (one triangle: a hole), non-manifold
//                  edges (three or more), feature edges (a crease sharper
//                  than an angle), silhouettes for a view direction
//    MeshStats     counts, size, area, volume, centre of mass, shells,
//                  watertightness, winding consistency, Euler number and
//                  genus, degenerate and flipped facets, overhang area
//    repairs       orient triangles consistently (outward), drop
//                  degenerate ones, weld, all in one call
//    cornerNormals smooth shading normals with a crease angle
//    slice         the outline of a mesh cut by a plane z = h
// ============================================================================
#ifndef STLX_ANALYSIS_H
#define STLX_ANALYSIS_H

#include <cstdint>
#include <string>
#include <vector>

#include "mesh.h"

namespace stlx {

struct Edge {
    std::uint32_t v0, v1;     // vertex indices, v0 < v1
    std::uint32_t f0, f1;     // triangles; f1 = kNone for a boundary edge
    std::uint32_t faces;      // how many triangles share it (2 = manifold)
    bool sameDirection;       // f0 and f1 run the edge the same way (inconsistent winding)
};
const std::uint32_t kNone = 0xFFFFFFFFu;

class EdgeList {
public:
    // Builds the edges of `mesh` (O(n), hashing).
    void build(const Mesh& mesh);
    const std::vector<Edge>& edges() const { return edges_; }
    size_t size() const { return edges_.size(); }
    size_t boundaryCount() const { return boundary_; }
    size_t nonManifoldCount() const { return nonManifold_; }
    size_t inconsistentCount() const { return inconsistent_; }
    // Indices into edges() of the edges whose two triangles meet at more
    // than `degrees` (plus every boundary and non-manifold edge).
    std::vector<std::uint32_t> featureEdges(const Mesh& mesh, float degrees) const;
    // Per triangle, its neighbours across edges ab, bc, ca (kNone = none or
    // non-manifold).
    const std::vector<std::uint32_t>& neighbours() const { return neighbours_; }

private:
    std::vector<Edge> edges_;
    std::vector<std::uint32_t> neighbours_;
    size_t boundary_ = 0, nonManifold_ = 0, inconsistent_ = 0;
};

struct MeshStats {
    MeshStats();
    size_t triangles, vertices, edges;
    size_t boundaryEdges;     // holes
    size_t nonManifoldEdges;  // 3+ faces on one edge
    size_t inconsistentEdges; // neighbours with opposite winding
    size_t degenerate;        // zero-area triangles
    size_t flippedNormals;    // stored normal points against the winding (> 90°)
    size_t shells;            // connected parts (joined also at a shared vertex)
    size_t objects;           // separate objects (labelObjects)
    size_t smallObjects;      // of them, those with under 0.5 % of the surface area (slivers, chips)
    Box3 bounds;
    Vec3 size;
    double surfaceArea;
    double volume;            // signed (divergence theorem); > 0 when outward
    Vec3 centerOfMass;        // of the solid (uniform density); the area centroid if volume is ~0
    Vec3 areaCentroid;
    bool watertight;          // no boundary and no non-manifold edge
    bool consistent;          // every shared edge runs both ways
    bool outward;             // volume > 0
    long eulerCharacteristic; // V - E + F
    long genus;               // holes through a closed single shell (-1: not defined)
    double minEdge, maxEdge, meanEdge;
    double overhangArea;      // area facing down steeper than the overhang angle
    float overhangDegrees;    // the angle used (from vertical)
    // "watertight", "2 holes" ... a one-line verdict for printing.
    std::string verdict() const;
};

struct AnalyzeOptions {
    AnalyzeOptions() : overhangDegrees(45) {}
    float overhangDegrees;  // a facet overhangs when its normal is within this of straight down... see isOverhang
};

// Everything in one pass (plus an EdgeList).
// objectOf, when given, receives labelObjects (e.g. &mesh.objectOf, to
// keep the objects with the mesh).
MeshStats analyze(const Mesh& mesh, const AnalyzeOptions& options = AnalyzeOptions(),
                  std::vector<std::uint32_t>* objectOf = 0);
// Triangle i is an overhang: it faces down more steeply than `degrees`
// from vertical (45 = the usual printing rule) and is not on the bed
// (its centre above bedZ + tolerance).
bool isOverhang(const Mesh& mesh, size_t i, float degrees, float bedZ, float tolerance);

// Per triangle, the shell (connected part) it belongs to; returns the count.
size_t labelShells(const Mesh& mesh, const EdgeList& edges, std::vector<std::uint32_t>& shellOf);
// Per triangle, the object it belongs to; returns the count.  Objects are
// the parts a multi-material print could give different filaments: the
// triangles joined across shared (manifold) edges, never across a group
// (Mesh::groupOf) and never through a mere shared vertex or a non-manifold
// edge, so parts that only touch are still apart.  Numbered by size:
// object 0 has the most triangles.
size_t labelObjects(const Mesh& mesh, const EdgeList& edges, std::vector<std::uint32_t>& objectOf);

// ---- repairs
struct RepairReport {
    RepairReport() : welded(0), degenerateRemoved(0), flipped(0), shellsInverted(0), unusedRemoved(0) {}
    size_t welded, degenerateRemoved, flipped, shellsInverted, unusedRemoved;
    std::string summary() const;
};
// Makes neighbouring triangles agree (flood fill per shell) and turns
// closed shells with negative volume inside out.  Returns triangles flipped.
size_t orientConsistently(Mesh& mesh, size_t* shellsInverted = 0);
// weld(tolerance) if tolerance > 0, remove degenerate and unused, orient.
RepairReport repair(Mesh& mesh, float weldTolerance = 0);

// ---- shading
// Normal for every corner (3 per triangle): the area-weighted average of
// the triangles around the vertex whose normal is within `creaseDegrees`
// of this triangle's (flat across sharper creases).
void cornerNormals(const Mesh& mesh, float creaseDegrees, std::vector<Vec3>& out);

// ---- simplification
// A lighter copy for previews (vertex clustering on a grid): about
// `targetTriangles` triangles, shape kept, small details merged.  Returns
// a copy when the mesh is already smaller.
Mesh simplify(const Mesh& mesh, size_t targetTriangles);

// ---- slicing
struct Segment {
    Vec3 a, b;
};
// The segments where the plane z = height cuts the mesh.
std::vector<Segment> sliceZ(const Mesh& mesh, float height);
// Layers of a print: the box sliced every `layerHeight` from its bottom.
struct LayerInfo {
    int index;      // 1 = the first layer
    int count;      // layers in all
    float bottom, top;
};
// Layer `index` (1 = first; 0 or past the end = the last; clamped).
LayerInfo layerAt(const Box3& bounds, float layerHeight, int index);
// The model's cross-section area in every layer (index 0 = the first),
// measured at the middle of each layer: how much material each layer
// prints.  One pass over the triangles (each adds its signed segment to
// the layers it crosses), so it is cheap even for millions of triangles.
// Exact for closed, consistently wound meshes; open meshes give an
// estimate (never below 0).  layerAt(bounds, layerHeight, 0).count values.
std::vector<float> layerAreas(const Mesh& mesh, float layerHeight);

}  // namespace stlx

#endif

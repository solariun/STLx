// ==========================================================================
//  File:   include/stlx/orient.h  -  the best way to lay a model on a 3D
//          printer's bed.
//
//  A model prints best resting on a large flat face, with little area
//  hanging over empty space (overhangs need support material) and not too
//  tall.  findPrintOrientations() tries many directions (the model's
//  large flat faces, the six axes and an even spread over the sphere),
//  scores each one and returns the best few, far enough apart to be real
//  alternatives.  orientForPrint() turns the mesh to one of them and puts
//  it on the bed.
//
//  Part of STLx (MIT).  No dependencies beyond the C++11 standard library.
// ==========================================================================
#pragma once

#include <vector>

#include "math.h"
#include "mesh.h"

namespace stlx {

struct OrientOptions {
    OrientOptions();
    float overhangDegrees;  // steeper than this from vertical needs support (default 45)
    int samples;            // directions spread over the sphere (default 256)
    int flatFaces;          // large flat areas tried as the bed face (default 48)
    int results;            // best orientations returned (default 6)
    float minSeparation;    // degrees between two returned orientations (default 20)
    int threads;            // 0 = every core
};

struct PrintOrientation {
    PrintOrientation();
    Vec3 down;              // the model direction that goes onto the bed (unit, model space)
    Mat4 rotation;          // turns the model so `down` points to -Z
    double overhangArea;    // area that needs support
    double supportVolume;   // estimate: each overhang's area seen from below x its height above the bed
    double contactArea;     // area lying flat on the bed
    float height;           // print height
    double score;           // lower is better (support, then contact, then height)
    // Share of the surface: overhangArea / surface area, 0..1.
    double overhangShare;
};

// The rotation that points `down` to -Z (the shortest turn; a half turn
// about X when `down` is +Z).
Mat4 rotationToBed(const Vec3& down);

// One orientation scored (down in model space).
PrintOrientation evaluatePrintOrientation(const Mesh& mesh, const Vec3& down,
                                          const OrientOptions& options = OrientOptions());

// The best orientations, best first (at most options.results; none for an
// empty mesh).  On meshes over 200 000 triangles the directions are first
// ranked on a sample of the triangles, then the best are scored exactly.
std::vector<PrintOrientation> findPrintOrientations(const Mesh& mesh, const OrientOptions& options = OrientOptions());

// Turns the mesh by `o.rotation` and puts it on the bed (centred in x / y,
// lowest point at z = 0).
void orientForPrint(Mesh& mesh, const PrintOrientation& o);

}  // namespace stlx

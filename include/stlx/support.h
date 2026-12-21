// ============================================================================
//  STLx - support structures for printing (FDM and resin).
//  C++11, no dependencies beyond the core.
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/support.h
//
//  What this file does
//  -------------------
//  Builds the supports a print would need under a model, as a mesh you can
//  look at and save with the model:
//
//    Normal   straight pillars under every overhang (FDM): a tapered tip
//             that leaves a gap under the model (the "top Z distance"), a
//             wider foot on the bed, or a small tip where a pillar stands
//             on the model itself.
//    Tree     branches from the overhangs that join into trunks (FDM):
//             less material, fewer marks on the model.
//    Resin    thin pillars whose pointed tips touch the model, the model
//             lifted off the plate (elevation), a raft under it all and
//             cross braces between neighbouring pillars.
//
//  How it works: the model is lifted (elevation, raft), every face that
//  faces down more steeply than the overhang angle is sampled on a grid
//  `spacing` apart (plus the lowest points of islands, which a grid can
//  miss), and from each point a ray goes straight down to the first thing
//  under it: the bed (or raft), or the model.  Pillars that would stand on
//  the model can be left out (buildPlateOnly).
//
//      stlx::SupportOptions o = stlx::SupportOptions::preset(stlx::SupportType::Resin);
//      o.elevation = 6;
//      stlx::SupportResult r = stlx::generateSupports(mesh, o);
//      stlx::Mesh out = stlx::withSupports(mesh, r);   // lifted model + supports
//      stlx::saveStl("part-supported.stl", out, stlx::StlFormat::Binary, err);
// ============================================================================
#ifndef STLX_SUPPORT_H
#define STLX_SUPPORT_H

#include <cstddef>
#include <string>

#include "mesh.h"

namespace stlx {

enum class SupportType { Normal, Tree, Resin };
const char* supportTypeName(SupportType type);  // "normal", "tree", "resin"
bool parseSupportType(const std::string& name, SupportType& type);

struct SupportOptions {
    SupportOptions();  // the Normal preset
    // Sensible values for a type (FDM pillars, FDM trees, resin).
    static SupportOptions preset(SupportType type);

    SupportType type;
    float overhangDegrees;  // a face needs support when it faces down more than this from vertical (45)
    float spacing;          // between support points (mm)
    float diameter;         // of a pillar (trunks are thicker)
    float tipDiameter;      // where it meets the model
    float tipLength;        // the taper from diameter to tipDiameter
    float gap;              // top Z distance: the space left under the model (FDM 0.2; resin 0, the tips touch)
    float elevation;        // lifts the model this far above the bed / raft (resin: a few mm)
    bool raft;              // a plate under everything
    float raftThickness;
    float raftMargin;       // how far the raft reaches past the supports and the model
    float baseDiameter;     // foot of a pillar on the bed (0 = twice the diameter)
    bool buildPlateOnly;    // no pillars standing on the model
    bool islands;           // also support the lowest point of every island
    bool braces;            // cross braces between neighbouring pillars (resin)
    int sides;              // facets round a pillar (default 6)
    size_t maxPoints;       // at most this many support points (the spacing grows to fit)
};

struct SupportResult {
    SupportResult();
    Mesh supports;          // the supports and raft, where they stand under the lifted model
    Vec3 lift;              // the move withSupports applies to the model (raft + elevation)
    size_t points;          // support points (where supports meet the model)
    size_t pillars;         // pillars and trunks
    size_t onModel;         // of them, standing on the model
    size_t skipped;         // points left out (buildPlateOnly, or too close to the model below)
    size_t branches;        // tree branches
    size_t braces;
    float spacing;          // the spacing used (larger than asked when maxPoints was reached)
    double volume;          // material in the supports and raft (approximate)
    double contactArea;     // where the tips touch the model, all together
};

// Supports for `model` as it stands (its lowest point is taken as resting
// on the bed, unless lifted by elevation / raft).
SupportResult generateSupports(const Mesh& model, const SupportOptions& options = SupportOptions());
// The model moved by r.lift, with r.supports added as a group "supports"
// (the model's own groups are kept): ready to save.
Mesh withSupports(const Mesh& model, const SupportResult& r);

}  // namespace stlx

#endif

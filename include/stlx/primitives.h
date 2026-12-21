// ============================================================================
//  STLx - load, analyse and render STL meshes.  C++11, no dependencies.
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/primitives.h
//
//  What this file does
//  -------------------
//  Closed, outward-facing meshes built from parameters: samples, tests and
//  placeholders.  Every shape is centred on the origin (Z up) unless said.
// ============================================================================
#ifndef STLX_PRIMITIVES_H
#define STLX_PRIMITIVES_H

#include <string>
#include <vector>

#include "mesh.h"

namespace stlx {

Mesh makeBox(const Vec3& size);
Mesh makeSphere(float radius, int segments = 48, int rings = 24);
Mesh makeCylinder(float radius, float height, int segments = 48);
Mesh makeCone(float radius, float height, int segments = 48);
Mesh makeTorus(float majorRadius, float minorRadius, int segments = 64, int sides = 24);
// A spur gear plate: `teeth` teeth, outer radius, thickness, with a bore.
Mesh makeGear(int teeth, float radius, float thickness, float boreRadius);
// A small scene of two groups (for groups and objects): "drivetrain" (two
// gears and a shaft) and "blocks" (a box, a ball on it, a cone); six
// objects, on the bed.  makePrimitive("assembly") gives it too (it is not
// in primitiveNames(): it is not one closed shape).

// The names makePrimitive accepts: box, sphere, cylinder, cone, torus, gear.
std::vector<std::string> primitiveNames();
// A sample of each kind sized around 40 units; false for an unknown name.
bool makePrimitive(const std::string& name, Mesh& out);

}  // namespace stlx

#endif

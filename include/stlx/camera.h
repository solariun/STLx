// ============================================================================
//  STLx - load, analyse and render STL meshes.  C++11, no dependencies.
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/camera.h
//
//  What this file does
//  -------------------
//  stlx::Camera, an orbit camera round a target point in a Z-up world:
//    yaw     degrees round Z; 0 looks from the front (-Y towards +Y),
//            90 from the right (+X)
//    pitch   degrees above the horizon, -90 (from below) .. 90 (from above)
//    distance from the target; zoom() scales it
//  Perspective (fovY) or orthographic (the visible height follows the
//  distance, so zooming feels the same in both).  frame() fits a box.
//  The standard views of CAD programs: front, back, left, right, top,
//  bottom, isometric.
// ============================================================================
#ifndef STLX_CAMERA_H
#define STLX_CAMERA_H

#include <string>

#include "math.h"

namespace stlx {

enum class View { Front, Back, Left, Right, Top, Bottom, Iso, IsoBack };
const char* viewName(View v);

class Camera {
public:
    Camera();

    Vec3 target;
    float distance;
    float yaw, pitch, roll;  // degrees
    float fovY;              // degrees (perspective)
    bool orthographic;
    float nearPlane, farPlane;  // set by frame() / fitDepth(); > 0

    Vec3 eye() const;
    Vec3 forward() const;  // unit, from the eye to the target
    Vec3 up() const;       // unit, screen up
    Vec3 right() const;    // unit, screen right
    Mat4 view() const;
    // aspect = visible width / height (in the same units).
    Mat4 projection(float aspect) const;
    // Visible height at the target's distance (world units).
    float viewHeight() const;

    // ---- moves
    void orbit(float dYaw, float dPitch);
    // Moves the target in the screen plane by fractions of the visible
    // height (dx right, dy up).
    void pan(float dx, float dy);
    // distance *= factor (< 1 closer).
    void zoom(float factor);
    // Rotate the picture in the screen plane.
    void spin(float degrees) { roll += degrees; }
    void setView(View v);
    // Looks at `box` from the current direction, filling `fill` (0..1) of
    // the view with aspect `aspect`; sets near / far.
    void frame(const Box3& box, float aspect, float fill = 0.85f);
    // near / far planes that hold `box` from where the camera is now.
    void fitDepth(const Box3& box);

    // The ray through a point of the image, ndcX / ndcY in -1..1 (y up).
    Ray ray(float ndcX, float ndcY, float aspect) const;
};

}  // namespace stlx

#endif

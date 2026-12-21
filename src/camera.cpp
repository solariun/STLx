// STLx - src/camera.cpp: the orbit camera.
// SPDX-License-Identifier: MIT
#include "stlx/camera.h"

#include <algorithm>
#include <cmath>

namespace stlx {

const char* viewName(View v) {
    switch (v) {
        case View::Front: return "front";
        case View::Back: return "back";
        case View::Left: return "left";
        case View::Right: return "right";
        case View::Top: return "top";
        case View::Bottom: return "bottom";
        case View::Iso: return "iso";
        case View::IsoBack: return "iso-back";
    }
    return "?";
}

Camera::Camera()
    : distance(100), yaw(-35), pitch(25), roll(0), fovY(35), orthographic(false), nearPlane(0.1f), farPlane(1000) {}

namespace {
// Direction from the target to the eye.
Vec3 toEye(float yaw, float pitch) {
    float y = radians(yaw), p = radians(pitch);
    return Vec3(std::sin(y) * std::cos(p), -std::cos(y) * std::cos(p), std::sin(p));
}
}  // namespace

Vec3 Camera::eye() const { return target + toEye(yaw, pitch) * distance; }
Vec3 Camera::forward() const { return -toEye(yaw, pitch); }

Vec3 Camera::up() const {
    float y = radians(yaw), p = radians(pitch);
    Vec3 u(-std::sin(y) * std::sin(p), std::cos(y) * std::sin(p), std::cos(p));
    if (roll != 0) {
        Vec3 f = forward(), r = normalize(cross(f, u));
        float c = std::cos(radians(roll)), s = std::sin(radians(roll));
        u = u * c - r * s;
    }
    return normalize(u);
}

Vec3 Camera::right() const { return normalize(cross(forward(), up())); }

Mat4 Camera::view() const { return Mat4::lookAt(eye(), target, up()); }

float Camera::viewHeight() const { return 2 * distance * std::tan(radians(fovY) * 0.5f); }

Mat4 Camera::projection(float aspect) const {
    if (!(aspect > 0)) aspect = 1;
    if (orthographic) {
        float h = viewHeight() * 0.5f, w = h * aspect;
        return Mat4::ortho(-w, w, -h, h, nearPlane, farPlane);
    }
    return Mat4::perspective(fovY, aspect, nearPlane, farPlane);
}

void Camera::orbit(float dy, float dp) {
    yaw = std::fmod(yaw + dy, 360.0f);
    if (yaw > 180) yaw -= 360;
    if (yaw < -180) yaw += 360;
    pitch = clampf(pitch + dp, -90, 90);
}

void Camera::pan(float dx, float dy) {
    float h = viewHeight();
    target += right() * (dx * h) + up() * (dy * h);
}

void Camera::zoom(float f) {
    if (!(f > 0)) return;
    distance = clampf(distance * f, 1e-6f, 1e9f);
}

void Camera::setView(View v) {
    roll = 0;
    switch (v) {
        case View::Front: yaw = 0; pitch = 0; break;
        case View::Back: yaw = 180; pitch = 0; break;
        case View::Left: yaw = -90; pitch = 0; break;
        case View::Right: yaw = 90; pitch = 0; break;
        case View::Top: yaw = 0; pitch = 90; break;
        case View::Bottom: yaw = 0; pitch = -90; break;
        case View::Iso: yaw = -45; pitch = 35.264f; break;
        case View::IsoBack: yaw = 135; pitch = 35.264f; break;
    }
}

void Camera::frame(const Box3& box, float aspect, float fill) {
    if (box.empty()) return;
    if (!(aspect > 0)) aspect = 1;
    if (!(fill > 0)) fill = 0.85f;
    target = box.center();
    // Fit the box's projected extent (its 8 corners in view space).
    Vec3 r = right(), u = up();
    float halfW = 0, halfH = 0, depth = 0;
    for (int i = 0; i < 8; ++i) {
        Vec3 d = box.corner(i) - target;
        halfW = std::max(halfW, std::fabs(dot(d, r)));
        halfH = std::max(halfH, std::fabs(dot(d, u)));
        depth = std::max(depth, std::fabs(dot(d, forward())));
    }
    float needH = std::max(halfH, halfW / aspect) * 2 / fill;
    if (!(needH > 0)) needH = 1;
    float t = std::tan(radians(fovY) * 0.5f);
    // Perspective: the nearest face of the box is closer than the centre.
    distance = needH / (2 * t) + (orthographic ? box.radius() : depth);
    fitDepth(box);
}

void Camera::fitDepth(const Box3& box) {
    float rad = box.empty() ? 1 : std::max(box.radius(), 1e-6f);
    float d = stlx::distance(eye(), box.empty() ? target : box.center());
    // Generous: the grid and axes reach past the box.
    float n = d - rad * 3, f = d + rad * 3;
    if (orthographic) {
        nearPlane = std::max(1e-4f * rad, n);
        if (n <= 0) nearPlane = 1e-4f * rad;
    } else {
        nearPlane = std::max(n, std::max(d, rad) * 0.002f);
    }
    farPlane = std::max(f, nearPlane * 2);
}

Ray Camera::ray(float x, float y, float aspect) const {
    Ray r;
    Vec3 f = forward(), u = up(), rt = right();
    float h = viewHeight() * 0.5f, w = h * aspect;
    if (orthographic) {
        r.origin = eye() + rt * (x * w) + u * (y * h);
        r.direction = f;
    } else {
        r.origin = eye();
        r.direction = normalize(f * distance + rt * (x * w) + u * (y * h));
    }
    return r;
}

}  // namespace stlx

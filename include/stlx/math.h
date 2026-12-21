// ============================================================================
//  STLx - load, analyse and render STL meshes; a terminal viewer on Graphicx.
//  C++11, no dependencies.  https://github.com/solariun/STLx
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/math.h
//
//  What this file does
//  -------------------
//  The small linear algebra the rest of the library uses:
//    stlx::Vec3   3 floats with the usual operators, dot, cross, length
//    stlx::Vec4   homogeneous point (clip space)
//    stlx::Mat4   4x4 matrix, row-major m[row][col], points are columns:
//                 p' = M * p.  translate / scale / rotate / lookAt /
//                 perspective / ortho / inverse
//    stlx::Box3   axis-aligned bounding box
//    stlx::Color  8-bit RGB
//  World coordinates are right-handed and Z-up (the 3D printing convention
//  of STL files).
// ============================================================================
#ifndef STLX_MATH_H
#define STLX_MATH_H

#include <cmath>
#include <cstdint>
#include <limits>

namespace stlx {

const float kPi = 3.14159265358979323846f;
inline float radians(float degrees) { return degrees * kPi / 180.0f; }
inline float degrees(float radians) { return radians * 180.0f / kPi; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// ------------------------------------------------------------------- Color --

struct Color {
    std::uint8_t r, g, b;
};
inline Color color(int r, int g, int b) {
    Color c;
    c.r = static_cast<std::uint8_t>(r < 0 ? 0 : (r > 255 ? 255 : r));
    c.g = static_cast<std::uint8_t>(g < 0 ? 0 : (g > 255 ? 255 : g));
    c.b = static_cast<std::uint8_t>(b < 0 ? 0 : (b > 255 ? 255 : b));
    return c;
}
// 0xRRGGBB.
inline Color hexColor(unsigned v) { return color((v >> 16) & 255, (v >> 8) & 255, v & 255); }
inline bool operator==(Color a, Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
inline bool operator!=(Color a, Color b) { return !(a == b); }
// a + (b - a) * t, t in 0..1.
Color mix(Color a, Color b, float t);
// Each channel times f (clamped).
Color scale(Color c, float f);

// -------------------------------------------------------------------- Vec3 --

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
    float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
    Vec3 operator-() const { return Vec3(-x, -y, -z); }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    Vec3& operator/=(float s) { x /= s; y /= s; z /= s; return *this; }
};
inline Vec3 operator+(Vec3 a, const Vec3& b) { return a += b; }
inline Vec3 operator-(Vec3 a, const Vec3& b) { return a -= b; }
inline Vec3 operator*(Vec3 a, float s) { return a *= s; }
inline Vec3 operator*(float s, Vec3 a) { return a *= s; }
inline Vec3 operator/(Vec3 a, float s) { return a /= s; }
inline bool operator==(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
inline bool operator!=(const Vec3& a, const Vec3& b) { return !(a == b); }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline float distance(const Vec3& a, const Vec3& b) { return length(a - b); }
// Unit vector; (0, 0, 0) stays (0, 0, 0).
inline Vec3 normalize(const Vec3& v) {
    float l = length(v);
    return l > 0 ? v / l : Vec3();
}
inline Vec3 minv(const Vec3& a, const Vec3& b) {
    return Vec3(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z);
}
inline Vec3 maxv(const Vec3& a, const Vec3& b) {
    return Vec3(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z);
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline bool isFinite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
// Normal of the triangle a, b, c (counter-clockwise = front), unit length;
// (0, 0, 0) for a degenerate triangle.
inline Vec3 triangleNormal(const Vec3& a, const Vec3& b, const Vec3& c) { return normalize(cross(b - a, c - a)); }
inline float triangleArea(const Vec3& a, const Vec3& b, const Vec3& c) { return 0.5f * length(cross(b - a, c - a)); }

// -------------------------------------------------------------------- Vec4 --

struct Vec4 {
    float x, y, z, w;
    Vec4() : x(0), y(0), z(0), w(0) {}
    Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
    Vec3 xyz() const { return Vec3(x, y, z); }
};
inline Vec4 lerp(const Vec4& a, const Vec4& b, float t) {
    return Vec4(lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t), lerpf(a.w, b.w, t));
}

// -------------------------------------------------------------------- Mat4 --

struct Mat4 {
    float m[4][4];  // m[row][column]
    Mat4();         // identity
    static Mat4 identity() { return Mat4(); }
    static Mat4 translate(const Vec3& t);
    static Mat4 scale(const Vec3& s);
    static Mat4 scale(float s) { return scale(Vec3(s, s, s)); }
    // Right-handed rotation by `degrees` about `axis` (any length but 0).
    static Mat4 rotate(const Vec3& axis, float degrees);
    static Mat4 rotateX(float degrees) { return rotate(Vec3(1, 0, 0), degrees); }
    static Mat4 rotateY(float degrees) { return rotate(Vec3(0, 1, 0), degrees); }
    static Mat4 rotateZ(float degrees) { return rotate(Vec3(0, 0, 1), degrees); }
    // View matrix: camera at `eye` looking at `target`, `up` roughly up.
    // View space: x right, y up, the camera looks down -z.
    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up);
    // OpenGL-style projections into clip space (NDC z in -1..1).
    static Mat4 perspective(float fovYDegrees, float aspect, float zNear, float zFar);
    static Mat4 ortho(float left, float right, float bottom, float top, float zNear, float zFar);

    Mat4 operator*(const Mat4& o) const;
    Vec4 operator*(const Vec4& v) const;
    Vec3 transformPoint(const Vec3& p) const;      // w = 1, divided by w
    Vec3 transformDirection(const Vec3& d) const;  // w = 0
    Mat4 transposed() const;
    // General inverse; identity when the matrix is singular (ok = false).
    Mat4 inverse(bool* ok = 0) const;
};

// -------------------------------------------------------------------- Box3 --

struct Box3 {
    Vec3 min, max;
    // An empty box (min > max): extend() makes it real.
    Box3()
        : min(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()),
          max(-std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
              -std::numeric_limits<float>::max()) {}
    Box3(const Vec3& a, const Vec3& b) : min(minv(a, b)), max(maxv(a, b)) {}
    bool empty() const { return min.x > max.x || min.y > max.y || min.z > max.z; }
    void extend(const Vec3& p) {
        min = minv(min, p);
        max = maxv(max, p);
    }
    void extend(const Box3& b) {
        if (b.empty()) return;
        extend(b.min);
        extend(b.max);
    }
    Vec3 center() const { return empty() ? Vec3() : (min + max) * 0.5f; }
    Vec3 size() const { return empty() ? Vec3() : max - min; }
    float diagonal() const { return length(size()); }
    float radius() const { return diagonal() * 0.5f; }
    bool contains(const Vec3& p) const {
        return p.x >= min.x && p.y >= min.y && p.z >= min.z && p.x <= max.x && p.y <= max.y && p.z <= max.z;
    }
    // The 8 corners (bit 0: x max, bit 1: y max, bit 2: z max).
    Vec3 corner(int i) const {
        return Vec3((i & 1) ? max.x : min.x, (i & 2) ? max.y : min.y, (i & 4) ? max.z : min.z);
    }
};

// --------------------------------------------------------------------- Ray --

struct Ray {
    Vec3 origin, direction;  // direction unit length
};
// Möller–Trumbore: distance t along the ray to the triangle (both sides),
// with barycentric u, v; false when it misses or is parallel.
bool intersect(const Ray& ray, const Vec3& a, const Vec3& b, const Vec3& c, float& t, float* u = 0, float* v = 0);

}  // namespace stlx

#endif

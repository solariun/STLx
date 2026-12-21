// STLx - src/math.cpp: matrices, colours, ray-triangle intersection.
// SPDX-License-Identifier: MIT
#include "stlx/math.h"

namespace stlx {

Color mix(Color a, Color b, float t) {
    t = clampf(t, 0, 1);
    return color(static_cast<int>(a.r + (b.r - a.r) * t + 0.5f), static_cast<int>(a.g + (b.g - a.g) * t + 0.5f),
                 static_cast<int>(a.b + (b.b - a.b) * t + 0.5f));
}

Color scale(Color c, float f) {
    if (!(f > 0)) return color(0, 0, 0);
    return color(static_cast<int>(c.r * f + 0.5f), static_cast<int>(c.g * f + 0.5f), static_cast<int>(c.b * f + 0.5f));
}

Mat4::Mat4() {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) m[r][c] = r == c ? 1.0f : 0.0f;
}

Mat4 Mat4::translate(const Vec3& t) {
    Mat4 r;
    r.m[0][3] = t.x;
    r.m[1][3] = t.y;
    r.m[2][3] = t.z;
    return r;
}

Mat4 Mat4::scale(const Vec3& s) {
    Mat4 r;
    r.m[0][0] = s.x;
    r.m[1][1] = s.y;
    r.m[2][2] = s.z;
    return r;
}

Mat4 Mat4::rotate(const Vec3& axis, float deg) {
    Vec3 a = normalize(axis);
    float c = std::cos(radians(deg)), s = std::sin(radians(deg)), t = 1 - c;
    Mat4 r;
    r.m[0][0] = t * a.x * a.x + c;
    r.m[0][1] = t * a.x * a.y - s * a.z;
    r.m[0][2] = t * a.x * a.z + s * a.y;
    r.m[1][0] = t * a.x * a.y + s * a.z;
    r.m[1][1] = t * a.y * a.y + c;
    r.m[1][2] = t * a.y * a.z - s * a.x;
    r.m[2][0] = t * a.x * a.z - s * a.y;
    r.m[2][1] = t * a.y * a.z + s * a.x;
    r.m[2][2] = t * a.z * a.z + c;
    return r;
}

Mat4 Mat4::lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
    Vec3 f = normalize(target - eye);
    Vec3 s = normalize(cross(f, up));
    if (length(s) == 0) s = normalize(cross(f, std::fabs(f.z) < 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0)));
    Vec3 u = cross(s, f);
    Mat4 r;
    r.m[0][0] = s.x;
    r.m[0][1] = s.y;
    r.m[0][2] = s.z;
    r.m[1][0] = u.x;
    r.m[1][1] = u.y;
    r.m[1][2] = u.z;
    r.m[2][0] = -f.x;
    r.m[2][1] = -f.y;
    r.m[2][2] = -f.z;
    r.m[0][3] = -dot(s, eye);
    r.m[1][3] = -dot(u, eye);
    r.m[2][3] = dot(f, eye);
    return r;
}

Mat4 Mat4::perspective(float fovY, float aspect, float n, float f) {
    float t = 1.0f / std::tan(radians(fovY) * 0.5f);
    Mat4 r;
    r.m[0][0] = t / aspect;
    r.m[1][1] = t;
    r.m[2][2] = (f + n) / (n - f);
    r.m[2][3] = 2 * f * n / (n - f);
    r.m[3][2] = -1;
    r.m[3][3] = 0;
    return r;
}

Mat4 Mat4::ortho(float l, float rr, float b, float t, float n, float f) {
    Mat4 r;
    r.m[0][0] = 2 / (rr - l);
    r.m[1][1] = 2 / (t - b);
    r.m[2][2] = -2 / (f - n);
    r.m[0][3] = -(rr + l) / (rr - l);
    r.m[1][3] = -(t + b) / (t - b);
    r.m[2][3] = -(f + n) / (f - n);
    return r;
}

Mat4 Mat4::operator*(const Mat4& o) const {
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += m[i][k] * o.m[k][j];
            r.m[i][j] = s;
        }
    return r;
}

Vec4 Mat4::operator*(const Vec4& v) const {
    return Vec4(m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z + m[0][3] * v.w,
                m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z + m[1][3] * v.w,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z + m[2][3] * v.w,
                m[3][0] * v.x + m[3][1] * v.y + m[3][2] * v.z + m[3][3] * v.w);
}

Vec3 Mat4::transformPoint(const Vec3& p) const {
    Vec4 r = (*this) * Vec4(p, 1);
    if (r.w != 0 && r.w != 1) return Vec3(r.x / r.w, r.y / r.w, r.z / r.w);
    return r.xyz();
}

Vec3 Mat4::transformDirection(const Vec3& d) const { return ((*this) * Vec4(d, 0)).xyz(); }

Mat4 Mat4::transposed() const {
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) r.m[i][j] = m[j][i];
    return r;
}

Mat4 Mat4::inverse(bool* ok) const {
    // Gauss-Jordan with partial pivoting, in double.
    double a[4][8];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 8; ++j) a[i][j] = j < 4 ? m[i][j] : (j - 4 == i ? 1.0 : 0.0);
    for (int c = 0; c < 4; ++c) {
        int p = c;
        for (int r = c + 1; r < 4; ++r)
            if (std::fabs(a[r][c]) > std::fabs(a[p][c])) p = r;
        if (std::fabs(a[p][c]) < 1e-12) {
            if (ok) *ok = false;
            return Mat4();
        }
        if (p != c)
            for (int j = 0; j < 8; ++j) {
                double t = a[c][j];
                a[c][j] = a[p][j];
                a[p][j] = t;
            }
        double d = a[c][c];
        for (int j = 0; j < 8; ++j) a[c][j] /= d;
        for (int r = 0; r < 4; ++r)
            if (r != c) {
                double f = a[r][c];
                if (f != 0)
                    for (int j = 0; j < 8; ++j) a[r][j] -= f * a[c][j];
            }
    }
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) r.m[i][j] = static_cast<float>(a[i][j + 4]);
    if (ok) *ok = true;
    return r;
}

bool intersect(const Ray& ray, const Vec3& a, const Vec3& b, const Vec3& c, float& t, float* u, float* v) {
    Vec3 e1 = b - a, e2 = c - a;
    Vec3 p = cross(ray.direction, e2);
    float det = dot(e1, p);
    if (std::fabs(det) < 1e-12f) return false;
    float inv = 1.0f / det;
    Vec3 s = ray.origin - a;
    float uu = dot(s, p) * inv;
    if (uu < -1e-6f || uu > 1 + 1e-6f) return false;
    Vec3 q = cross(s, e1);
    float vv = dot(ray.direction, q) * inv;
    if (vv < -1e-6f || uu + vv > 1 + 1e-6f) return false;
    float tt = dot(e2, q) * inv;
    if (tt < 0) return false;
    t = tt;
    if (u) *u = uu;
    if (v) *v = vv;
    return true;
}

}  // namespace stlx

// STLx - src/primitives.cpp: parametric closed meshes.
// SPDX-License-Identifier: MIT
#include "stlx/primitives.h"

#include <cmath>

namespace stlx {

namespace {

void quad(Mesh& m, std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
    m.addTriangle(a, b, c);
    m.addTriangle(a, c, d);
}

// A closed solid of revolution / extrusion from rings of points: ring i has
// `n` points; caps close the first and last ring with a centre vertex.
void ringsToMesh(Mesh& m, const std::vector<std::vector<Vec3> >& rings, bool capStart, bool capEnd, bool wrapRings) {
    size_t n = rings[0].size();
    std::vector<std::uint32_t> base(rings.size());
    for (size_t r = 0; r < rings.size(); ++r) {
        base[r] = static_cast<std::uint32_t>(m.vertices.size());
        for (size_t i = 0; i < n; ++i) m.addVertex(rings[r][i]);
    }
    size_t last = wrapRings ? rings.size() : rings.size() - 1;
    for (size_t r = 0; r < last; ++r) {
        size_t r2 = (r + 1) % rings.size();
        for (size_t i = 0; i < n; ++i) {
            std::uint32_t j = static_cast<std::uint32_t>((i + 1) % n);
            quad(m, base[r] + static_cast<std::uint32_t>(i), base[r] + j, base[r2] + j, base[r2] + static_cast<std::uint32_t>(i));
        }
    }
    if (capStart) {
        Vec3 c;
        for (size_t i = 0; i < n; ++i) c += rings[0][i];
        std::uint32_t ci = m.addVertex(c / static_cast<float>(n));
        for (size_t i = 0; i < n; ++i)
            m.addTriangle(ci, base[0] + static_cast<std::uint32_t>((i + 1) % n), base[0] + static_cast<std::uint32_t>(i));
    }
    if (capEnd) {
        const std::vector<Vec3>& lr = rings.back();
        Vec3 c;
        for (size_t i = 0; i < n; ++i) c += lr[i];
        std::uint32_t ci = m.addVertex(c / static_cast<float>(n));
        std::uint32_t b = base.back();
        for (size_t i = 0; i < n; ++i) m.addTriangle(ci, b + static_cast<std::uint32_t>(i), b + static_cast<std::uint32_t>((i + 1) % n));
    }
}

}  // namespace

Mesh makeBox(const Vec3& s) {
    Mesh m;
    m.name = "box";
    Vec3 h = s * 0.5f;
    for (int i = 0; i < 8; ++i) m.addVertex(Vec3((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z));
    quad(m, 0, 2, 3, 1);  // bottom (-z)
    quad(m, 4, 5, 7, 6);  // top
    quad(m, 0, 1, 5, 4);  // -y
    quad(m, 2, 6, 7, 3);  // +y
    quad(m, 0, 4, 6, 2);  // -x
    quad(m, 1, 3, 7, 5);  // +x
    return m;
}

Mesh makeSphere(float r, int seg, int rings) {
    if (seg < 3) seg = 3;
    if (rings < 2) rings = 2;
    Mesh m;
    m.name = "sphere";
    std::uint32_t south = m.addVertex(Vec3(0, 0, -r));
    for (int j = 1; j < rings; ++j) {
        float phi = -kPi / 2 + kPi * j / rings;
        for (int i = 0; i < seg; ++i) {
            float th = 2 * kPi * i / seg;
            m.addVertex(Vec3(r * std::cos(phi) * std::cos(th), r * std::cos(phi) * std::sin(th), r * std::sin(phi)));
        }
    }
    std::uint32_t north = m.addVertex(Vec3(0, 0, r));
    for (int i = 0; i < seg; ++i) m.addTriangle(south, 1 + (i + 1) % seg, 1 + i);
    for (int j = 0; j < rings - 2; ++j)
        for (int i = 0; i < seg; ++i) {
            std::uint32_t a = 1 + j * seg + i, b = 1 + j * seg + (i + 1) % seg;
            quad(m, a, b, b + seg, a + seg);
        }
    std::uint32_t top = 1 + (rings - 2) * seg;
    for (int i = 0; i < seg; ++i) m.addTriangle(top + i, top + (i + 1) % seg, north);
    return m;
}

Mesh makeCylinder(float r, float h, int seg) {
    if (seg < 3) seg = 3;
    std::vector<std::vector<Vec3> > rings(2);
    for (int i = 0; i < seg; ++i) {
        float th = 2 * kPi * i / seg;
        rings[0].push_back(Vec3(r * std::cos(th), r * std::sin(th), -h / 2));
        rings[1].push_back(Vec3(r * std::cos(th), r * std::sin(th), h / 2));
    }
    Mesh m;
    m.name = "cylinder";
    ringsToMesh(m, rings, true, true, false);
    return m;
}

Mesh makeCone(float r, float h, int seg) {
    if (seg < 3) seg = 3;
    Mesh m;
    m.name = "cone";
    std::uint32_t apex = m.addVertex(Vec3(0, 0, h / 2));
    std::uint32_t c = m.addVertex(Vec3(0, 0, -h / 2));
    for (int i = 0; i < seg; ++i) {
        float th = 2 * kPi * i / seg;
        m.addVertex(Vec3(r * std::cos(th), r * std::sin(th), -h / 2));
    }
    for (int i = 0; i < seg; ++i) {
        std::uint32_t a = 2 + i, b = 2 + (i + 1) % seg;
        m.addTriangle(a, b, apex);
        m.addTriangle(c, b, a);
    }
    return m;
}

Mesh makeTorus(float R, float r, int seg, int sides) {
    if (seg < 3) seg = 3;
    if (sides < 3) sides = 3;
    std::vector<std::vector<Vec3> > rings(seg);
    for (int i = 0; i < seg; ++i) {
        float u = 2 * kPi * i / seg;
        for (int j = 0; j < sides; ++j) {
            float v = 2 * kPi * j / sides;
            float d = R + r * std::cos(v);
            rings[i].push_back(Vec3(d * std::cos(u), d * std::sin(u), r * std::sin(v)));
        }
    }
    Mesh m;
    m.name = "torus";
    // Ring i -> i+1 goes round the big circle (counter-clockwise from
    // above); points go round the tube: this order faces outward.
    size_t n = sides;
    for (int i = 0; i < seg; ++i)
        for (size_t j = 0; j < n; ++j) m.addVertex(rings[i][j]);
    for (int i = 0; i < seg; ++i) {
        std::uint32_t a0 = static_cast<std::uint32_t>(i * n), b0 = static_cast<std::uint32_t>(((i + 1) % seg) * n);
        for (size_t j = 0; j < n; ++j) {
            std::uint32_t j1 = static_cast<std::uint32_t>((j + 1) % n);
            quad(m, a0 + static_cast<std::uint32_t>(j), b0 + static_cast<std::uint32_t>(j), b0 + j1, a0 + j1);
        }
    }
    return m;
}

Mesh makeGear(int teeth, float R, float t, float bore) {
    if (teeth < 4) teeth = 4;
    int per = 8;  // outline points per tooth
    int n = teeth * per;
    float root = R * 0.82f;
    std::vector<Vec3> outer;
    for (int i = 0; i < n; ++i) {
        float a = 2 * kPi * i / n;
        int k = i % per;
        // root, rise, top, top, top, fall, root, root
        float r = (k == 0 || k == 6 || k == 7) ? root : (k == 1 || k == 5) ? (root + R) / 2 : R;
        outer.push_back(Vec3(r * std::cos(a), r * std::sin(a), 0));
    }
    Mesh m;
    m.name = "gear";
    // Vertices: outer bottom, outer top, bore bottom, bore top.
    std::uint32_t ob = 0, ot = static_cast<std::uint32_t>(n), ib = static_cast<std::uint32_t>(2 * n),
                  it = static_cast<std::uint32_t>(3 * n);
    for (int i = 0; i < n; ++i) m.addVertex(Vec3(outer[i].x, outer[i].y, -t / 2));
    for (int i = 0; i < n; ++i) m.addVertex(Vec3(outer[i].x, outer[i].y, t / 2));
    for (int i = 0; i < n; ++i) {
        float a = 2 * kPi * i / n;
        m.addVertex(Vec3(bore * std::cos(a), bore * std::sin(a), -t / 2));
    }
    for (int i = 0; i < n; ++i) {
        float a = 2 * kPi * i / n;
        m.addVertex(Vec3(bore * std::cos(a), bore * std::sin(a), t / 2));
    }
    for (int i = 0; i < n; ++i) {
        std::uint32_t j = static_cast<std::uint32_t>((i + 1) % n), u = static_cast<std::uint32_t>(i);
        quad(m, ob + u, ob + j, ot + j, ot + u);  // outside wall
        quad(m, ib + j, ib + u, it + u, it + j);  // bore wall (faces inward to the hole)
        quad(m, ot + u, ot + j, it + j, it + u);  // top ring
        quad(m, ob + j, ob + u, ib + u, ib + j);  // bottom ring
    }
    return m;
}

std::vector<std::string> primitiveNames() {
    const char* n[] = {"box", "sphere", "cylinder", "cone", "torus", "gear"};
    return std::vector<std::string>(n, n + 6);
}

Mesh makeAssembly() {
    // (The primitives are centred on the origin; each is lifted to z = 0.)
    // Group "drivetrain": two gears and a shaft through the big one's bore.
    Mesh drive = makeGear(18, 25, 8, 6);
    drive.transform(Mat4::translate(Vec3(0, 0, 4)));
    Mesh small = makeGear(12, 16, 8, 4);
    small.transform(Mat4::translate(Vec3(43, 0, 4)));
    Mesh shaft = makeCylinder(5, 30, 32);
    shaft.transform(Mat4::translate(Vec3(0, 0, 15)));
    drive.append(small);
    drive.append(shaft);
    drive.name = "drivetrain";
    // Group "blocks": a box with a ball resting on it, and a cone.
    Mesh blocks = makeBox(Vec3(30, 30, 20));
    blocks.transform(Mat4::translate(Vec3(-60, 0, 10)));
    Mesh ball = makeSphere(10, 32, 16);
    ball.transform(Mat4::translate(Vec3(-60, 0, 30)));
    Mesh cone = makeCone(12, 30, 32);
    cone.transform(Mat4::translate(Vec3(-60, 40, 15)));
    blocks.append(ball);
    blocks.append(cone);
    blocks.name = "blocks";
    drive.append(blocks, true);
    drive.placeOnBed();
    drive.name = "assembly";
    return drive;
}

bool makePrimitive(const std::string& name, Mesh& out) {
    if (name == "box") out = makeBox(Vec3(40, 30, 20));
    else if (name == "sphere") out = makeSphere(20);
    else if (name == "cylinder") out = makeCylinder(15, 40);
    else if (name == "cone") out = makeCone(20, 40);
    else if (name == "torus") out = makeTorus(20, 7);
    else if (name == "gear") out = makeGear(18, 25, 8, 6);
    else if (name == "assembly") out = makeAssembly();
    else return false;
    out.name = name;
    return true;
}

}  // namespace stlx

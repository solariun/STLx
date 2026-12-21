// ============================================================================
//  STLx - tests of the core library (no Graphicx, no terminal).
//  SPDX-License-Identifier: MIT
//
//    make test            (also runs tests/test_view.cpp)
//    STLX_MODELS=dir ./bin/test-core    also loads every *.stl in dir
// ============================================================================
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <string>
#include <unistd.h>

#include <stlx/stlx.h>

static int g_checks = 0, g_failed = 0;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        ++g_checks;                                                                    \
        if (!(cond)) {                                                                 \
            ++g_failed;                                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
        }                                                                              \
    } while (0)
#define NEAR(a, b, eps) CHECK(std::fabs(static_cast<double>(a) - static_cast<double>(b)) <= (eps))

using namespace stlx;

static std::string tmpPath(const char* name) {
    const char* t = std::getenv("TMPDIR");
    std::string d = t && *t ? t : "/tmp";
    if (d[d.size() - 1] != '/') d += "/";
    return d + "stlx-test-" + std::to_string(static_cast<long long>(getpid())) + "-" + name;
}

// ------------------------------------------------------------------ math --

static void testMath() {
    Vec3 a(1, 2, 3), b(4, 5, 6);
    NEAR(dot(a, b), 32, 1e-6);
    Vec3 c = cross(Vec3(1, 0, 0), Vec3(0, 1, 0));
    CHECK(c == Vec3(0, 0, 1));
    Mat4 r = Mat4::rotateZ(90);
    Vec3 p = r.transformPoint(Vec3(1, 0, 0));
    NEAR(p.x, 0, 1e-6);
    NEAR(p.y, 1, 1e-6);
    Mat4 m = Mat4::translate(Vec3(3, -2, 5)) * Mat4::rotate(Vec3(1, 1, 0), 33) * Mat4::scale(2);
    bool ok = false;
    Mat4 inv = m.inverse(&ok);
    CHECK(ok);
    Vec3 q = inv.transformPoint(m.transformPoint(Vec3(0.3f, -7, 2)));
    NEAR(q.x, 0.3, 1e-4);
    NEAR(q.y, -7, 1e-4);
    NEAR(q.z, 2, 1e-4);
    Mat4 sing = Mat4::scale(Vec3(1, 0, 1));
    sing.inverse(&ok);
    CHECK(!ok);
    Box3 box;
    CHECK(box.empty());
    box.extend(Vec3(-1, 0, 2));
    box.extend(Vec3(3, 4, -2));
    CHECK(box.size() == Vec3(4, 4, 4));
    CHECK(box.center() == Vec3(1, 2, 0));
    Ray ray = {Vec3(0.2f, 0.2f, 5), Vec3(0, 0, -1)};
    float t;
    CHECK(intersect(ray, Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0), t));
    NEAR(t, 5, 1e-5);
    Ray miss = {Vec3(2, 2, 5), Vec3(0, 0, -1)};
    CHECK(!intersect(miss, Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0), t));
    CHECK(mix(color(0, 0, 0), color(200, 100, 50), 0.5f) == color(100, 50, 25));
}

// ------------------------------------------------------------- primitives --

static void testPrimitives() {
    std::vector<std::string> names = primitiveNames();
    CHECK(names.size() == 6);
    for (size_t i = 0; i < names.size(); ++i) {
        Mesh m;
        CHECK(makePrimitive(names[i], m));
        MeshStats s = analyze(m);
        if (!s.watertight || !s.consistent || !s.outward) std::printf("  %s: %s\n", names[i].c_str(), s.verdict().c_str());
        CHECK(s.watertight);
        CHECK(s.consistent);
        CHECK(s.outward);
        CHECK(s.shells == 1);
        CHECK(s.degenerate == 0);
    }
    Mesh box = makeBox(Vec3(2, 3, 4));
    MeshStats s = analyze(box);
    CHECK(s.triangles == 12 && s.vertices == 8 && s.edges == 18);
    NEAR(s.volume, 24, 1e-4);
    NEAR(s.surfaceArea, 52, 1e-4);
    CHECK(s.genus == 0);
    CHECK(s.eulerCharacteristic == 2);
    Mesh torus = makeTorus(10, 3, 48, 24);
    s = analyze(torus);
    CHECK(s.genus == 1);
    NEAR(s.volume, 2 * kPi * kPi * 10 * 9, 2 * kPi * kPi * 10 * 9 * 0.02);
    Mesh sphere = makeSphere(5, 64, 32);
    s = analyze(sphere);
    NEAR(s.volume, 4.0 / 3 * kPi * 125, 4.0 / 3 * kPi * 125 * 0.01);
    NEAR(s.centerOfMass.x, 0, 1e-3);
    NEAR(s.centerOfMass.z, 0, 1e-3);
    Mesh gear;
    makePrimitive("gear", gear);
    CHECK(analyze(gear).genus == 1);
    CHECK(!makePrimitive("teapot", gear));
}

// -------------------------------------------------------------------- I/O --

static void testRoundTrip() {
    Mesh m = makeTorus(10, 3, 24, 12);
    std::string bin = encodeStl(m, StlFormat::Binary);
    CHECK(bin.size() == 84 + 50 * m.triangleCount());
    CHECK(bin.compare(0, 5, "solid") != 0);
    Mesh back;
    std::string err;
    StlInfo info;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(bin.data()), bin.size(), back, err, LoadOptions(), &info));
    CHECK(info.format == StlFormat::Binary);
    CHECK(back.triangleCount() == m.triangleCount());
    CHECK(back.vertexCount() == m.vertexCount());  // welded back to shared vertices
    std::string asc = encodeStl(m, StlFormat::Ascii);
    Mesh back2;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(asc.data()), asc.size(), back2, err, LoadOptions(), &info));
    CHECK(info.format == StlFormat::Ascii);
    CHECK(back2.triangleCount() == m.triangleCount());
    CHECK(back2.vertexCount() == m.vertexCount());
    NEAR(analyze(back2).volume, analyze(m).volume, 1e-2);

    // Files on disk, atomically written.
    std::string p = tmpPath("rt.stl");
    CHECK(saveStl(p, m, StlFormat::Binary, err));
    Mesh disk;
    CHECK(loadStl(p, disk, err));
    CHECK(disk.triangleCount() == m.triangleCount());
    ::unlink(p.c_str());
    CHECK(!loadStl(p, disk, err));
    CHECK(!err.empty());
    CHECK(!loadStl("/", disk, err));  // a directory
}

static std::string binaryStl(const std::string& header80, unsigned count, const std::vector<float>& facets,
                             const std::vector<unsigned>& attrs = std::vector<unsigned>()) {
    std::string s = header80;
    s.resize(80, ' ');
    for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((count >> (8 * i)) & 255));
    size_t n = facets.size() / 12;
    for (size_t f = 0; f < n; ++f) {
        for (int k = 0; k < 12; ++k) {
            float v = facets[f * 12 + k];
            unsigned u;
            std::memcpy(&u, &v, 4);
            for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((u >> (8 * i)) & 255));
        }
        unsigned a = f < attrs.size() ? attrs[f] : 0;
        s.push_back(static_cast<char>(a & 255));
        s.push_back(static_cast<char>(a >> 8));
    }
    return s;
}

static void testFormats() {
    std::vector<float> one = {0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0};
    // A binary file whose header starts with "solid" (exporters do this).
    std::string b = binaryStl("solid but binary", 1, one);
    CHECK(detectStlFormat(reinterpret_cast<const unsigned char*>(b.data()), b.size()) == StlFormat::Binary);
    Mesh m;
    std::string err;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(b.data()), b.size(), m, err));
    CHECK(m.triangleCount() == 1);
    // VisCAM colours: bit 15 set, 5-5-5 RGB.
    std::vector<unsigned> attrs(1, 0x8000u | (31u << 10));  // pure red
    std::string c = binaryStl("colour", 1, one, attrs);
    StlInfo info;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(c.data()), c.size(), m, err, LoadOptions(), &info));
    CHECK(info.colored);
    CHECK(m.hasColors());
    CHECK(m.colors[0] == color(255, 0, 0));
    // Materialise: COLOR= default, bit 15 clear = BGR facet colour.
    std::string hdr = "COLOR=";
    hdr.push_back(static_cast<char>(10));
    hdr.push_back(static_cast<char>(20));
    hdr.push_back(static_cast<char>(30));
    hdr.push_back(static_cast<char>(255));
    std::vector<unsigned> mat(1, 31u);  // blue... in BGR the low bits are red
    std::string mc = binaryStl(hdr, 1, one, mat);
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(mc.data()), mc.size(), m, err, LoadOptions(), &info));
    CHECK(m.hasColors() && m.colors[0] == color(255, 0, 0));
    // Saved colours survive (VisCAM style).
    std::string again = encodeStl(m, StlFormat::Binary);
    Mesh m2;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(again.data()), again.size(), m2, err));
    CHECK(m2.hasColors() && m2.colors[0].r > 240 && m2.colors[0].g == 0);
    // Upper-case keywords and several solids in one ASCII file.
    const char* asc =
        "SOLID a\n FACET NORMAL 0 0 1\n OUTER LOOP\n VERTEX 0 0 0\n VERTEX 1 0 0\n VERTEX 0 1 0\n ENDLOOP\n ENDFACET\nENDSOLID a\n"
        "solid b\n facet normal 0 0 1\n outer loop\n vertex 0 0 1\n vertex 1 0 1\n vertex 0 1 1\n endloop\n endfacet\nendsolid b\n";
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(asc), std::strlen(asc), m, err));
    CHECK(m.triangleCount() == 2);
    CHECK(m.name == "a");
}

static void testHostileFiles() {
    Mesh m;
    std::string err;
    std::vector<float> one = {0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0};
    // A count far larger than the file: refused before allocating.
    std::string big = binaryStl("x", 0xFFFFFFFFu, one);
    CHECK(!loadStlFromMemory(reinterpret_cast<const unsigned char*>(big.data()), big.size(), m, err));
    CHECK(m.empty());
    // Too short.
    CHECK(!loadStlFromMemory(reinterpret_cast<const unsigned char*>("solid"), 5, m, err));
    CHECK(!loadStlFromMemory(reinterpret_cast<const unsigned char*>(""), 0, m, err));
    // NaN and infinite corners: skipped, counted.
    float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    std::vector<float> bad = {0, 0, 1, nan, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, inf, 0, 0, 0, 1, 0,
                              0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0};
    std::string b = binaryStl("x", 3, bad);
    StlInfo info;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(b.data()), b.size(), m, err, LoadOptions(), &info));
    CHECK(m.triangleCount() == 1);
    CHECK(info.skipped == 2);
    LoadOptions strict;
    strict.skipInvalid = false;
    CHECK(!loadStlFromMemory(reinterpret_cast<const unsigned char*>(b.data()), b.size(), m, err, strict));
    // The triangle limit.
    LoadOptions small;
    small.maxTriangles = 0;
    std::string ok1 = binaryStl("x", 1, one);
    CHECK(!loadStlFromMemory(reinterpret_cast<const unsigned char*>(ok1.data()), ok1.size(), m, err, small));
    // Degenerate facets are dropped (or kept on request).
    std::vector<float> flat = {0, 0, 1, 0, 0, 0, 1, 0, 0, 2, 0, 0};
    std::string d = binaryStl("x", 1, flat);
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(d.data()), d.size(), m, err, LoadOptions(), &info));
    CHECK(m.triangleCount() == 0 && info.degenerate == 1);
    // Broken ASCII: a quad, a missing number, garbage.
    const char* quad = "solid q\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 1 1 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid\n";
    CHECK(!loadStlFromMemory(reinterpret_cast<const unsigned char*>(quad), std::strlen(quad), m, err));
    CHECK(err.find("line") != std::string::npos);
    const char* nonum = "solid q\nfacet normal 0 0 1\nouter loop\nvertex 0 0\n";
    CHECK(!loadStlFromMemory(reinterpret_cast<const unsigned char*>(nonum), std::strlen(nonum), m, err));
    // Random bytes never crash.
    std::string noise(5000, '\0');
    unsigned seed = 12345;
    for (int round = 0; round < 200; ++round) {
        size_t n = 1 + seed % noise.size();
        for (size_t i = 0; i < n; ++i) {
            seed = seed * 1103515245u + 12345u;
            noise[i] = static_cast<char>(seed >> 16);
        }
        if (round % 3 == 0) noise.replace(0, 6, "solid ");
        loadStlFromMemory(reinterpret_cast<const unsigned char*>(noise.data()), n, m, err);
    }
    CHECK(true);
}

// --------------------------------------------------------------- analysis --

static void testAnalysis() {
    // A box with one triangle removed: a hole of 3 edges.
    Mesh box = makeBox(Vec3(1, 1, 1));
    box.triangles.pop_back();
    box.computeNormals();
    MeshStats s = analyze(box);
    CHECK(!s.watertight);
    CHECK(s.boundaryEdges == 3);
    CHECK(s.genus == -1);
    // Two boxes: two shells.
    Mesh two = makeBox(Vec3(1, 1, 1));
    Mesh other = makeBox(Vec3(1, 1, 1));
    other.translate(Vec3(5, 0, 0));
    two.append(other);
    CHECK(analyze(two).shells == 2);
    // One triangle flipped: inconsistent; orientConsistently fixes it.
    Mesh flip = makeBox(Vec3(1, 1, 1));
    std::swap(flip.triangles[3].b, flip.triangles[3].c);
    flip.computeNormals();
    CHECK(!analyze(flip).consistent);
    CHECK(orientConsistently(flip) == 1);
    s = analyze(flip);
    CHECK(s.consistent && s.outward);
    // Inside out: turned outward.
    Mesh inside = makeSphere(2, 16, 8);
    inside.flipWinding();
    CHECK(!analyze(inside).outward);
    size_t inverted = 0;
    orientConsistently(inside, &inverted);
    CHECK(inverted == 1 && analyze(inside).outward);
    // Mirroring transform keeps it outward.
    Mesh mir = makeTorus(5, 1, 16, 8);
    mir.transform(Mat4::scale(Vec3(-1, 1, 1)));
    CHECK(analyze(mir).outward);
    // Welding: a soup with corners 1e-5 apart becomes closed.
    Mesh soup = makeBox(Vec3(1, 1, 1));
    Mesh jitter;
    for (size_t i = 0; i < soup.triangleCount(); ++i) {
        Vec3 off(static_cast<float>(i) * 1e-6f, 0, 0);
        jitter.addTriangle(soup.corner(i, 0) + off, soup.corner(i, 1) + off, soup.corner(i, 2) + off);
    }
    CHECK(!analyze(jitter).watertight);
    RepairReport r = repair(jitter, 1e-4f);
    CHECK(r.welded > 0);
    CHECK(analyze(jitter).watertight);
    // Overhang: a box floating above the bed has its bottom face over air.
    Mesh fl = makeBox(Vec3(2, 2, 2));
    fl.translate(Vec3(0, 0, 0));
    s = analyze(fl);
    NEAR(s.overhangArea, 0, 1e-6);  // the bottom is the bed
    Mesh t = makeBox(Vec3(2, 2, 2));
    Mesh pillar = makeBox(Vec3(0.2f, 0.2f, 4));
    pillar.translate(Vec3(0, 0, -2));  // reaches below: the box floats on it
    t.append(pillar);
    s = analyze(t);
    CHECK(s.overhangArea > 3.9 && s.overhangArea < 4.1);
    // Corner normals: a sphere is smooth, a box keeps its corners.
    std::vector<Vec3> cn;
    cornerNormals(box, 40, cn);
    CHECK(cn.size() == box.triangleCount() * 3);
    NEAR(length(cn[0]), 1, 1e-5);
    CHECK(dot(cn[0], box.normals[0]) > 0.999f);
    // Slicing a box at mid height: four segments of the square... two per side.
    Mesh cube = makeBox(Vec3(2, 2, 2));
    std::vector<Segment> segs = sliceZ(cube, 0.1f);
    CHECK(segs.size() == 8);
    // Simplify: fewer triangles, similar size.
    Mesh sph = makeSphere(10, 200, 100);
    Mesh light = simplify(sph, 4000);
    CHECK(light.triangleCount() < sph.triangleCount() / 4);
    CHECK(light.triangleCount() > 500);
    NEAR(light.bounds().size().x, sph.bounds().size().x, 2.0);
    // EdgeList neighbours.
    EdgeList el;
    el.build(cube);
    CHECK(el.size() == 18 && el.boundaryCount() == 0);
    CHECK(el.featureEdges(cube, 30).size() == 12);
    // Mesh edits.
    Mesh e = makeBox(Vec3(2, 2, 2));
    e.translate(Vec3(10, 10, 10));
    e.placeOnBed();
    NEAR(e.bounds().min.z, 0, 1e-5);
    NEAR(e.bounds().center().x, 0, 1e-5);
    std::uint64_t rev = e.revision();
    e.scale(2);
    CHECK(e.revision() != rev);
    NEAR(e.bounds().size().x, 4, 1e-5);
    Mesh u = makeBox(Vec3(1, 1, 1));
    u.addVertex(Vec3(9, 9, 9));
    CHECK(u.removeUnusedVertices() == 1);
}

// ----------------------------------------------------------------- camera --

static void testCamera() {
    Camera c;
    c.setView(View::Front);
    Vec3 f = c.forward();
    NEAR(f.y, 1, 1e-5);  // looks along +Y
    NEAR(c.up().z, 1, 1e-5);
    c.setView(View::Top);
    NEAR(c.forward().z, -1, 1e-5);
    NEAR(length(c.up()), 1, 1e-5);
    c.setView(View::Right);
    NEAR(c.forward().x, -1, 1e-5);
    Box3 b(Vec3(-10, -5, 0), Vec3(10, 5, 8));
    c.setView(View::Iso);
    c.frame(b, 1.5f);
    // Every corner inside the view after framing.
    Mat4 vp = c.projection(1.5f) * c.view();
    for (int i = 0; i < 8; ++i) {
        Vec4 p = vp * Vec4(b.corner(i), 1);
        CHECK(p.w > 0);
        CHECK(std::fabs(p.x / p.w) <= 1 && std::fabs(p.y / p.w) <= 1);
        CHECK(p.z / p.w > -1 && p.z / p.w < 1);
    }
    c.orthographic = true;
    c.frame(b, 1.5f);
    vp = c.projection(1.5f) * c.view();
    for (int i = 0; i < 8; ++i) {
        Vec4 p = vp * Vec4(b.corner(i), 1);
        CHECK(std::fabs(p.x / p.w) <= 1 && std::fabs(p.y / p.w) <= 1);
    }
    // The centre ray hits the target.
    Ray r = c.ray(0, 0, 1.5f);
    Vec3 toT = c.target - r.origin;
    NEAR(length(cross(toT, r.direction)), 0, 1e-3);
    float d0 = c.distance;
    c.zoom(0.5f);
    NEAR(c.distance, d0 * 0.5f, 1e-4);
    c.orbit(0, 500);
    CHECK(c.pitch <= 90);
}

// --------------------------------------------------------------- renderer --

static int countModel(const Framebuffer& fb) {
    int n = 0;
    for (int y = 0; y < fb.height(); ++y)
        for (int x = 0; x < fb.width(); ++x)
            if (fb.triangle(x, y) != Framebuffer::kNoTriangle) ++n;
    return n;
}

static void testRender() {
    Mesh m = makeSphere(10, 32, 16);
    Framebuffer fb(160, 120);
    Camera cam;
    cam.setView(View::Front);
    cam.frame(m.bounds(), fb.aspect());
    Renderer r;
    RenderOptions o;
    o.showGrid = false;
    r.render(m, cam, o, fb);
    int covered = countModel(fb);
    CHECK(covered > 1000);
    CHECK(fb.triangle(80, 60) != Framebuffer::kNoTriangle);
    CHECK(fb.triangle(0, 0) == Framebuffer::kNoTriangle);
    CHECK(fb.depth(80, 60) < 1);
    // The centre pixel is lit (not the background).
    Color c = fb.at(80, 60);
    CHECK(c.r + c.g + c.b > 150);
    // Picking the centre: on the front of the sphere.
    PickResult hit;
    CHECK(r.pick(m, fb, 80, 60, hit));
    NEAR(hit.position.y, -10, 0.8);
    CHECK(hit.normal.y < -0.8f);
    // project() puts the target near the centre.
    float px, py;
    CHECK(r.project(Vec3(0, 0, 0), px, py));
    NEAR(px, 80, 2);
    NEAR(py, 60, 2);
    // Cull back faces: the same picture for a closed mesh.
    RenderOptions cull = o;
    cull.cullBackFaces = true;
    Framebuffer fb2(160, 120);
    r.render(m, cam, cull, fb2);
    CHECK(countModel(fb2) == covered);
    // A cut at the middle across X hides about half.
    RenderOptions cut = o;
    cut.clip = true;
    cut.clipAxis = 0;
    cut.clipPosition = 0.5f;
    Framebuffer fb3(160, 120);
    r.render(m, cam, cut, fb3);
    int half = countModel(fb3);
    CHECK(half > covered * 0.4 && half < covered * 0.6);
    // Threads give the same picture as one thread.
    RenderOptions one = o, many = o;
    one.threads = 1;
    many.threads = 7;
    Framebuffer a(200, 150), b(200, 150);
    Mesh g = makeTorus(10, 3);
    Camera gc;
    gc.frame(g.bounds(), a.aspect());
    Renderer r1, r2;
    one.showGrid = many.showGrid = true;
    one.showEdges = many.showEdges = true;
    r1.render(g, gc, one, a);
    r2.render(g, gc, many, b);
    CHECK(a.colors() == b.colors());
    CHECK(r2.stats().threads == 7);
    // The wireframe overlay: same on any thread count, changes the picture
    // in every mode, and draws nothing new where it is off.
    {
        RenderOptions w1 = one, w7 = many;
        w1.showWireframe = w7.showWireframe = true;
        Framebuffer wa(200, 150), wb(200, 150);
        r1.render(g, gc, w1, wa);
        r2.render(g, gc, w7, wb);
        CHECK(wa.colors() == wb.colors());
        CHECK(wa.colors() != a.colors());
        for (int mode = 0; mode < 7; ++mode) {
            RenderOptions off = o, on = o;
            off.mode = on.mode = static_cast<RenderMode>(mode);
            on.showWireframe = true;
            Framebuffer f0(120, 90), f1(120, 90);
            r1.render(g, gc, off, f0);
            r1.render(g, gc, on, f1);
            bool wiredMode = mode == static_cast<int>(RenderMode::Wireframe) || mode == static_cast<int>(RenderMode::ShadedWire);
            CHECK((f0.colors() == f1.colors()) == wiredMode);
        }
        RenderOptions faint = w1, strong = w1;
        faint.wireOpacity = 0.1f;
        strong.wireOpacity = 1.0f;
        Framebuffer f2(200, 150), f3(200, 150);
        r1.render(g, gc, faint, f2);
        r1.render(g, gc, strong, f3);
        CHECK(f2.colors() != f3.colors());
    }
    // Every mode, colour mode, colormap and light renders something.
    for (int mode = 0; mode < 7; ++mode)
        for (int cm = 0; cm < 8; ++cm) {
            RenderOptions x = o;
            x.mode = static_cast<RenderMode>(mode);
            x.colorMode = static_cast<ColorMode>(cm);
            x.colormap = static_cast<Colormap>(cm % 6);
            x.lights = static_cast<LightRig>(cm % 4);
            x.showBounds = x.showAxes = (cm & 1) != 0;
            Framebuffer f(64, 48);
            r.render(g, gc, x, f);
            int changed = 0;
            Color bg = f.at(0, 0);
            for (int i = 0; i < 64 * 48; ++i)
                if (f.colors()[i] != bg) ++changed;
            if (changed < 40) std::printf("  mode %d colour %d: %d pixels\n", mode, cm, changed);
            CHECK(changed >= 40);
        }
    // Names round-trip.
    for (int i = 0; i < 7; ++i) {
        RenderMode rm;
        CHECK(parseRenderMode(renderModeName(static_cast<RenderMode>(i)), rm) && static_cast<int>(rm) == i);
    }
    for (int i = 0; i < 8; ++i) {
        ColorMode cm;
        CHECK(parseColorMode(colorModeName(static_cast<ColorMode>(i)), cm) && static_cast<int>(cm) == i);
    }
    Material mat;
    CHECK(findMaterial("gold", mat) && mat.metal);
    CHECK(!findMaterial("unobtainium", mat) && mat.name == "clay");
    CHECK(materials().size() >= 12);
    // Edge cases: empty mesh, zero-size framebuffer, camera inside the model.
    Mesh empty;
    Framebuffer ef(32, 32);
    r.render(empty, cam, o, ef);
    CHECK(countModel(ef) == 0);
    Framebuffer zero(0, 0);
    r.render(m, cam, o, zero);
    Camera inside = cam;
    inside.distance = 1;  // the eye is inside the sphere: near-plane clipping
    Framebuffer inf(80, 60);
    r.render(m, inside, o, inf);
    CHECK(true);
    // PPM and supersampling.
    std::string ppm = fb.ppm();
    CHECK(ppm.compare(0, 2, "P6") == 0);
    CHECK(ppm.size() == std::string("P6\n160 120\n255\n").size() + 160 * 120 * 3);
    Framebuffer small = fb.downsampled(2);
    CHECK(small.width() == 80 && small.height() == 60);
    CHECK(colormap(Colormap::Gray, 1) == color(255, 255, 255));
    CHECK(colormap(Colormap::Gray, 0) == color(0, 0, 0));
    // File colours show.
    Mesh colored = makeBox(Vec3(10, 10, 10));
    colored.colors.assign(colored.triangleCount(), color(255, 0, 0));
    RenderOptions fc = o;
    fc.colorMode = ColorMode::FileColors;
    fc.ambientOcclusion = false;
    fc.outline = false;
    Camera cc;
    cc.setView(View::Front);
    cc.frame(colored.bounds(), 1);
    Framebuffer cf(50, 50);
    r.render(colored, cc, fc, cf);
    Color mid = cf.at(25, 25);
    CHECK(mid.r > 2 * mid.g && mid.r > 2 * mid.b);
}

// ------------------------------------------------------ print orientation --

static void testOrient() {
    // rotationToBed sends `down` to -Z, also for straight up and down.
    const Vec3 dirs[] = {Vec3(0, 0, -1), Vec3(0, 0, 1), Vec3(1, 0, 0), Vec3(0.3f, -0.8f, 0.52f), Vec3(-0.0001f, 0, 1)};
    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; ++i) {
        Vec3 r = rotationToBed(dirs[i]).transformDirection(normalize(dirs[i]));
        NEAR(r.z, -1, 1e-4);
        Vec3 x = rotationToBed(dirs[i]).transformDirection(Vec3(1, 0, 0));
        NEAR(length(x), 1, 1e-4);  // a rotation, no scaling
    }
    // A cone turned any way goes back onto its base: no support, the base
    // on the bed, its height upright.
    Mesh cone = makeCone(20, 40);
    float base = 3.14159265f * 20 * 20;
    cone.transform(Mat4::rotate(Vec3(1, 2, 0.5f), 117));
    std::vector<PrintOrientation> c = findPrintOrientations(cone);
    CHECK(!c.empty());
    if (!c.empty()) {
        CHECK(c[0].overhangArea < 1e-6);
        CHECK(c[0].contactArea > base * 0.95);
        NEAR(c[0].height, 40, 0.05);
        Mesh m = cone;
        orientForPrint(m, c[0]);
        NEAR(m.bounds().min.z, 0, 1e-4);
        NEAR(m.bounds().size().z, 40, 0.05);
        MeshStats s = analyze(m);
        CHECK(s.overhangArea < 1e-3);
    }
    // Choices are best first and at least minSeparation apart.
    OrientOptions oo;
    for (size_t i = 0; i + 1 < c.size(); ++i) CHECK(c[i].score <= c[i + 1].score);
    for (size_t i = 0; i < c.size(); ++i)
        for (size_t k = i + 1; k < c.size(); ++k) CHECK(dot(c[i].down, c[k].down) < std::cos(radians(oo.minSeparation)) + 1e-4);
    CHECK(static_cast<int>(c.size()) <= oo.results);
    // A cylinder stands on a cap; a box lies on its largest face.
    Mesh cyl = makeCylinder(15, 40);
    cyl.transform(Mat4::rotateX(90));
    std::vector<PrintOrientation> y = findPrintOrientations(cyl);
    CHECK(!y.empty() && std::fabs(y[0].height - 40) < 0.05 && y[0].overhangArea < 1e-6);
    Mesh box = makeBox(Vec3(30, 40, 20));
    box.transform(Mat4::rotateY(90));
    std::vector<PrintOrientation> b = findPrintOrientations(box);
    CHECK(!b.empty() && std::fabs(b[0].height - 20) < 1e-3 && std::fabs(b[0].contactArea - 1200) < 1);
    // The score of the chosen pose agrees with the analysis of the turned mesh.
    Mesh torus = makeTorus(20, 7);
    torus.transform(Mat4::rotate(Vec3(1, 0, 0), 70));
    std::vector<PrintOrientation> t = findPrintOrientations(torus);
    CHECK(!t.empty());
    if (!t.empty()) {
        Mesh m = torus;
        orientForPrint(m, t[0]);
        MeshStats s = analyze(m);
        NEAR(s.overhangArea / s.surfaceArea, t[0].overhangShare, 0.01);
        NEAR(s.size.z, t[0].height, 1e-3);
        NEAR(s.size.z, 14, 0.1);  // lying flat
        PrintOrientation again = evaluatePrintOrientation(m, Vec3(0, 0, -1));
        NEAR(again.overhangShare, t[0].overhangShare, 0.01);
        NEAR(again.height, t[0].height, 1e-3);
    }
    // Same answer on one thread and many; nothing for an empty mesh.
    OrientOptions one, many;
    one.threads = 1;
    many.threads = 7;
    std::vector<PrintOrientation> a1 = findPrintOrientations(torus, one), a7 = findPrintOrientations(torus, many);
    CHECK(a1.size() == a7.size());
    for (size_t i = 0; i < a1.size() && i < a7.size(); ++i) CHECK(a1[i].score == a7[i].score);
    CHECK(findPrintOrientations(Mesh()).empty());
    // Over 200 000 triangles: sampled first, still the right answer.
    Mesh big = makeCylinder(15, 40, 120000);
    big.transform(Mat4::rotateY(90));
    CHECK(big.triangleCount() > 200000);
    std::vector<PrintOrientation> g = findPrintOrientations(big);
    CHECK(!g.empty() && std::fabs(g[0].height - 40) < 0.1 && g[0].overhangArea < 1e-3);
}

// ------------------------------------------------- groups, objects, layers --

static void testGroupsAndLayers() {
    // A multi-solid ASCII file: each solid a group, names kept.
    const char* two =
        "solid first\n"
        " facet normal 0 0 1\n  outer loop\n   vertex 0 0 0\n   vertex 1 0 0\n   vertex 0 1 0\n  endloop\n endfacet\n"
        "endsolid first\n"
        "solid second part\n"
        " facet normal 0 0 1\n  outer loop\n   vertex 5 0 0\n   vertex 6 0 0\n   vertex 5 1 0\n  endloop\n endfacet\n"
        " facet normal 0 0 1\n  outer loop\n   vertex 6 0 0\n   vertex 6 1 0\n   vertex 5 1 0\n  endloop\n endfacet\n"
        "endsolid second part\n"
        "solid empty\nendsolid empty\n";
    Mesh m;
    std::string err;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(two), std::strlen(two), m, err));
    CHECK(m.hasGroups() && m.groupCount() == 2);  // the empty solid is dropped
    CHECK(m.groupNames.size() == 2 && m.groupNames[0] == "first" && m.groupNames[1] == "second part");
    CHECK(m.groupOf.size() == 3 && m.groupOf[0] == 0 && m.groupOf[1] == 1 && m.groupOf[2] == 1);
    // ASCII keeps them (one solid each); binary has no groups.
    std::string text = encodeStl(m, StlFormat::Ascii);
    Mesh back;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(text.data()), text.size(), back, err));
    CHECK(back.hasGroups() && back.groupNames.size() == 2 && back.groupNames[1] == "second_part");
    CHECK(back.groupOf == m.groupOf);
    std::string bin = encodeStl(m, StlFormat::Binary);
    Mesh flat;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(bin.data()), bin.size(), flat, err));
    CHECK(!flat.hasGroups() && flat.groupCount() == 1);
    // A single solid is no grouping.
    Mesh one;
    std::string box = encodeStl(makeBox(Vec3(1, 1, 1)), StlFormat::Ascii);
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(box.data()), box.size(), one, err));
    CHECK(!one.hasGroups() && one.groupOf.empty());
    // append(asGroup), and edits keep groupOf in step.
    Mesh a = makeBox(Vec3(1, 1, 1)), b = makeSphere(1, 12, 6);
    a.name = "box";
    b.name = "ball";
    a.append(b, true);
    CHECK(a.hasGroups() && a.groupNames.size() == 2 && a.groupNames[0] == "box" && a.groupNames[1] == "ball");
    CHECK(a.groupOf.size() == a.triangleCount() && a.groupOf.front() == 0 && a.groupOf.back() == 1);
    Mesh c = a;
    c.addTriangle(Vec3(9, 9, 9), Vec3(9, 9, 9), Vec3(9, 9, 9));  // degenerate, in the last group
    CHECK(c.groupOf.size() == c.triangleCount());
    c.removeDegenerate();
    CHECK(c.groupOf.size() == c.triangleCount() && c.groupOf == a.groupOf);
    Mesh plain = makeBox(Vec3(1, 1, 1));
    plain.append(makeBox(Vec3(1, 1, 1)));
    CHECK(!plain.hasGroups());
    // The sample assembly: six objects in two groups.
    Mesh as;
    CHECK(makePrimitive("assembly", as));
    MeshStats s = analyze(as);
    CHECK(s.shells == 6 && s.watertight);
    CHECK(as.hasGroups() && as.groupNames[0] == "drivetrain" && as.groupNames[1] == "blocks");
    NEAR(as.bounds().min.z, 0, 1e-4);
    // Layers.
    Box3 bb(Vec3(0, 0, 0), Vec3(1, 1, 10));
    LayerInfo li = layerAt(bb, 0.2f, 1);
    CHECK(li.count == 50 && li.index == 1);
    NEAR(li.top, 0.2, 1e-5);
    NEAR(li.bottom, 0, 1e-5);
    li = layerAt(bb, 0.2f, 0);
    CHECK(li.index == 50);
    NEAR(li.top, 10, 1e-5);
    li = layerAt(bb, 0.3f, 999);
    CHECK(li.count == 34 && li.index == 34);
    NEAR(li.top, 10, 1e-5);
    li = layerAt(bb, 0, 3);  // a bad height falls back to 0.2
    CHECK(li.count == 50);
    // Objects: parts apart even when they touch at a corner, split by groups, largest first.
    {
        Mesh two = makeBox(Vec3(1, 1, 1));
        two.translate(Vec3(0.5f, 0.5f, 0.5f));
        Mesh b2 = makeBox(Vec3(2, 2, 2));
        b2.translate(Vec3(2, 2, 2));  // its corner (1, 1, 1) is the first box's
        two.append(b2);
        two.weld(1e-5f);
        MeshStats ts = analyze(two);
        CHECK(ts.shells == 1);   // joined at the shared vertex
        CHECK(ts.objects == 2);  // but two objects
        EdgeList el;
        el.build(two);
        std::vector<std::uint32_t> ob;
        CHECK(labelObjects(two, el, ob) == 2 && ob.size() == two.triangleCount());
        CHECK(ob[0] != ob.back());
        // A group boundary always splits, even across shared edges.
        Mesh one = makeBox(Vec3(1, 1, 1));
        one.groupNames.push_back("left");
        one.groupNames.push_back("right");
        one.groupOf.assign(one.triangleCount(), 0);
        for (size_t i = 0; i < 4; ++i) one.groupOf[i] = 1;
        EdgeList e1;
        e1.build(one);
        size_t nObj = labelObjects(one, e1, ob);
        CHECK(nObj >= 2);
        bool sameGroup = true;  // no object spans two groups
        std::vector<int> groupOfObject(nObj, -1);
        for (size_t i = 0; i < ob.size(); ++i) {
            int& g = groupOfObject[ob[i]];
            if (g >= 0 && g != static_cast<int>(one.groupOf[i])) sameGroup = false;
            g = static_cast<int>(one.groupOf[i]);
        }
        CHECK(sameGroup);
        std::vector<size_t> cnt(nObj, 0);  // largest first
        for (size_t i = 0; i < ob.size(); ++i) ++cnt[ob[i]];
        for (size_t k = 1; k < nObj; ++k) CHECK(cnt[k - 1] >= cnt[k]);
        // analyze keeps them with the mesh; copies, cleanup and the proxy keep them, append drops them.
        Mesh asm2;
        makePrimitive("assembly", asm2);
        MeshStats as2 = analyze(asm2, AnalyzeOptions(), &asm2.objectOf);
        CHECK(as2.objects == 6 && as2.smallObjects == 0 && asm2.hasObjects());
        Mesh cp = asm2;
        CHECK(cp.objectOf == asm2.objectOf);
        cp.addTriangle(Vec3(9, 9, 9), Vec3(9, 9, 9), Vec3(9, 9, 9));
        CHECK(!cp.hasObjects());  // one more triangle: not known
        Mesh px = simplify(asm2, asm2.triangleCount() / 3);
        CHECK(px.hasObjects() && px.hasGroups() && px.triangleCount() < asm2.triangleCount());
        std::uint32_t mx = 0;
        for (size_t i = 0; i < px.objectOf.size(); ++i) mx = std::max(mx, px.objectOf[i]);
        CHECK(mx <= 5);
        Mesh ap = asm2;
        ap.append(makeBox(Vec3(1, 1, 1)));
        CHECK(!ap.hasObjects());
        // Tiny objects are counted apart.
        Mesh chip = makeSphere(10, 64, 32);
        chip.append(makeBox(Vec3(0.1f, 0.1f, 0.1f)));
        MeshStats cs = analyze(chip);
        CHECK(cs.objects == 2 && cs.smallObjects == 1);
        // Object colours: painted per object with showObjects (Material mode), and from mesh.objectOf.
        Framebuffer o0(200, 140), o1(200, 140), o2(200, 140);
        Camera oc;
        oc.setView(View::Iso);
        oc.frame(asm2.bounds(), o0.aspect());
        RenderOptions oo;
        oo.showGrid = oo.showShadow = false;
        oo.showObjects = true;
        oo.colorObjects = false;
        Renderer orr;
        orr.render(asm2, oc, oo, o0);
        oo.colorObjects = true;
        orr.render(asm2, oc, oo, o1);
        CHECK(o0.colors() != o1.colors());
        Mesh relabel = asm2;
        for (size_t i = 0; i < relabel.objectOf.size(); ++i) relabel.objectOf[i] = (relabel.objectOf[i] + 1) % 6;
        Renderer orr2;
        orr2.render(relabel, oc, oo, o2);
        CHECK(o2.colors() != o1.colors());  // the stored objects are used
    }
    // Cross-section areas per layer.
    {
        Mesh bx = makeBox(Vec3(10, 20, 5));
        bx.placeOnBed();
        std::vector<float> la = layerAreas(bx, 1);
        CHECK(la.size() == 5);
        NEAR(la[0], 200, 0.01);
        NEAR(la[4], 200, 0.01);
        Mesh cy = makeCylinder(5, 10, 128);
        cy.placeOnBed();
        la = layerAreas(cy, 0.5f);
        CHECK(la.size() == 20);
        NEAR(la[7], 3.14159 * 25, 0.2);
        CHECK(layerAreas(Mesh(), 0.2f).size() == 1);
    }
    // One layer from above: area, overhang (a slab wider than the post under it), empty.
    {
        Mesh post = makeBox(Vec3(10, 10, 10));
        post.translate(Vec3(0, 0, 5));
        Mesh slab = makeBox(Vec3(30, 10, 2));
        slab.translate(Vec3(0, 0, 11));
        post.append(slab);
        Framebuffer lf(300, 200);
        LayerPicture lp = renderLayer(post, 5, 0.2f, lf);
        NEAR(lp.area, 100, 6);
        NEAR(lp.overhangArea, 0, 0.5);
        lp = renderLayer(post, 10.2f, 0.2f, lf);  // the slab's first layer, over the post
        NEAR(lp.area, 300, 15);
        NEAR(lp.overhangArea, 200, 12);
        lp = renderLayer(post, 11.6f, 0.2f, lf);  // higher up the slab: on itself
        NEAR(lp.overhangArea, 0, 0.5);
        lp = renderLayer(post, 0.2f, 0.2f, lf);  // the first layer is on the bed
        NEAR(lp.overhangArea, 0, 0.5);
        CHECK(lp.gridStep > 0);
        LayerStyle ls;
        Framebuffer ef(40, 30);
        Mesh none;
        lp = renderLayer(none, 1, 0.2f, ef, ls);
        CHECK(lp.area == 0 && ef.at(5, 5) == ls.background);
    }
    // Rendering: lower layers show less model; the last layer, all of it;
    // object boxes add lines; same picture on 1 and 7 threads.
    Framebuffer f0(240, 160), f1(240, 160), f2(240, 160);
    Camera cam;
    cam.setView(View::Iso);
    cam.frame(as.bounds(), f0.aspect());
    Renderer r;
    RenderOptions o;
    o.showGrid = o.showShadow = false;
    r.render(as, cam, o, f0);
    RenderOptions low = o;
    low.layerPreview = true;
    low.layerHeight = 0.2f;
    low.layerZ = as.bounds().min.z + 5;
    r.render(as, cam, low, f1);
    CHECK(countModel(f1) < countModel(f0) * 0.8);
    RenderOptions top = low;
    top.layerZ = as.bounds().max.z;
    r.render(as, cam, top, f2);
    CHECK(std::abs(countModel(f2) - countModel(f0)) <= countModel(f0) / 100 + 2);
    RenderOptions boxes = o;
    boxes.showObjects = true;
    Framebuffer f3(240, 160);
    r.render(as, cam, boxes, f3);
    CHECK(f3.colors() != f0.colors());
    RenderOptions t1 = low, t7 = low;
    t1.showObjects = t7.showObjects = true;
    t1.threads = 1;
    t7.threads = 7;
    Framebuffer g1(240, 160), g7(240, 160);
    Renderer ra, rb;
    ra.render(as, cam, t1, g1);
    rb.render(as, cam, t7, g7);
    CHECK(g1.colors() == g7.colors());
    // A single object with no groups: boxes still draw (one).
    Framebuffer f4(240, 160), f5(240, 160);
    Mesh single = makeTorus(10, 3);
    Camera c2;
    c2.frame(single.bounds(), f4.aspect());
    r.render(single, c2, o, f4);
    r.render(single, c2, boxes, f5);
    CHECK(f4.colors() != f5.colors());
}

// ---------------------------------------------------------------- supports --

static Mesh tShape() {  // a 10 x 10 post 10 high under a 30 x 10 slab 2 thick
    Mesh post = makeBox(Vec3(10, 10, 10));
    post.translate(Vec3(0, 0, 5));
    Mesh slab = makeBox(Vec3(30, 10, 2));
    slab.translate(Vec3(0, 0, 11));
    post.append(slab);
    return post;
}

static void testSupports() {
    SupportType t;
    CHECK(parseSupportType("tree", t) && t == SupportType::Tree && parseSupportType("resin", t) && !parseSupportType("x", t));
    CHECK(std::string(supportTypeName(SupportType::Resin)) == "resin");
    // Normal: pillars under the slab's two wings, a gap under the model.
    Mesh m = tShape();
    SupportOptions o;
    SupportResult r = generateSupports(m, o);
    CHECK(r.points > 10 && r.pillars == r.points && r.onModel == 0 && r.branches == 0);
    NEAR(r.lift.z, 0, 1e-5);
    CHECK(!r.supports.empty() && r.volume > 0);
    Box3 sb = r.supports.bounds();
    NEAR(sb.min.z, 0, 1e-4);
    CHECK(sb.max.z <= 10 - o.gap + 1e-3);  // under the slab, by the gap
    CHECK(sb.min.x < -5 && sb.max.x > 5);  // both wings
    MeshStats ss = analyze(r.supports);
    CHECK(ss.boundaryEdges == 0);  // closed pieces
    // No pillars under the post (nothing overhangs there).
    bool underPost = false;
    for (size_t v = 0; v < r.supports.vertexCount(); ++v) {
        const Vec3& p = r.supports.vertices[v];
        if (std::fabs(p.x) < 4 && std::fabs(p.y) < 4 && p.z > 1) underPost = true;
    }
    CHECK(!underPost);
    // withSupports: model + a "supports" group, the model's position kept.
    Mesh ws = withSupports(m, r);
    CHECK(ws.hasGroups() && ws.groupNames.back() == "supports");
    CHECK(ws.triangleCount() == m.triangleCount() + r.supports.triangleCount());
    std::string txt = encodeStl(ws, StlFormat::Ascii);
    Mesh back;
    std::string err;
    CHECK(loadStlFromMemory(reinterpret_cast<const unsigned char*>(txt.data()), txt.size(), back, err));
    CHECK(back.hasGroups() && back.groupNames.back() == "supports");
    // A steeper angle needs fewer points; a wider spacing too.
    SupportOptions wide = o;
    wide.spacing = 6;
    CHECK(generateSupports(m, wide).points < r.points);
    // Resin: lifted onto a raft, tips touching, braces between pillars.
    SupportOptions ro = SupportOptions::preset(SupportType::Resin);
    CHECK(ro.raft && ro.gap == 0 && ro.elevation > 0 && ro.braces);
    Mesh blk = makeBox(Vec3(20, 20, 5));
    blk.placeOnBed();
    SupportResult rr = generateSupports(blk, ro);
    NEAR(rr.lift.z, ro.raftThickness + ro.elevation, 1e-4);
    CHECK(rr.points >= 64 && rr.braces > 0 && rr.contactArea > 0);
    Mesh wr = withSupports(blk, rr);
    NEAR(wr.bounds().min.z, 0, 1e-4);  // the raft on the bed
    float modelBottom = 1e30f;
    for (size_t i = 0; i < wr.triangleCount(); ++i)
        if (wr.groupOf[i] == 0)
            for (int k = 0; k < 3; ++k) modelBottom = std::min(modelBottom, wr.corner(i, k).z);
    NEAR(modelBottom, ro.raftThickness + ro.elevation, 1e-3);
    Box3 rb = rr.supports.bounds();
    CHECK(rb.max.z <= modelBottom + 1e-3 && rb.min.x < -10 && rb.max.x > 10);  // tips reach the model, raft past it
    // Plate only: a slab floating over a wide base gets nothing (its pillars would stand on the base).
    Mesh fl = makeBox(Vec3(40, 40, 2));
    fl.translate(Vec3(0, 0, 1));
    Mesh top = makeBox(Vec3(10, 10, 1));
    top.translate(Vec3(0, 0, 10.5f));
    fl.append(top);
    SupportOptions po;
    SupportResult rp = generateSupports(fl, po);
    CHECK(rp.points > 0 && rp.onModel == rp.pillars);
    po.buildPlateOnly = true;
    rp = generateSupports(fl, po);
    CHECK(rp.points == 0 && rp.skipped > 0 && rp.supports.empty());
    // Tree: branches join into fewer trunks (a wide slab on a thin post).
    Mesh big = makeBox(Vec3(2, 2, 20));
    big.translate(Vec3(0, 0, 10));
    Mesh bigTop = makeBox(Vec3(30, 30, 2));
    bigTop.translate(Vec3(0, 0, 21));
    big.append(bigTop);
    SupportResult rt = generateSupports(big, SupportOptions::preset(SupportType::Tree));
    CHECK(rt.branches > 0 && rt.pillars < rt.points);
    // The point cap: the spacing grows.
    SupportOptions cap = o;
    cap.spacing = 0.3f;
    cap.maxPoints = 100;
    SupportResult rc = generateSupports(big, cap);
    CHECK(rc.points <= 100 && rc.spacing > 0.3f);
    // Islands: a cone hanging tip down in the air under the slab's wing
    // gets a point at its tip, which the grid alone misses.
    Mesh cone = makeCone(6, 4, 32);
    cone.rotate(Vec3(1, 0, 0), 180);
    Box3 cb = cone.bounds();
    cone.translate(Vec3(10.37f - (cb.min.x + cb.max.x) * 0.5f, 0.21f - (cb.min.y + cb.max.y) * 0.5f, 4 - cb.min.z));
    cone.append(tShape());
    SupportOptions io;
    io.overhangDegrees = 5;  // only faces looking straight down: none here, the tip is an island
    SupportResult ri = generateSupports(cone, io);
    CHECK(ri.points >= 1);
    io.islands = false;
    CHECK(generateSupports(cone, io).points < ri.points);
    // Nothing to do.
    CHECK(generateSupports(Mesh(), o).supports.empty());
    Mesh flatBox = makeBox(Vec3(5, 5, 5));
    flatBox.placeOnBed();
    CHECK(generateSupports(flatBox, o).points == 0);  // its bottom rests on the bed
}

// ------------------------------------------------------------ real models --

static void testModels(const char* dir) {
    DIR* d = ::opendir(dir);
    if (!d) {
        std::printf("  (no models in %s)\n", dir);
        return;
    }
    while (struct dirent* e = ::readdir(d)) {
        std::string n = e->d_name;
        if (n.size() < 4 || (n.substr(n.size() - 4) != ".stl" && n.substr(n.size() - 4) != ".STL")) continue;
        std::string p = std::string(dir) + "/" + n;
        Mesh m;
        std::string err;
        StlInfo info;
        bool ok = loadStl(p, m, err, LoadOptions(), &info);
        CHECK(ok);
        if (!ok) {
            std::printf("  %s: %s\n", n.c_str(), err.c_str());
            continue;
        }
        MeshStats s = analyze(m);
        CHECK(s.triangles > 0);
        CHECK(s.surfaceArea > 0);
        Framebuffer fb(320, 200);
        Camera cam;
        cam.frame(m.bounds(), fb.aspect());
        Renderer r;
        RenderOptions o;
        r.render(m, cam, o, fb);
        CHECK(countModel(fb) > 1000);
        std::vector<PrintOrientation> po = findPrintOrientations(m);
        CHECK(!po.empty() && po[0].score <= evaluatePrintOrientation(m, Vec3(0, 0, -1)).score + 1e-9);
        std::printf("  %-60s %9zu triangles  %-28s render %.0f ms\n", n.c_str(), s.triangles, s.verdict().c_str(),
                    r.stats().milliseconds);
    }
    ::closedir(d);
}

int main() {
    testMath();
    testPrimitives();
    testRoundTrip();
    testFormats();
    testHostileFiles();
    testAnalysis();
    testCamera();
    testRender();
    testOrient();
    testGroupsAndLayers();
    testSupports();
    if (const char* dir = std::getenv("STLX_MODELS")) testModels(dir);
    std::printf("test-core: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

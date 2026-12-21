// ============================================================================
//  STLx - tests of the Graphicx adapter and the stlview interface, offscreen
//  (Graphicx's TestScreen: fixed size, fixed clock, no terminal).
//  SPDX-License-Identifier: MIT
// ============================================================================
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include <graphicx/testing.h>

#include "../app/browser.h"
#include "../app/viewer.h"

static int g_checks = 0, g_failed = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++g_checks;                                                     \
        if (!(cond)) {                                                  \
            ++g_failed;                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

using namespace gfx::ui;

static std::string tmpDir() {
    const char* t = std::getenv("TMPDIR");
    std::string d = t && *t ? t : "/tmp";
    if (d[d.size() - 1] != '/') d += "/";
    d += "stlx-view-" + std::to_string(static_cast<long long>(getpid()));
    ::mkdir(d.c_str(), 0755);
    return d;
}

// ---------------------------------------------------------------- adapter --

static void testAdapter() {
    stlx::Mesh m;
    stlx::makePrimitive("torus", m);
    stlx::RenderOptions o;
    std::string text = stlx::printMesh(m, 40, 12, o, PixelMode::HalfBlocks);
    CHECK(!text.empty());
    int lines = 0;
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] == '\n') ++lines;
    CHECK(lines == 12);
    CHECK(text.find("\xE2\x96\x80") != std::string::npos);  // ▀ half blocks
    std::string br = stlx::printMesh(m, 40, 12, o, PixelMode::Braille, stlx::View::Top, 0, gfx::ColorMode::Palette256);
    CHECK(br.find("38;5;") != std::string::npos && br.find("38;2;") == std::string::npos);
    int a, d;
    float pa;
    stlx::cellPixels(PixelMode::HalfBlocks, a, d, pa);
    CHECK(a == 1 && d == 2 && pa == 1.0f);
    stlx::cellPixels(PixelMode::Quadrants, a, d, pa);
    CHECK(a == 2 && d == 2 && pa == 0.5f);
    stlx::cellPixels(PixelMode::Braille, a, d, pa);
    CHECK(a == 2 && d == 4 && pa == 1.0f);
    PixelMode pm;
    CHECK(stlx::parsePixelMode("braille", pm) && pm == PixelMode::Braille);
    CHECK(!stlx::parsePixelMode("voxels", pm));

    // A MeshView in an App on its own.
    App app(gfx::theme("blue"));
    stlx::MeshView view;
    view.setMesh(&m);
    app.setLayout(column().add(view, flex()));
    TestScreen screen(app, 80, 24);
    screen.frame();
    CHECK(view.stats().drawn > 0);
    // Picking the middle of the view finds the torus... the hole is in the
    // middle from the iso view: search near it.
    stlx::PickResult hit;
    bool found = false;
    for (int x = 10; x < 70 && !found; ++x) found = view.pickCell(x, 12, hit);
    CHECK(found);
    // Mouse: a drag orbits, the wheel zooms, nothing re-renders when idle.
    float yaw = view.camera.yaw, dist = view.camera.distance;
    screen.drag(40, 12, 50, 12);
    CHECK(view.camera.yaw != yaw);
    screen.wheel(40, 12, true);
    CHECK(view.camera.distance < dist);
    screen.advance(1.0);  // the fast preview ends: one full-quality render
    double ms = view.stats().milliseconds;
    (void)ms;
    // Keys while focused.
    app.focus(view);
    float pitch = view.camera.pitch;
    screen.key(gfx::terminal::KeyUp);
    CHECK(view.camera.pitch > pitch);
    // An offscreen picture of any size.
    gfx::Image img = view.renderImage(200, 120, 2);
    CHECK(img.width() == 200 && img.height() == 120);
    // Measuring with two clicks.
    view.measuring = true;
    int got = 0;
    view.onMeasure = [&](const stlx::MeshView::Measure& me) {
        if (me.hasB) got = 2;
        else if (me.hasA && got == 0) got = 1;
    };
    screen.advance(1.0);
    int hx = -1, hy = -1, h2x = -1, h2y = -1;
    for (int y = 4; y < 20 && h2x < 0; ++y)
        for (int x = 5; x < 75; ++x)
            if (view.pickCell(x, y, hit)) {
                if (hx < 0) {
                    hx = x;
                    hy = y;
                } else if (std::abs(x - hx) > 10) {
                    h2x = x;
                    h2y = y;
                    break;
                }
            }
    CHECK(hx >= 0 && h2x >= 0);
    screen.click(hx, hy);
    screen.advance(1.0);  // not a double click
    screen.click(h2x, h2y);
    CHECK(got == 2);
    CHECK(view.measurement().distance() > 0);
}

// ---------------------------------------------------------------- browser --

static void testBrowser(const std::string& dir) {
    std::string sub = dir + "/parts/small";
    ::mkdir((dir + "/parts").c_str(), 0755);
    ::mkdir(sub.c_str(), 0755);
    ::mkdir((dir + "/empty").c_str(), 0755);
    ::mkdir((dir + "/.hidden").c_str(), 0755);
    stlx::Mesh m;
    std::string err;
    stlx::makePrimitive("box", m);
    CHECK(stlx::saveStl(dir + "/a.stl", m, stlx::StlFormat::Binary, err));
    stlx::makePrimitive("gear", m);
    CHECK(stlx::saveStl(sub + "/gear.STL", m, stlx::StlFormat::Ascii, err));
    stlx::makePrimitive("sphere", m);
    CHECK(stlx::saveStl(dir + "/.hidden/secret.stl", m, stlx::StlFormat::Binary, err));
    FILE* f = std::fopen((dir + "/notes.txt").c_str(), "w");
    if (f) {
        std::fputs("not a model", f);
        std::fclose(f);
    }
    CHECK(stlview::isStlName("x.STL") && stlview::isStlName("y.stl") && !stlview::isStlName("stl") && !stlview::isStlName("a.stlx"));
    std::vector<std::string> files = stlview::findStlFiles(dir);
    CHECK(files.size() == 2);  // not the hidden folder, not notes.txt
    stlview::FileBrowser b;
    b.scan(dir);
    CHECK(b.fileCount() == 2);
    // Only folders with STL files below them are in the tree.
    std::vector<TreeNode*> rows = b.visibleNodes();
    bool sawEmpty = false, sawSmall = false;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i]->label.find("empty") != std::string::npos) sawEmpty = true;
        if (rows[i]->label.find("small/") != std::string::npos) sawSmall = true;
    }
    CHECK(!sawEmpty);
    CHECK(sawSmall);
    b.setCurrent(files[0]);
    CHECK(b.neighbour(1) == files[1]);
    CHECK(b.neighbour(-1) == files[1]);  // wraps
    CHECK(stlview::humanSize(2048) == "2.0 KB");
}

// ----------------------------------------------------------------- viewer --

static void testViewer(const std::string& dir) {
    stlview::Settings st;
    stlview::Viewer v(st);
    TestScreen screen(v.app(), 140, 44);
    v.setBrowserRoot(dir);
    v.open(dir + "/a.stl");
    v.waitIdle();
    v.tick();
    screen.frame();
    CHECK(v.mesh() != 0);
    CHECK(v.mesh() && v.mesh()->triangleCount() == 12);
    CHECK(v.stats().watertight);
    CHECK(screen.contains("File"));
    CHECK(screen.contains("Render"));
    CHECK(screen.contains("Models"));
    CHECK(screen.contains("Triangles"));
    CHECK(screen.contains("watertight"));
    CHECK(screen.contains("a.stl"));
    CHECK(screen.contains("gear.STL"));
    // Keys change the settings (the view has the focus).
    v.app().focus(v.view());
    screen.type("m");
    v.tick();
    CHECK(v.settings().mode == 1);
    screen.type("c");
    v.tick();
    CHECK(v.settings().color == 1);
    CHECK(v.view().options.colorMode == stlx::ColorMode::FileColors);
    CHECK(v.view().pixelMode == PixelMode::Quadrants);  // the default
    screen.type("x");
    v.tick();
    CHECK(v.view().pixelMode == PixelMode::Braille);
    screen.type("k");
    v.tick();
    CHECK(v.view().options.material.name == stlx::materials()[1].name);
    screen.type("g");
    v.tick();
    CHECK(!v.view().options.showGrid);
    // Wireframe overlay on and off with w.
    screen.type("w");
    v.tick();
    CHECK(v.settings().wire && v.view().options.showWireframe);
    screen.type("w");
    v.tick();
    CHECK(!v.view().options.showWireframe);
    // Views by number.
    screen.type("5");
    CHECK(v.view().camera.pitch == 90);
    screen.type("1");
    CHECK(v.view().camera.pitch == 0 && v.view().camera.yaw == 0);
    // The next file in the browser.
    screen.type("n");
    v.waitIdle();
    v.tick();
    screen.frame();
    CHECK(v.mesh() && v.mesh()->triangleCount() > 12);
    CHECK(screen.contains("gear"));
    // Panels: F11 / Z shows the model only, again brings them back.
    screen.type("Z");
    v.tick();
    screen.frame();
    CHECK(!v.settings().showBrowser && !v.settings().showPanel);
    CHECK(!screen.contains("Settings"));
    screen.type("Z");
    v.tick();
    screen.frame();
    CHECK(screen.contains("Settings"));
    // Help opens and closes.
    screen.type("?");
    screen.advance(0.1);
    CHECK(screen.contains("Keys and mouse"));
    CHECK(screen.contains("orbit"));
    screen.key(gfx::terminal::KeyEscape);
    screen.frame();
    CHECK(!screen.contains("double click"));
    // The cut and the up axis.
    v.app().focus(v.view());
    screen.type("\\");
    v.tick();
    CHECK(v.view().options.clip);
    double pos = v.settings().clipPos;
    screen.type(">");
    CHECK(v.settings().clipPos > pos);
    stlx::Vec3 before = v.mesh()->bounds().size();
    screen.type("y");
    v.waitIdle();
    v.tick();
    stlx::Vec3 after = v.mesh()->bounds().size();
    CHECK(v.settings().up == 1);
    CHECK(std::fabs(after.z - before.y) < 1e-3 && std::fabs(after.y - before.z) < 1e-3);
    // Repair and place on the bed run in the background and come back.
    screen.type("p");
    v.waitIdle();
    v.tick();
    CHECK(std::fabs(v.mesh()->bounds().min.z) < 1e-4);
    screen.type("R");
    v.waitIdle();
    v.tick();
    CHECK(v.stats().watertight);
    // A primitive shown directly.
    stlx::Mesh t;
    stlx::makePrimitive("torus", t);
    v.show(t, "torus");
    v.tick();
    screen.frame();
    CHECK(v.stats().genus == 1);
    // Print orientation: a cone saved on its side (ASCII), turned back
    // onto its base, the next choice, undo, then saved into its file.
    {
        stlx::Mesh cone = stlx::makeCone(20, 60);
        cone.transform(stlx::Mat4::rotateX(90));
        std::string path = dir + "/side.stl", err;
        CHECK(stlx::saveStl(path, cone, stlx::StlFormat::Ascii, err));
        v.settings().up = 0;  // the file as it is (an earlier check left Y up)
        v.open(path);
        v.waitIdle();
        v.tick();
        CHECK(v.mesh() && std::fabs(v.mesh()->bounds().size().z - 60) > 1);
        screen.type("P");
        v.waitIdle();
        v.tick();
        screen.frame();
        CHECK(!v.orientations().empty() && v.orientationIndex() == 0);
        CHECK(std::fabs(v.mesh()->bounds().size().z - 60) < 0.05 && std::fabs(v.mesh()->bounds().min.z) < 1e-4);
        CHECK(v.settings().color == 7);  // overhangs shown
        CHECK(screen.contains("Print"));
        screen.type("P");
        v.waitIdle();
        v.tick();
        CHECK(v.orientationIndex() == 1);
        v.trigger("tools.orientundo");
        v.waitIdle();
        v.tick();
        CHECK(v.orientations().empty() && v.settings().color == 0);
        CHECK(std::fabs(v.mesh()->bounds().size().z - 60) > 1);
        screen.type("P");
        v.waitIdle();
        v.tick();
        // W asks first; Escape leaves the file alone.
        screen.type("W");
        v.tick();
        screen.frame();
        CHECK(screen.contains("Save position"));
        screen.key(gfx::terminal::KeyEscape);
        v.tick();
        screen.frame();
        stlx::Mesh still;
        CHECK(stlx::loadStl(path, still, err) && std::fabs(still.bounds().size().z - 60) > 1);
        CHECK(v.writeOpenFile(err));
        CHECK(v.orientations().empty());
        stlx::Mesh back;
        stlx::StlInfo bi;
        CHECK(stlx::loadStl(path, back, err, stlx::LoadOptions(), &bi));
        CHECK(bi.format == stlx::StlFormat::Ascii);
        CHECK(std::fabs(back.bounds().size().z - 60) < 0.05 && std::fabs(back.bounds().min.z) < 1e-4);
        CHECK(back.triangleCount() == cone.triangleCount());
        // A shown primitive has no file to write into.
        v.show(t, "torus");
        v.tick();
        CHECK(!v.writeOpenFile(err));
    }
    // Slicer preview and object boxes on the sample assembly.
    {
        stlx::Mesh as;
        stlx::makePrimitive("assembly", as);
        v.show(as, "assembly");
        v.tick();
        screen.frame();
        CHECK(screen.contains("Groups") && screen.contains("2: drive"));
        CHECK(v.mesh()->hasObjects() && v.stats().objects == 6);  // worked out on load
        CHECK(!v.view().options.layerPreview);
        screen.type("L");
        v.tick();
        screen.frame();
        CHECK(v.view().options.layerPreview && v.layer().index == v.layer().count);
        {
            // The gauge beside the view: click, drag, wheel and arrows pick the layer.
            stlx::LayerGauge& g = v.gauge();
            const gfx::Rect gb = g.bounds;
            CHECK(g.visible && gb.width == 16 && gb.height > 20);
            CHECK(g.count() == v.layer().count && g.value() == v.layer().index);
            CHECK(!g.profile.empty() && g.profile.size() == static_cast<size_t>(g.count()));
            CHECK(screen.contains("\u25BC") && screen.contains(std::to_string(static_cast<long long>(g.count())) + "/"));
            int n0 = g.count(), mx = gb.x + 10;
            screen.click(mx, gb.y + g.rowOfLayer(1));  // the bottom of the track
            v.tick();
            CHECK(v.layer().index == 1);
            screen.click(mx, gb.y + g.rowOfLayer(n0 / 2));
            v.tick();
            CHECK(std::abs(v.layer().index - n0 / 2) <= n0 / (gb.height - 4) + 1);
            int mid = v.layer().index;
            screen.wheel(mx, gb.y + 10, true);
            v.tick();
            CHECK(v.layer().index == mid + 1);
            screen.wheel(mx, gb.y + 10, false);
            screen.wheel(mx, gb.y + 10, false);
            v.tick();
            CHECK(v.layer().index == mid - 1);
            screen.click(mx, gb.y);  // the up arrow
            v.tick();
            CHECK(v.layer().index == mid);
            screen.click(mx, gb.y + gb.height - 1);  // the down arrow
            v.tick();
            CHECK(v.layer().index == mid - 1);
            screen.drag(mx, gb.y + g.rowOfLayer(2), mx, gb.y + 2);  // dragged to the top
            v.tick();
            CHECK(v.layer().index == n0);
            CHECK(g.layerAtRow(gb.height - 3) == 1 && g.layerAtRow(2) == n0);
            CHECK(g.layerAtRow(0) == 0 && g.layerAtRow(gb.height - 1) == 0);
            screen.frame();
        }
        {
            // The layer from above, over the top right of the view.
            stlx::LayerMap& m = v.layerMap();
            v.tick();
            screen.frame();
            const gfx::Rect mb = m.bounds, vb = v.view().bounds;
            CHECK(m.visible && mb.width >= 20 && mb.height >= 8);
            CHECK(mb.x >= vb.x && mb.x + mb.width <= vb.x + vb.width && mb.y == vb.y + 1);
            CHECK(screen.contains("layer " + std::to_string(static_cast<long long>(v.layer().index)) + " \u00B7 z"));
            CHECK(m.picture().area > 0 && screen.contains("area "));
            int before = v.layer().index;
            screen.wheel(mb.x + mb.width / 2, mb.y + mb.height / 2, false);
            v.tick();
            CHECK(v.layer().index == before - 1);
            screen.wheel(mb.x + mb.width / 2, mb.y + mb.height / 2, true);
            v.tick();
            CHECK(v.layer().index == before);
            screen.type("V");
            v.tick();
            CHECK(!m.visible && !v.settings().layerMap);
            screen.type("V");
            v.tick();
            CHECK(m.visible);
            v.trigger("slice.last");
            v.tick();
        }
        int n = v.layer().count;
        screen.key(gfx::terminal::KeyEscape);  // keys to the 3D view
        v.trigger("slice.down");
        v.tick();
        CHECK(v.layer().index == n - 1);
        v.trigger("slice.down10");
        v.tick();
        CHECK(v.layer().index == n - 11);
        v.trigger("slice.first");
        v.tick();
        CHECK(v.layer().index == 1);
        float z1 = v.view().options.layerZ;
        CHECK(std::fabs(z1 - (v.mesh()->bounds().min.z + 0.2f)) < 1e-4);
        v.trigger("slice.up");
        v.tick();
        CHECK(v.layer().index == 2 && v.view().options.layerZ > z1);
        screen.frame();
        std::string low = screen.text();
        v.trigger("slice.last");
        v.tick();
        CHECK(v.layer().index == n);
        screen.frame();
        CHECK(screen.text() != low);  // the picture follows the layer (MeshView redraws)
        v.trigger("slice.first");
        v.tick();
        screen.frame();
        std::string first = screen.text();
        v.trigger("slice.up10");
        v.tick();
        screen.frame();
        CHECK(screen.text() != first);
        v.trigger("slice.last");
        v.tick();
        // A layer asked for by number (as --layer does).
        v.settings().layer = 7;
        v.tick();
        CHECK(v.layer().index == 7 && v.settings().layer == 0);
        // Layer height changes the count.
        v.settings().layerHeight = 0.4;
        v.tick();
        CHECK(std::abs(v.layer().count - (n + 1) / 2) <= 1);
        v.settings().layerHeight = 0.2;
        screen.type("L");
        v.tick();
        CHECK(!v.view().options.layerPreview);
        screen.frame();
        std::string plain = screen.text();
        screen.type("X");
        v.tick();
        screen.frame();
        CHECK(v.view().options.showObjects);
        CHECK(screen.text() != plain);  // the boxes show at once, without moving the model
        screen.type("X");
        v.tick();
        screen.frame();
        CHECK(!v.view().options.showObjects);
        // The same picture again (the status bar's render time may differ).
        CHECK(screen.text().substr(0, screen.text().rfind('\n')) == plain.substr(0, plain.rfind('\n')));
    }
    // Supports: U shows the model on them, Y the next type, layers include them.
    {
        stlx::Mesh tm = stlx::makeBox(stlx::Vec3(10, 10, 10));
        tm.translate(stlx::Vec3(0, 0, 5));
        stlx::Mesh slab = stlx::makeBox(stlx::Vec3(30, 10, 2));
        slab.translate(stlx::Vec3(0, 0, 11));
        tm.append(slab);
        tm.name = "tee";
        v.show(tm, "tee");
        v.tick();
        CHECK(!v.supported() && v.view().mesh() == v.mesh());
        screen.key(gfx::terminal::KeyEscape);
        screen.type("U");
        v.waitForSupports();
        screen.frame();
        CHECK(v.supported() && v.view().mesh() == v.supported());
        CHECK(v.supportInfo().points > 10 && v.view().options.highlightGroup == 1);
        CHECK(screen.contains("Supports") && screen.contains("normal:"));
        // Resin: lifted, a raft.
        v.settings().supportType = 2;
        v.waitForSupports();
        screen.frame();
        CHECK(v.supported() && v.supportInfo().lift.z > 5 && v.settings().raft);
        CHECK(screen.contains("Lifted"));
        float liftedTop = v.supported()->bounds().max.z;
        CHECK(liftedTop > v.mesh()->bounds().max.z + 5);
        // Layers count the supports and raft.
        v.trigger("slice.toggle");
        v.tick();
        CHECK(v.layer().count >= static_cast<int>(liftedTop / 0.2f) - 1);
        v.trigger("slice.toggle");
        // An option change makes them again.
        double e0 = v.settings().supElevation;
        v.settings().supElevation = e0 + 3;
        v.waitForSupports();
        CHECK(std::fabs(v.supportInfo().lift.z - (v.settings().raftThickness + e0 + 3)) < 1e-3);
        screen.type("Y");  // next type: normal
        v.waitForSupports();
        CHECK(v.settings().supportType == 0 && v.supportInfo().lift.z < 1e-4);
        screen.type("U");
        v.tick();
        CHECK(!v.supported() && v.view().mesh() == v.mesh() && v.view().options.highlightGroup == -1);
        // Save with supports without them: a notice, no dialog.
        v.trigger("file.savesupports");
        screen.frame();
        CHECK(screen.contains("turn the supports on"));
        stlx::Mesh as;
        stlx::makePrimitive("assembly", as);
        v.show(as, "assembly");
        v.tick();
    }
    // A missing file: a notice, the model stays.
    v.open(dir + "/nope.stl");
    v.waitIdle();
    v.tick();
    screen.frame();
    CHECK(v.mesh() && v.mesh()->name == "assembly");
    // Every action runs without trouble (dialogs opened by some are closed).
    const std::vector<std::unique_ptr<Action> >& all = v.app().actions().all();
    size_t n = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string& id = all[i]->id;
        if (id == "file.quit" || id.compare(0, 5, "file.") == 0 || id == "help.about" || id == "help.keys") continue;
        v.trigger(id);
        v.waitIdle();
        v.tick();
        screen.frame();
        ++n;
    }
    CHECK(n > 50);
    CHECK(!v.app().quitting());
    // Tiny terminals do not break it.
    screen.resize(30, 8);
    v.tick();
    screen.frame();
    screen.resize(140, 44);
    v.tick();
    screen.frame();
    CHECK(screen.contains("File"));
}

int main() {
    std::string dir = tmpDir();
    testAdapter();
    testBrowser(dir);
    testViewer(dir);
    std::string cmd = "rm -rf '" + dir + "'";
    if (std::system(cmd.c_str()) != 0) std::printf("could not remove %s\n", dir.c_str());
    std::printf("test-view: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}

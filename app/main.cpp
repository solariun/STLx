// ============================================================================
//  stlview - the STLx terminal viewer.  C++11.  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   app/main.cpp  -  the command line.
//
//    stlview [options] [file.stl | folder]
//
//  With no output option it opens the interactive viewer; --print, --png,
//  --info and --save do their job and exit (scripts, CI, previews).
// ============================================================================
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include <graphicx/png.h>
#include <graphicx/terminal.h>

#include "viewer.h"

namespace {

void usage() {
    std::printf(
        "stlview " STLX_VERSION " - STL files in the terminal (STLx on Graphicx)\n"
        "\n"
        "usage: stlview [options] [file.stl | folder]\n"
        "\n"
        "Interactive viewer (the default): a browser of every STL below the folder, the 3D view,\n"
        "model analysis and settings.  Press ? inside for every key.\n"
        "\n"
        "Output without the viewer:\n"
        "  --print              draw the model into the terminal and exit\n"
        "  --png FILE           render a PNG and exit\n"
        "  --info               print the model's analysis and exit\n"
        "  --save FILE          write the mesh as STL (after --repair / --up / --bed / --orient) and exit\n"
        "  --ascii              --save writes ASCII STL (default binary)\n"
        "  --size WxH           --print: cells (default: the terminal); --png: pixels (default 1600x1200)\n"
        "\n"
        "Model:\n"
        "  --generate NAME      a built-in shape instead of a file: box sphere cylinder cone torus gear\n"
        "  --up z|y|x           the model's up axis (default z, the STL convention)\n"
        "  --repair             weld, remove degenerate triangles, orient outward\n"
        "  --bed                centre it and put it on the bed (z = 0)\n"
        "  --orient             turn it to the best print orientation (least support) and put it on the bed;\n"
        "                       with --info, lists the best choices\n"
        "\n"
        "Look:\n"
        "  --mode M             shaded flat shaded-wire hidden-line wireframe points xray\n"
        "  --color C            material file-colors normals height depth slope shells overhang\n"
        "  --material NAME      clay white orange red gray steel gold copper jade obsidian ivory blue purple amber\n"
        "  --colormap NAME      turbo viridis magma ocean heat gray\n"
        "  --light RIG          studio headlight top dramatic\n"
        "  --pixels P           quadrants (default) blocks braille ascii dots\n"
        "  --view V             front back left right top bottom iso iso-back\n"
        "  --theme NAME         Graphicx theme (amber blue cyan green lime mono rose violet ...)\n"
        "  --ortho              orthographic projection\n"
        "  --wire               wireframe over any --mode (the mesh edges)\n"
        "  --objects            every object in its own colour, boxed, and every group (dashed box)\n"
        "  --supports T         supports: normal | tree | resin (the type's preset; the options below after it)\n"
        "  --support-angle A    overhang angle from vertical   --support-spacing S   between points (mm)\n"
        "  --support-diameter D pillar   --support-tip D   tip diameter   --support-tip-length L\n"
        "  --support-gap G      top Z distance under the model (resin 0: tips touch)\n"
        "  --elevation E        lift the model off the bed (resin)   --raft / --no-raft   --raft-thickness T\n"
        "  --plate-only         no supports standing on the model   --braces / --no-braces (resin)\n"
        "                       with --save, the file holds the model lifted onto its supports\n"
        "  --layers             slicer preview at the last layer; --layer N at layer N (1 = first)\n"
        "  --layer-height H     layer height for the preview (default 0.2)\n"
        "  --edges --bounds --axes --no-grid --no-shadow --no-ao --no-outline\n"
        "  --256                --print with 256 colours (default truecolor)\n"
        "  --no-browser --no-panel   start with the side panes hidden\n"
        "  -h, --help, --version\n");
}

bool parseSize(const char* s, int& w, int& h) { return std::sscanf(s, "%dx%d", &w, &h) == 2 && w > 0 && h > 0; }

template <size_t N>
int indexOf(const char* (&names)[N], const std::string& s) {
    for (size_t i = 0; i < N; ++i)
        if (s == names[i]) return static_cast<int>(i);
    return -1;
}

}  // namespace

int main(int argc, char** argv) {
    stlview::Settings st;
    stlx::RenderOptions ro;
    gfx::ui::PixelMode pixels = gfx::ui::PixelMode::Quadrants;
    stlx::View view = stlx::View::Iso;
    std::string file, png, save, generate, theme;
    bool print = false, info = false, ascii = false, repair = false, bed = false, orient = false, use256 = false;
    int sw = 0, sh = 0;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        bool more = i + 1 < argc;
        if (a == "-h" || a == "--help") {
            usage();
            return 0;
        } else if (a == "--version") {
            std::printf("stlview " STLX_VERSION "\n");
            return 0;
        } else if (a == "--print") print = true;
        else if (a == "--info") info = true;
        else if (a == "--ascii") ascii = true;
        else if (a == "--repair") repair = true;
        else if (a == "--bed") bed = true;
        else if (a == "--orient") orient = true;
        else if (a == "--256") use256 = true;
        else if (a == "--ortho") st.ortho = true;
        else if (a == "--edges") st.edges = true;
        else if (a == "--wire") st.wire = true;
        else if (a == "--objects") st.objects = true;
        else if (a == "--supports" && more) {
            stlx::SupportType t;
            if (!stlx::parseSupportType(argv[++i], t)) {
                std::fprintf(stderr, "stlview: --supports normal|tree|resin\n");
                return 2;
            }
            st.supports = true;
            st.supportPreset(static_cast<int>(t));
        } else if (a == "--support-angle" && more) st.supAngle = std::atof(argv[++i]);
        else if (a == "--support-spacing" && more) st.supSpacing = std::atof(argv[++i]);
        else if (a == "--support-diameter" && more) st.supDiameter = std::atof(argv[++i]);
        else if (a == "--support-tip" && more) st.supTip = std::atof(argv[++i]);
        else if (a == "--support-tip-length" && more) st.supTipLength = std::atof(argv[++i]);
        else if (a == "--support-gap" && more) st.supGap = std::atof(argv[++i]);
        else if (a == "--elevation" && more) st.supElevation = std::atof(argv[++i]);
        else if (a == "--raft") st.raft = true;
        else if (a == "--no-raft") st.raft = false;
        else if (a == "--raft-thickness" && more) st.raftThickness = std::atof(argv[++i]);
        else if (a == "--plate-only") st.plateOnly = true;
        else if (a == "--braces") st.braces = true;
        else if (a == "--no-braces") st.braces = false;
        else if (a == "--layers") st.layers = true;
        else if (a == "--layer" && more) {
            st.layers = true;
            st.layer = std::atoi(argv[++i]);
        } else if (a == "--layer-height" && more) {
            st.layerHeight = std::atof(argv[++i]);
            if (!(st.layerHeight > 0)) {
                std::fprintf(stderr, "stlview: --layer-height must be > 0\n");
                return 2;
            }
        }
        else if (a == "--bounds") st.bounds = true;
        else if (a == "--axes") st.axes = true;
        else if (a == "--no-grid") st.grid = false;
        else if (a == "--no-shadow") st.shadow = false;
        else if (a == "--no-ao") st.ao = false;
        else if (a == "--no-outline") st.outline = false;
        else if (a == "--no-browser") st.showBrowser = false;
        else if (a == "--no-panel") st.showPanel = false;
        else if (a == "--png" && more) png = argv[++i];
        else if (a == "--save" && more) save = argv[++i];
        else if (a == "--generate" && more) generate = argv[++i];
        else if (a == "--theme" && more) theme = argv[++i];
        else if (a == "--size" && more) {
            if (!parseSize(argv[++i], sw, sh)) {
                std::fprintf(stderr, "stlview: --size wants WxH\n");
                return 2;
            }
        } else if (a == "--up" && more) {
            std::string u = argv[++i];
            st.up = u == "y" ? 1 : u == "x" ? 2 : 0;
        } else if (a == "--mode" && more) {
            stlx::RenderMode m;
            if (!stlx::parseRenderMode(argv[++i], m)) {
                std::fprintf(stderr, "stlview: unknown mode %s\n", argv[i]);
                return 2;
            }
            st.mode = static_cast<int>(m);
        } else if (a == "--color" && more) {
            stlx::ColorMode m;
            if (!stlx::parseColorMode(argv[++i], m)) {
                std::fprintf(stderr, "stlview: unknown colour mode %s\n", argv[i]);
                return 2;
            }
            st.color = static_cast<int>(m);
        } else if (a == "--material" && more) {
            std::string n = argv[++i];
            const std::vector<stlx::Material>& ms = stlx::materials();
            st.material = -1;
            for (size_t k = 0; k < ms.size(); ++k)
                if (ms[k].name == n) st.material = static_cast<int>(k);
            if (st.material < 0) {
                std::fprintf(stderr, "stlview: unknown material %s\n", n.c_str());
                return 2;
            }
        } else if (a == "--colormap" && more) {
            stlx::Colormap m;
            if (!stlx::parseColormap(argv[++i], m)) {
                std::fprintf(stderr, "stlview: unknown colormap %s\n", argv[i]);
                return 2;
            }
            st.colormap = static_cast<int>(m);
        } else if (a == "--light" && more) {
            stlx::LightRig r;
            if (!stlx::parseLightRig(argv[++i], r)) {
                std::fprintf(stderr, "stlview: unknown light rig %s\n", argv[i]);
                return 2;
            }
            st.lights = static_cast<int>(r);
        } else if (a == "--pixels" && more) {
            if (!stlx::parsePixelMode(argv[++i], pixels)) {
                std::fprintf(stderr, "stlview: unknown pixel mode %s\n", argv[i]);
                return 2;
            }
            static const gfx::ui::PixelMode order[] = {gfx::ui::PixelMode::HalfBlocks, gfx::ui::PixelMode::Quadrants,
                                                       gfx::ui::PixelMode::Braille, gfx::ui::PixelMode::Ascii, gfx::ui::PixelMode::Dots};
            for (int k = 0; k < 5; ++k)
                if (order[k] == pixels) st.pixels = k;
        } else if (a == "--view" && more) {
            static const char* names[] = {"front", "back", "left", "right", "top", "bottom", "iso", "iso-back"};
            int v = indexOf(names, argv[++i]);
            if (v < 0) {
                std::fprintf(stderr, "stlview: unknown view %s\n", argv[i]);
                return 2;
            }
            view = static_cast<stlx::View>(v);
        } else if (!a.empty() && a[0] == '-') {
            std::fprintf(stderr, "stlview: unknown option %s (try --help)\n", a.c_str());
            return 2;
        } else {
            file = a;
        }
    }
    if (!theme.empty()) {
        std::vector<std::string> names = gfx::themeNames();
        for (size_t k = 0; k < names.size(); ++k)
            if (names[k] == theme) st.theme = static_cast<int>(k);
    }

    bool batch = print || info || !png.empty() || !save.empty();
    if (batch) {
        stlx::Mesh mesh;
        std::string error;
        stlx::StlInfo fi;
        if (!generate.empty()) {
            if (!stlx::makePrimitive(generate, mesh)) {
                std::fprintf(stderr, "stlview: unknown shape %s\n", generate.c_str());
                return 2;
            }
        } else if (file.empty()) {
            std::fprintf(stderr, "stlview: no file (try --help)\n");
            return 2;
        } else if (!stlx::loadStl(file, mesh, error, stlx::LoadOptions(), &fi)) {
            std::fprintf(stderr, "stlview: %s\n", error.c_str());
            return 1;
        }
        if (st.up == 1) mesh.transform(stlx::Mat4::rotateX(90));
        if (st.up == 2) mesh.transform(stlx::Mat4::rotateY(-90));
        if (repair) {
            stlx::RepairReport r = stlx::repair(mesh, mesh.bounds().diagonal() * 1e-6f);
            std::fprintf(stderr, "repair: %s\n", r.summary().c_str());
        }
        if (bed) mesh.placeOnBed();
        std::vector<stlx::PrintOrientation> choices;
        if (orient) {
            stlx::OrientOptions oo;
            oo.overhangDegrees = static_cast<float>(st.overhang);
            choices = stlx::findPrintOrientations(mesh, oo);
            if (!choices.empty()) {
                stlx::orientForPrint(mesh, choices[0]);
                if (!info)
                    std::fprintf(stderr, "orient: support %.1f %%, on the bed %.2f, height %.2f\n", choices[0].overhangShare * 100,
                                 choices[0].contactArea, choices[0].height);
            }
        }
        if (info) {
            stlx::AnalyzeOptions ao;
            ao.overhangDegrees = static_cast<float>(st.overhang);
            stlx::MeshStats s = stlx::analyze(mesh, ao);
            std::printf("name           %s\n", mesh.name.c_str());
            if (!file.empty()) std::printf("format         %s, %zu bytes\n", stlx::formatName(fi.format), fi.fileSize);
            if (!fi.header.empty()) std::printf("header         %s\n", fi.header.c_str());
            std::printf("triangles      %zu\nvertices       %zu\nedges          %zu\n", s.triangles, s.vertices, s.edges);
            std::printf("size           %.4f x %.4f x %.4f\n", s.size.x, s.size.y, s.size.z);
            std::printf("bounds         (%.4f, %.4f, %.4f) .. (%.4f, %.4f, %.4f)\n", s.bounds.min.x, s.bounds.min.y,
                        s.bounds.min.z, s.bounds.max.x, s.bounds.max.y, s.bounds.max.z);
            std::printf("volume         %.4f\narea           %.4f\n", s.volume, s.surfaceArea);
            std::printf("centre of mass %.4f, %.4f, %.4f\n", s.centerOfMass.x, s.centerOfMass.y, s.centerOfMass.z);
            std::printf("shells         %zu\n", s.shells);
            std::printf("objects        %zu (%zu tiny)\n", s.objects, s.smallObjects);
            std::printf("verdict        %s\n", s.verdict().c_str());
            std::printf("open edges     %zu\nnon-manifold   %zu\ninconsistent   %zu\n", s.boundaryEdges, s.nonManifoldEdges,
                        s.inconsistentEdges);
            std::printf("degenerate     %zu\nbad normals    %zu\n", s.degenerate, s.flippedNormals);
            std::printf("euler          %ld\n", s.eulerCharacteristic);
            if (s.genus >= 0) std::printf("genus          %ld\n", s.genus);
            std::printf("edge length    %.4f .. %.4f (mean %.4f)\n", s.minEdge, s.maxEdge, s.meanEdge);
            std::printf("overhang       %.2f (%.1f %% of the area, > %.0f deg)\n", s.overhangArea,
                        s.surfaceArea > 0 ? s.overhangArea / s.surfaceArea * 100 : 0.0, s.overhangDegrees);
            if (fi.skipped) std::printf("skipped        %zu facets with NaN / infinite corners\n", fi.skipped);
            if (fi.degenerate) std::printf("dropped        %zu zero-area facets\n", fi.degenerate);
            for (size_t k = 0; k < choices.size(); ++k)
                std::printf("%s%zu: down (%+.3f, %+.3f, %+.3f), support %.1f %% (volume %.1f), on the bed %.2f, height %.2f%s\n",
                            k ? "               " : "print choices  ", k + 1, choices[k].down.x, choices[k].down.y,
                            choices[k].down.z, choices[k].overhangShare * 100, choices[k].supportVolume, choices[k].contactArea,
                            choices[k].height, k ? "" : "  (applied)");
        }
        if (st.supports && !mesh.empty()) {
            // The model lifted onto its supports: shown, and saved by --save.
            stlx::SupportResult sr = stlx::generateSupports(mesh, st.supportOptions());
            mesh = stlx::withSupports(mesh, sr);
            if (mesh.hasGroups()) ro.highlightGroup = static_cast<int>(mesh.groupNames.size() - 1);
            if (info)
                std::printf("supports       %s: %zu points, %zu pillars (%zu on the model, %zu skipped), %zu branches, "
                            "%zu braces, volume %.1f, lift %.2f, spacing %.2f\n",
                            stlx::supportTypeName(static_cast<stlx::SupportType>(st.supportType)), sr.points, sr.pillars,
                            sr.onModel, sr.skipped, sr.branches, sr.braces, sr.volume, sr.lift.z, sr.spacing);
        }
        if (!save.empty()) {
            if (!stlx::saveStl(save, mesh, ascii ? stlx::StlFormat::Ascii : stlx::StlFormat::Binary, error)) {
                std::fprintf(stderr, "stlview: %s\n", error.c_str());
                return 1;
            }
        }
        // Options for rendering, from the settings.
        ro.mode = static_cast<stlx::RenderMode>(st.mode);
        ro.colorMode = static_cast<stlx::ColorMode>(st.color);
        ro.colormap = static_cast<stlx::Colormap>(st.colormap);
        ro.lights = static_cast<stlx::LightRig>(st.lights);
        ro.material = stlx::materials()[st.material];
        ro.showEdges = st.edges;
        ro.showWireframe = st.wire;
        ro.wireOpacity = static_cast<float>(st.wireOpacity);
        ro.showObjects = st.objects;
        ro.colorObjects = st.objectColors;
        if (st.layers && !mesh.empty()) {
            stlx::LayerInfo li = stlx::layerAt(mesh.bounds(), static_cast<float>(st.layerHeight), st.layer);
            ro.layerPreview = true;
            ro.layerHeight = static_cast<float>(st.layerHeight);
            ro.layerZ = li.top;
            if (info) std::printf("layer          %d of %d, z %.3f\n", li.index, li.count, li.top);
        }
        ro.showBounds = st.bounds;
        ro.showAxes = st.axes;
        ro.showGrid = st.grid;
        ro.showShadow = st.shadow;
        ro.ambientOcclusion = st.ao;
        ro.outline = st.outline;
        stlx::Camera cam;
        cam.orthographic = st.ortho;
        cam.setView(view);
        if (print) {
            int cols = sw, rows = sh;
            if (!cols || !rows) {
                gfx::terminal::Size ts = gfx::terminal::size();
                cols = ts.columns > 0 ? ts.columns : 80;
                rows = ts.rows > 1 ? ts.rows - 1 : 23;
            }
            int across, down;
            float pa;
            stlx::cellPixels(pixels, across, down, pa);
            cam.frame(mesh.bounds(), static_cast<float>(cols * across) * pa / (rows * down));
            std::string out = stlx::printMesh(mesh, cols, rows, ro, pixels, view, &cam,
                                              use256 ? gfx::ColorMode::Palette256 : gfx::ColorMode::TrueColor);
            std::fwrite(out.data(), 1, out.size(), stdout);
        }
        if (!png.empty()) {
            int w = sw ? sw : 1600, h = sh ? sh : 1200;
            stlx::Framebuffer fb(w * 2, h * 2);
            cam.frame(mesh.bounds(), fb.aspect());
            stlx::Renderer r;
            r.render(mesh, cam, ro, fb);
            std::string err;
            if (!gfx::savePng(png, stlx::toImage(fb.downsampled(2)), err)) {
                std::fprintf(stderr, "stlview: %s\n", err.c_str());
                return 1;
            }
        }
        return 0;
    }

    if (!gfx::terminal::isTerminal()) {
        std::fprintf(stderr, "stlview: the viewer needs a terminal (use --print, --png or --info in pipes)\n");
        return 2;
    }
    stlview::Viewer viewer(st);
    if (!generate.empty()) {
        stlx::Mesh m;
        if (!stlx::makePrimitive(generate, m)) {
            std::fprintf(stderr, "stlview: unknown shape %s\n", generate.c_str());
            return 2;
        }
        viewer.setBrowserRoot(".");
        viewer.show(m, generate);
    } else if (file.empty()) {
        viewer.setBrowserRoot(".");
        std::vector<std::string> fs = viewer.browser().files();
        if (!fs.empty()) viewer.open(fs[0]);
    } else {
        viewer.open(file);
    }
    viewer.view().setView(view, false);
    return viewer.run(30);
}

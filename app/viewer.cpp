// stlview - app/viewer.cpp: the interactive viewer.
// SPDX-License-Identifier: MIT
#include "viewer.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#include <graphicx/export.h>
#include <graphicx/png.h>

using namespace gfx::ui;

namespace stlview {

namespace {

const char* kModeLabels[] = {"Shaded", "Flat", "Shaded + wire", "Hidden line", "Wireframe", "Points", "X-ray"};
const char* kColorLabels[] = {"Material", "File colours", "Normals", "Height", "Depth", "Slope", "Shells", "Overhang"};
const char* kMapLabels[] = {"Turbo", "Viridis", "Magma", "Ocean", "Heat", "Gray"};
const char* kLightLabels[] = {"Studio", "Headlight", "Top", "Dramatic"};
const char* kPixelLabels[] = {"Half blocks", "Quadrants", "Braille", "ASCII", "Dots"};
const PixelMode kPixelModes[] = {PixelMode::HalfBlocks, PixelMode::Quadrants, PixelMode::Braille, PixelMode::Ascii, PixelMode::Dots};
const char* kAxisLabels[] = {"X", "Y", "Z"};
const char* kUpLabels[] = {"Z up", "Y up", "X up"};

template <size_t N>
std::vector<std::string> list(const char* (&a)[N]) {
    return std::vector<std::string>(a, a + N);
}

double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string fmt(const char* f, double a) {
    char b[64];
    std::snprintf(b, sizeof b, f, a);
    return b;
}
std::string fmtVec(const stlx::Vec3& v, int decimals = 2) {
    char b[96];
    std::snprintf(b, sizeof b, "%.*f, %.*f, %.*f", decimals, v.x, decimals, v.y, decimals, v.z);
    return b;
}
std::string count(size_t n) {
    std::string s = std::to_string(static_cast<unsigned long long>(n));
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

// The rotation that brings a model with `up` as its up axis to Z up.
stlx::Mat4 upRotation(int up) {
    if (up == 1) return stlx::Mat4::rotateX(90);   // Y up -> Z up
    if (up == 2) return stlx::Mat4::rotateY(-90);  // X up -> Z up
    return stlx::Mat4();
}

}  // namespace

Settings::Settings()
    : mode(0), color(0), material(0), colormap(0), lights(0), pixels(1), clipAxis(2), up(0), theme(-1), lightIntensity(1),
      exposure(1), crease(40), feature(30), overhang(45), clipPos(0.5), aoStrength(0.6), fov(35), rotateSpeed(25), wireOpacity(0.55), layerHeight(0.2), layerPos(100), layer(0),
      supersample(2), layers(false), objects(false), objectColors(true), layerMap(true), ao(true), outline(true), edges(false), wire(false), grid(true), shadow(true), bounds(false), axes(false), gizmo(true),
      cull(false), clip(false), clipFlip(false), ortho(false), autoRotate(false), stats(false), showBrowser(true),
      showPanel(true) {
    supports = false;
    supportPreset(0);
}

void Settings::supportPreset(int type) {
    stlx::SupportOptions o = stlx::SupportOptions::preset(static_cast<stlx::SupportType>(std::max(0, std::min(2, type))));
    supportType = static_cast<int>(o.type);
    supAngle = o.overhangDegrees;
    supSpacing = o.spacing;
    supDiameter = o.diameter;
    supTip = o.tipDiameter;
    supTipLength = o.tipLength;
    supGap = o.gap;
    supElevation = o.elevation;
    raft = o.raft;
    raftThickness = o.raftThickness;
    plateOnly = o.buildPlateOnly;
    braces = o.braces;
    islands = o.islands;
}

stlx::SupportOptions Settings::supportOptions() const {
    stlx::SupportOptions o = stlx::SupportOptions::preset(static_cast<stlx::SupportType>(std::max(0, std::min(2, supportType))));
    o.overhangDegrees = static_cast<float>(supAngle);
    o.spacing = static_cast<float>(supSpacing);
    o.diameter = static_cast<float>(supDiameter);
    o.tipDiameter = static_cast<float>(supTip);
    o.tipLength = static_cast<float>(supTipLength);
    o.gap = static_cast<float>(supGap);
    o.elevation = static_cast<float>(supElevation);
    o.raft = raft;
    o.raftThickness = static_cast<float>(raftThickness);
    o.buildPlateOnly = plateOnly;
    o.braces = braces;
    o.islands = islands;
    return o;
}

struct Viewer::Job {
    Job() : done(false), ms(0), reframe(true), newFile(false), orient(false), orientIndex(0) {}
    std::thread thread;
    std::atomic<bool> done;
    std::string label, path, error;
    std::unique_ptr<stlx::Mesh> mesh;
    stlx::MeshStats stats;
    stlx::StlInfo info;
    double ms;
    bool reframe, newFile;
    int up;
    // Print orientation jobs: the choices, the one applied, and (first
    // time) the mesh before turning.
    bool orient;
    std::vector<stlx::PrintOrientation> orients;
    int orientIndex;
    std::unique_ptr<stlx::Mesh> base;
};

struct Viewer::SupportTask {
    SupportTask() : done(false), rev(0), from(0) {}
    std::thread thread;
    std::atomic<bool> done;
    stlx::SupportOptions options;
    std::unique_ptr<stlx::Mesh> input, output;
    stlx::SupportResult result;
    std::uint64_t rev;
    const stlx::Mesh* from;
    std::string error;
};

namespace {

bool sameSupport(const stlx::SupportOptions& a, const stlx::SupportOptions& b) {
    return a.type == b.type && a.overhangDegrees == b.overhangDegrees && a.spacing == b.spacing && a.diameter == b.diameter &&
           a.tipDiameter == b.tipDiameter && a.tipLength == b.tipLength && a.gap == b.gap && a.elevation == b.elevation &&
           a.raft == b.raft && a.raftThickness == b.raftThickness && a.raftMargin == b.raftMargin &&
           a.baseDiameter == b.baseDiameter && a.buildPlateOnly == b.buildPlateOnly && a.islands == b.islands &&
           a.braces == b.braces && a.sides == b.sides && a.maxPoints == b.maxPoints;
}

}  // namespace

Viewer::Viewer(const Settings& settings)
    : s_(settings), app_(gfx::theme("blue")), browserPanel_(" Models "), infoPanel_(" Model "), settingsPanel_(" Settings "),
      leftSplit_(true), rightSplit_(true), panelSplit_(false), help_(" Keys and mouse "), helpOpen_(false), highlight_(-1),
      frame_(0), loadMs_(0), appliedUp_(0), orientIndex_(0), colorBeforeOrient_(0) {
    const std::vector<stlx::Material>& mats = stlx::materials();
    for (size_t i = 0; i < mats.size(); ++i) materialNames_.push_back(mats[i].name);
    themeNames_ = gfx::themeNames();
    if (s_.theme < 0 || s_.theme >= static_cast<int>(themeNames_.size())) {
        s_.theme = 0;
        for (size_t i = 0; i < themeNames_.size(); ++i)
            if (themeNames_[i] == "blue") s_.theme = static_cast<int>(i);
    }
    app_.setTheme(gfx::theme(themeNames_[s_.theme]));
    app_.mouseMotion = false;

    // Narrow side panels, the most room for the model: the browser takes
    // 13 % of the width and the information / settings column 15 % of the
    // rest, each at least wide enough to read (20 and 28 cells).
    leftSplit_.fraction = 0.13;
    leftSplit_.minFirst = 20;
    leftSplit_.minSecond = 30;
    rightSplit_.fraction = 0.85;
    rightSplit_.minFirst = 30;
    rightSplit_.minSecond = 28;
    // Information on top just tall enough for its rows, settings below.
    panelSplit_.fraction = 0.25;
    panelSplit_.minFirst = 18;
    panelSplit_.minSecond = 6;

    browserHeader_.setAttrs(Dim);
    browser_.onOpen = [this](const std::string& p) { open(p); };
    info_.keyWidth = 12;
    info_.wrapValues = false;

    view_.onPick = [this](const stlx::PickResult& hit) {
        if (hit.triangle == 0xFFFFFFFFu) {
            pickText_ = "at " + fmtVec(hit.position);
            highlight_ = -1;
        } else {
            pickText_ = "#" + count(hit.triangle) + " at " + fmtVec(hit.position) + "  n " + fmtVec(hit.normal, 2);
            if (mesh_ && mesh_->hasGroups() && hit.triangle < mesh_->groupOf.size()) {
                const std::string& g = mesh_->groupNames[mesh_->groupOf[hit.triangle]];
                pickText_ += "  group " + (g.empty() ? std::string("(unnamed)") : g);
            }
            highlight_ = hit.triangle;
        }
    };
    lastSupportType_ = s_.supportType;  // a type from the command line keeps the options given with it
    gauge_.visible = false;
    gauge_.tooltip = "drag or wheel: layer, Shift+wheel: ten";
    gauge_.onChange = [this](int layer) { setLayer(layer); };
    map_.visible = false;
    map_.tooltip = "wheel: layer, Shift+wheel: ten";
    map_.onStep = [this](int d) { stepLayer(d); };
    view_.onPickNothing = [this]() {
        pickText_.clear();
        highlight_ = -1;
    };
    view_.onMeasure = [this](const stlx::MeshView::Measure& m) {
        if (m.hasA && m.hasB) {
            stlx::Vec3 d = m.b - m.a;
            app_.notify("distance " + fmt("%.4f", m.distance()) + "   Δ " + fmtVec(stlx::Vec3(std::fabs(d.x), std::fabs(d.y), std::fabs(d.z)), 3), 8,
                        Tone::Good);
        } else if (m.hasA) {
            app_.notify("measure: click the second point", 4);
        }
    };

    help_.wrap = false;
    buildActions();
    buildSettingsForm();
    buildLayout();
    app_.eventFilter = [this](const Event& e) {
        if (!helpOpen_) return false;
        if (e.type == gfx::terminal::EventType::Key &&
            (e.isKey(gfx::terminal::KeyEscape) || e.isChar('q') || e.isChar('?') || e.isKey(gfx::terminal::KeyF1))) {
            app_.closePopup(help_);
            helpOpen_ = false;
            return true;
        }
        if (e.type == gfx::terminal::EventType::Mouse && e.action == gfx::terminal::MouseAction::Press &&
            !help_.bounds.contains(e.x, e.y)) {
            app_.closePopup(help_);
            helpOpen_ = false;
            return true;
        }
        return false;
    };
    app_.focus(view_);
    sync();
    updateInfo();
}

Viewer::~Viewer() {
    if (job_ && job_->thread.joinable()) job_->thread.join();
    if (supTask_ && supTask_->thread.joinable()) supTask_->thread.join();
}

// --------------------------------------------------------------- supports --

bool Viewer::supportsShown() const {
    return s_.supports && supported_ && mesh_ && supMesh_ == mesh_.get() && supRev_ == mesh_->revision();
}

const stlx::Mesh* Viewer::shown() const { return supportsShown() ? supported_.get() : mesh_.get(); }

void Viewer::updateSupports() {
    // A finished task: keep it if it is still for this model.
    if (supTask_ && supTask_->done.load()) {
        if (supTask_->thread.joinable()) supTask_->thread.join();
        std::unique_ptr<SupportTask> t(supTask_.release());
        if (!t->error.empty()) {
            app_.notify("supports: " + t->error, 6, Tone::Bad);
        } else if (mesh_ && t->from == mesh_.get() && t->rev == mesh_->revision()) {
            supported_.reset(t->output.release());
            supInfo_ = t->result;
            supFor_ = t->options;
            supMesh_ = t->from;
            supRev_ = t->rev;
            updateInfo();
        }
    }
    // A new type loads its preset (before anything is made with it).
    if (s_.supportType != lastSupportType_) {
        bool on = s_.supports;
        s_.supportPreset(s_.supportType);
        s_.supports = on;
        lastSupportType_ = s_.supportType;
    }
    if (!s_.supports || !mesh_ || mesh_->empty() || supTask_ || busy()) return;
    stlx::SupportOptions want = s_.supportOptions();
    bool fresh = supported_ && supMesh_ == mesh_.get() && supRev_ == mesh_->revision() && sameSupport(supFor_, want);
    if (fresh) return;
    supTask_.reset(new SupportTask);
    SupportTask* t = supTask_.get();
    t->options = want;
    t->input.reset(new stlx::Mesh(*mesh_));
    t->from = mesh_.get();
    t->rev = mesh_->revision();
    t->thread = std::thread([t]() {
        try {
            t->result = stlx::generateSupports(*t->input, t->options);
            t->output.reset(new stlx::Mesh(stlx::withSupports(*t->input, t->result)));
            t->result.supports.clear();  // the output holds it
        } catch (const std::exception& e) {
            t->error = e.what();
        } catch (...) {
            t->error = "out of memory";
        }
        t->input.reset();
        t->done = true;
    });
}

void Viewer::waitForSupports() {
    for (int i = 0; i < 2; ++i) {
        updateSupports();
        if (supTask_ && supTask_->thread.joinable()) supTask_->thread.join();
        updateSupports();
    }
    sync();
}

void Viewer::saveWithSupports() {
    if (!mesh_) return;
    if (!supportsShown()) {
        app_.notify(s_.supports ? "the supports are still being made" : "turn the supports on first (U)", 4, Tone::Warn);
        return;
    }
    bool ascii = fileInfo_.format == stlx::StlFormat::Ascii;
    std::string def = baseName() + "-" + stlx::supportTypeName(supFor_.type) + "-supports" + (ascii ? ".ascii.stl" : ".stl");
    app_.ask("Save with supports", "file (.stl binary; end in .ascii.stl for text, which keeps model and supports as solids)", def,
             [this](const std::string& p) {
                 if (!supportsShown()) return;
                 bool txt = p.size() > 10 && p.compare(p.size() - 10, 10, ".ascii.stl") == 0;
                 std::string err;
                 if (stlx::saveStl(p, *supported_, txt ? stlx::StlFormat::Ascii : stlx::StlFormat::Binary, err))
                     app_.notify("saved the model with " + count(supInfo_.points) + " supports to " + p, 6, Tone::Good);
                 else
                     app_.notify(err, 8, Tone::Bad);
             });
}

// ---------------------------------------------------------------- actions --

void Viewer::cycle(int& v, int n, int step) { v = ((v + step) % n + n) % n; }

void Viewer::buildActions() {
    Actions& a = app_.actions();
    namespace k = gfx::terminal;
    // File
    a.add("file.open", "Open path…", [this]() {
         app_.ask("Open", "STL file or folder", path_.empty() ? browser_.rootDir() : path_,
                  [this](const std::string& p) { open(p); });
     }).ctrlKey('o').group("File");
    a.add("file.browser", "Show the browser", [this]() { s_.showBrowser = !s_.showBrowser; })
        .key(k::KeyF2).checked([this]() { return s_.showBrowser; }).group("File");
    a.add("file.next", "Next file", [this]() {
         std::string n = browser_.neighbour(1);
         if (!n.empty()) open(n);
     }).key('n').group("File");
    a.add("file.prev", "Previous file", [this]() {
         std::string n = browser_.neighbour(-1);
         if (!n.empty()) open(n);
     }).key('N').group("File");
    a.add("file.reload", "Reload", [this]() {
         if (!path_.empty()) open(path_);
     }).key(k::KeyF5).group("File");
    a.add("file.up", "Browse the parent folder", [this]() { browser_.up(); }).group("File");
    a.add("file.png", "Export picture (PNG)…", [this]() { exportPng(); }).key('s').group("File");
    a.add("file.screen", "Save screen as PNG…", [this]() { screenshot(); }).key('S').group("File");
    a.add("file.save", "Save STL as…", [this]() { exportStl(); }).ctrlKey('s').group("File");
    a.add("file.saveorient", "Save position to file", [this]() { saveToFile(); }).key('W').group("File");
    a.add("file.quit", "Quit", [this]() { app_.quit(); }).key('q').group("File");

    // View
    struct V {
        const char* id;
        const char* label;
        int key;
        stlx::View v;
    } views[] = {{"view.front", "Front", '1', stlx::View::Front},     {"view.back", "Back", '2', stlx::View::Back},
                 {"view.left", "Left", '3', stlx::View::Left},         {"view.right", "Right", '4', stlx::View::Right},
                 {"view.top", "Top", '5', stlx::View::Top},            {"view.bottom", "Bottom", '6', stlx::View::Bottom},
                 {"view.iso", "Isometric", '7', stlx::View::Iso},      {"view.isoback", "Isometric back", '8', stlx::View::IsoBack}};
    for (size_t i = 0; i < sizeof views / sizeof views[0]; ++i) {
        stlx::View v = views[i].v;
        a.add(views[i].id, views[i].label, [this, v]() { view_.setView(v); }).key(views[i].key).group("View");
    }
    a.add("view.fit", "Fit the model", [this]() { view_.frame(); }).key('f').key('0').keyText("f, 0").group("View");
    a.add("view.reset", "Reset the camera", [this]() { view_.resetCamera(); }).key('r').group("View");
    a.add("view.ortho", "Orthographic", [this]() { s_.ortho = !s_.ortho; })
        .key('v').checked([this]() { return s_.ortho; }).group("View");
    a.add("view.rotate", "Turntable", [this]() { s_.autoRotate = !s_.autoRotate; })
        .key('a').checked([this]() { return s_.autoRotate; }).group("View");
    a.add("view.zoomin", "Zoom in", [this]() { view_.zoom(1 / 1.2f); }).key('+').group("View");
    a.add("view.zoomout", "Zoom out", [this]() { view_.zoom(1.2f); }).key('-').group("View");
    a.add("view.panel", "Show the side panel", [this]() { s_.showPanel = !s_.showPanel; })
        .key(k::KeyF3).checked([this]() { return s_.showPanel; }).group("View");
    a.add("view.zen", "Model only", [this]() {
         bool any = s_.showBrowser || s_.showPanel;
         s_.showBrowser = s_.showPanel = !any;
     }).key(k::KeyF11).key('Z').keyText("F11, Z").group("View");
    a.add("view.stats", "Render statistics", [this]() { s_.stats = !s_.stats; })
        .key('`').checked([this]() { return s_.stats; }).group("View");
    a.add("view.focus", "Keys to the 3D view", [this]() { app_.focus(view_); }).key(k::KeyEscape).group("View");

    // Render
    a.add("render.next", "Next render mode", [this]() { cycle(s_.mode, 7, 1); }).key('m').group("Render");
    a.add("render.prev", "Previous render mode", [this]() { cycle(s_.mode, 7, -1); }).key('M').group("Render");
    for (int i = 0; i < 7; ++i)
        a.add(std::string("render.") + stlx::renderModeName(static_cast<stlx::RenderMode>(i)), kModeLabels[i], [this, i]() { s_.mode = i; })
            .checked([this, i]() { return s_.mode == i; }).group("Render");
    a.add("render.pixels", "Next pixel mode", [this]() { cycle(s_.pixels, 5, 1); }).key('x').group("Render");
    a.add("render.quality", "Quality (supersampling)", [this]() { s_.supersample = s_.supersample % 4 + 1; })
        .key('Q').label([this]() { return "Quality: " + std::to_string(s_.supersample) + "x"; }).group("Render");
    a.add("render.light", "Next light rig", [this]() { cycle(s_.lights, 4, 1); }).key('l').group("Render");
    a.add("render.brighter", "Brighter", [this]() { s_.lightIntensity = std::min(2.5, s_.lightIntensity + 0.1); }).key('*').group("Render");
    a.add("render.darker", "Darker", [this]() { s_.lightIntensity = std::max(0.2, s_.lightIntensity - 0.1); }).key('/').group("Render");
    a.add("render.ao", "Ambient occlusion", [this]() { s_.ao = !s_.ao; }).key('o').checked([this]() { return s_.ao; }).group("Render");
    a.add("render.outline", "Outlines", [this]() { s_.outline = !s_.outline; }).key('u').checked([this]() { return s_.outline; }).group("Render");
    a.add("render.edges", "Feature edges", [this]() { s_.edges = !s_.edges; }).key('e').checked([this]() { return s_.edges; }).group("Render");
    a.add("render.wire", "Wireframe overlay", [this]() { s_.wire = !s_.wire; }).key('w').checked([this]() { return s_.wire; }).group("Render");
    a.add("render.grid", "Floor grid", [this]() { s_.grid = !s_.grid; }).key('g').checked([this]() { return s_.grid; }).group("Render");
    a.add("render.shadow", "Floor shadow", [this]() { s_.shadow = !s_.shadow; }).key('h').checked([this]() { return s_.shadow; }).group("Render");
    a.add("render.bounds", "Bounding box", [this]() { s_.bounds = !s_.bounds; }).key('b').checked([this]() { return s_.bounds; }).group("Render");
    a.add("render.axes", "World axes", [this]() { s_.axes = !s_.axes; }).key('A').checked([this]() { return s_.axes; }).group("Render");
    a.add("render.gizmo", "Axis gizmo", [this]() { s_.gizmo = !s_.gizmo; }).key('G').checked([this]() { return s_.gizmo; }).group("Render");
    a.add("render.cull", "Cull back faces", [this]() { s_.cull = !s_.cull; }).key('B').checked([this]() { return s_.cull; }).group("Render");
    a.add("render.objects", "Objects (colours and boxes)", [this]() { s_.objects = !s_.objects; })
        .key('X')
        .checked([this]() { return s_.objects; })
        .group("Render");
    // Slicer preview
    a.add("slice.toggle", "Slicer preview (layers)", [this]() { s_.layers = !s_.layers; })
        .key('L')
        .checked([this]() { return s_.layers; })
        .group("Slice");
    a.add("slice.up", "Next layer", [this]() { stepLayer(1); }).key(k::KeyPageUp).key('}').keyText("PgUp, }").group("Slice");
    a.add("slice.down", "Previous layer", [this]() { stepLayer(-1); }).key(k::KeyPageDown).key('{').keyText("PgDn, {").group("Slice");
    a.add("slice.up10", "10 layers up", [this]() { stepLayer(10); }).key(')').group("Slice");
    a.add("slice.down10", "10 layers down", [this]() { stepLayer(-10); }).key('(').group("Slice");
    a.add("slice.map", "Layer map (the layer from above)", [this]() { s_.layerMap = !s_.layerMap; })
        .key('V')
        .checked([this]() { return s_.layerMap; })
        .group("Slice");
    a.add("slice.first", "First layer", [this]() { setLayer(1); }).key(k::KeyHome).group("Slice");
    a.add("slice.last", "Last layer", [this]() { setLayer(0); }).key(k::KeyEnd).group("Slice");

    // Color
    a.add("color.next", "Next colour mode", [this]() { cycle(s_.color, 8, 1); }).key('c').group("Color");
    a.add("color.prev", "Previous colour mode", [this]() { cycle(s_.color, 8, -1); }).key('C').group("Color");
    for (int i = 0; i < 8; ++i)
        a.add(std::string("color.") + stlx::colorModeName(static_cast<stlx::ColorMode>(i)), kColorLabels[i], [this, i]() { s_.color = i; })
            .checked([this, i]() { return s_.color == i; }).group("Color");
    a.add("material.next", "Next material", [this]() {
         cycle(s_.material, static_cast<int>(materialNames_.size()), 1);
         s_.color = 0;
     }).key('k').group("Color");
    a.add("material.prev", "Previous material", [this]() {
         cycle(s_.material, static_cast<int>(materialNames_.size()), -1);
         s_.color = 0;
     }).key('K').group("Color");
    a.add("colormap.next", "Next colormap", [this]() { cycle(s_.colormap, 6, 1); }).key('j').group("Color");
    a.add("theme.next", "Next theme", [this]() { cycle(s_.theme, static_cast<int>(themeNames_.size()), 1); }).key('t').group("Color");

    // Tools
    a.add("tools.measure", "Measure (click two points)", [this]() {
         view_.measuring = !view_.measuring;
         if (!view_.measuring) view_.clearMeasurement();
         app_.notify(view_.measuring ? "measuring: click two points on the model" : "measuring off", 4);
     }).key('d').checked([this]() { return view_.measuring; }).group("Tools");
    a.add("tools.clear", "Clear the measurement", [this]() { view_.clearMeasurement(); }).key('D').group("Tools");
    a.add("tools.cut", "Cut view", [this]() { s_.clip = !s_.clip; }).key('\\').checked([this]() { return s_.clip; }).group("Tools");
    a.add("tools.cutaxis", "Cut axis", [this]() {
         cycle(s_.clipAxis, 3, 1);
         s_.clip = true;
     }).key('|').label([this]() { return std::string("Cut axis: ") + kAxisLabels[s_.clipAxis]; }).group("Tools");
    a.add("tools.cutback", "Move the cut back", [this]() {
         s_.clip = true;
         s_.clipPos = std::max(0.0, s_.clipPos - 0.02);
     }).key('<').group("Tools");
    a.add("tools.cutfwd", "Move the cut forward", [this]() {
         s_.clip = true;
         s_.clipPos = std::min(1.0, s_.clipPos + 0.02);
     }).key('>').group("Tools");
    a.add("tools.cutflip", "Flip the cut", [this]() { s_.clipFlip = !s_.clipFlip; }).key('F').group("Tools");
    a.add("tools.up", "Up axis", [this]() { applyUpAxis((s_.up + 1) % 3); })
        .key('y').label([this]() { return std::string("Up axis: ") + kUpLabels[s_.up]; }).group("Tools");
    a.add("tools.bed", "Place on the bed", [this]() { placeOnBed(); }).key('p').group("Tools");
    a.add("tools.supports", "Supports", [this]() { s_.supports = !s_.supports; })
        .key('U')
        .checked([this]() { return s_.supports; })
        .group("Tools");
    a.add("tools.supporttype", "Support type: next (normal, tree, resin)", [this]() {
         s_.supportType = (s_.supportType + 1) % 3;
         s_.supports = true;
         app_.notify(std::string("supports: ") + stlx::supportTypeName(static_cast<stlx::SupportType>(s_.supportType)), 3);
     })
        .key('Y')
        .group("Tools");
    a.add("file.savesupports", "Save with supports…", [this]() { saveWithSupports(); }).key('E').group("File");
    a.add("tools.orient", "Best print orientation", [this]() { bestOrientation(); })
        .key('P')
        .label([this]() {
            return orients_.empty() ? std::string("Best print orientation")
                                    : "Next print orientation (" + std::to_string(static_cast<long long>(orientIndex_ + 1)) +
                                          " of " + std::to_string(static_cast<long long>(orients_.size())) + ")";
        })
        .group("Tools");
    a.add("tools.orientundo", "Undo the orientation", [this]() { undoOrientation(); }).group("Tools");
    a.add("tools.repair", "Repair (weld, orient, clean)", [this]() { repairMesh(); }).key('R').group("Tools");
    a.add("tools.overhang", "Show overhangs", [this]() { s_.color = s_.color == 7 ? 0 : 7; })
        .key('O').checked([this]() { return s_.color == 7; }).group("Tools");

    // Help
    a.add("help.keys", "Keys and mouse", [this]() { showHelp(); }).key('?').key(k::KeyF1).keyText("?, F1").group("Help");
    a.add("help.about", "About", [this]() {
         app_.message("About stlview",
                      "stlview " STLX_VERSION " - STL files in the terminal.\n"
                      "STLx (C++11, MIT) on Graphicx.\n"
                      "github.com/solariun/STLx");
     }).group("Help");

    menu_.bar = true;
    menu_.menu("File", {"file.open", "file.browser", "-", "file.next", "file.prev", "file.reload", "file.up", "-", "file.png",
                        "file.screen", "file.save", "file.saveorient", "file.savesupports", "-", "file.quit"});
    menu_.menu("View", {"view.front", "view.back", "view.left", "view.right", "view.top", "view.bottom", "view.iso",
                        "view.isoback", "-", "view.fit", "view.reset", "view.zoomin", "view.zoomout", "view.ortho",
                        "view.rotate", "-", "view.panel", "view.zen", "view.stats"});
    menu_.menu("Render", {"render.shaded", "render.flat", "render.shaded-wire", "render.hidden-line", "render.wireframe",
                          "render.points", "render.xray", "-", "render.pixels", "render.quality", "render.light",
                          "render.brighter", "render.darker", "-", "render.ao", "render.outline", "render.edges", "render.wire",
                          "render.grid", "render.shadow", "render.bounds", "render.axes", "render.gizmo", "render.cull",
                          "render.objects"});
    menu_.menu("Slice", {"slice.toggle", "slice.map", "-", "slice.up", "slice.down", "slice.up10", "slice.down10", "slice.first",
                         "slice.last"});
    menu_.menu("Color", {"color.material", "color.file-colors", "color.normals", "color.height", "color.depth", "color.slope",
                         "color.shells", "color.overhang", "-", "material.next", "material.prev", "colormap.next",
                         "theme.next"});
    menu_.menu("Tools", {"tools.measure", "tools.clear", "-", "tools.cut", "tools.cutaxis", "tools.cutback", "tools.cutfwd",
                         "tools.cutflip", "-", "tools.up", "tools.bed", "tools.repair", "tools.overhang", "-",
                         "tools.orient", "tools.orientundo", "file.saveorient", "-", "tools.supports", "tools.supporttype",
                         "file.savesupports"});
    menu_.menu("Help", {"help.keys", "help.about"});
    menu_.action("view.fit", "Fit");
    menu_.action("render.next", "Mode");
    menu_.action("render.wire", "Wire");
    menu_.action("slice.toggle", "Layers");
    menu_.action("render.objects", "Objects");
    menu_.action("color.next", "Colour");
    menu_.action("material.next", "Material");
    menu_.action("view.rotate", "Spin");
    menu_.action("tools.orient", "Orient");
    menu_.action("tools.supports", "Supports");
    menu_.action("tools.measure", "Measure");
    menu_.action("file.png", "PNG");
}

void Viewer::buildSettingsForm() {
    form_.autoRefresh = true;
    form_.labelWidth = 13;
    form_.section("View", true);
    form_.choice("Render", list(kModeLabels), &s_.mode);
    form_.choice("Pixels", list(kPixelLabels), &s_.pixels);
    form_.slider("Quality", 1, 4, &s_.supersample, 1);
    form_.check("Orthographic", &s_.ortho);
    form_.slider("Field of view", 10.0, 90.0, &s_.fov, 1.0);
    form_.check("Turntable", &s_.autoRotate);
    form_.slider("Spin speed", 5.0, 120.0, &s_.rotateSpeed, 5.0);
    form_.check("Axis gizmo", &s_.gizmo);
    form_.check("Statistics", &s_.stats);
    form_.section("Colour", true);
    form_.choice("Colour mode", list(kColorLabels), &s_.color);
    form_.choice("Material", materialNames_, &s_.material);
    form_.choice("Colormap", list(kMapLabels), &s_.colormap);
    form_.choice("Theme", themeNames_, &s_.theme);
    form_.section("Light", false);
    form_.choice("Rig", list(kLightLabels), &s_.lights);
    form_.slider("Intensity", 0.2, 2.5, &s_.lightIntensity, 0.05);
    form_.slider("Exposure", 0.3, 2.5, &s_.exposure, 0.05);
    form_.check("Occlusion", &s_.ao);
    form_.slider("AO strength", 0.0, 1.0, &s_.aoStrength, 0.05);
    form_.check("Outlines", &s_.outline);
    form_.slider("Smooth angle", 0.0, 180.0, &s_.crease, 5.0);
    form_.section("Scene", false);
    form_.check("Floor grid", &s_.grid);
    form_.check("Shadow", &s_.shadow);
    form_.check("Bounding box", &s_.bounds);
    form_.check("World axes", &s_.axes);
    form_.check("Objects", &s_.objects);
    form_.check("Object colours", &s_.objectColors);
    form_.check("Wireframe", &s_.wire);
    form_.slider("Wire opacity", 0.05, 1.0, &s_.wireOpacity, 0.05);
    form_.check("Edges", &s_.edges);
    form_.slider("Edge angle", 5.0, 90.0, &s_.feature, 1.0);
    form_.check("Cull backs", &s_.cull);
    form_.section("Slicer", false);
    form_.check("Layer view", &s_.layers);
    form_.check("Layer map", &s_.layerMap);
    form_.slider("Layer %", 0.0, 100.0, &s_.layerPos, 0.5);
    form_.slider("Layer height", 0.04, 1.0, &s_.layerHeight, 0.02);
    form_.section("Supports", false);
    form_.check("Show supports", &s_.supports);
    {
        std::vector<std::string> types;
        types.push_back("Normal");
        types.push_back("Tree");
        types.push_back("Resin");
        form_.choice("Type", types, &s_.supportType);
    }
    form_.slider("Overhang angle", 20.0, 80.0, &s_.supAngle, 1);
    form_.slider("Spacing", 0.5, 10.0, &s_.supSpacing, 0.1);
    form_.slider("Diameter", 0.2, 5.0, &s_.supDiameter, 0.1);
    form_.slider("Tip diameter", 0.1, 2.0, &s_.supTip, 0.05);
    form_.slider("Tip length", 0.0, 5.0, &s_.supTipLength, 0.1);
    form_.slider("Gap (top Z)", 0.0, 1.0, &s_.supGap, 0.05);
    form_.slider("Elevation", 0.0, 20.0, &s_.supElevation, 0.5);
    form_.check("Raft", &s_.raft);
    form_.slider("Raft thickness", 0.2, 5.0, &s_.raftThickness, 0.1);
    form_.check("Plate only", &s_.plateOnly);
    form_.check("Braces", &s_.braces);
    form_.check("Islands", &s_.islands);
    form_.button("Save with supports", [this]() { saveWithSupports(); });
    form_.section("Cut", false);
    form_.check("Cut view", &s_.clip);
    form_.choice("Axis", list(kAxisLabels), &s_.clipAxis);
    form_.slider("Position", 0.0, 1.0, &s_.clipPos, 0.01);
    form_.check("Flip side", &s_.clipFlip);
    form_.section("Model", false);
    form_.choice("Up axis", list(kUpLabels), &s_.up);
    form_.slider("Overhang", 10.0, 80.0, &s_.overhang, 1.0);
    form_.button("Repair", [this]() { repairMesh(); });
    form_.button("On bed", [this]() { placeOnBed(); });
    form_.button("Orient", [this]() { bestOrientation(); });
    form_.button("Undo turn", [this]() { undoOrientation(); });
    form_.button("Save to file", [this]() { saveToFile(); });
    form_.button("PNG", [this]() { exportPng(); });
    form_.button("Save STL", [this]() { exportStl(); });
    form_.onFieldChange = [this](const std::string& label) {
        if (label == "Up axis") {
            int want = s_.up;
            s_.up = appliedUp_;
            applyUpAxis(want);
        }
    };
}

void Viewer::buildLayout() {
    Layout browserPane = framed(browserPanel_, column().add(browserHeader_, fixed(1)).add(browser_, flex()));
    browserPane.showIf([this]() { return s_.showBrowser; });
    Layout side = split(panelSplit_, framed(infoPanel_, info_), framed(settingsPanel_, form_));
    side.showIf([this]() { return s_.showPanel; });
    app_.setLayout(column()
                       .add(menu_, fit())
                       .add(split(leftSplit_, browserPane, split(rightSplit_, row().add(view_, flex()).add(gauge_, fixed(16)), side)), flex())
                       .add(status_, fixed(1)));
    app_.add(map_);  // over the view (placed by sync)
}

// ------------------------------------------------------------------- jobs --

bool Viewer::busy() const { return job_ && !job_->done.load(); }

void Viewer::waitIdle() {
    while (job_ || !pending_.empty()) {
        if (job_ && job_->thread.joinable()) job_->thread.join();
        finishJob();
    }
}

void Viewer::startJob(const std::string& label, std::function<void(Job&)> work) {
    if (job_) return;  // one at a time (open() queues files)
    job_.reset(new Job);
    job_->label = label;
    job_->up = s_.up;
    Job* j = job_.get();
    j->thread = std::thread([j, work]() {
        double t0 = nowSeconds();
        try {
            work(*j);
        } catch (const std::exception& e) {
            j->error = e.what();
            j->mesh.reset();
        } catch (...) {
            j->error = "out of memory";
            j->mesh.reset();
        }
        j->ms = (nowSeconds() - t0) * 1000;
        j->done = true;
    });
}

void Viewer::finishJob() {
    if (!job_ || !job_->done.load()) {
        if (!job_ && !pending_.empty()) {
            std::string p = pending_;
            pending_.clear();
            open(p);
        }
        return;
    }
    if (job_->thread.joinable()) job_->thread.join();
    std::unique_ptr<Job> j(job_.release());
    if (!j->error.empty() || !j->mesh) {
        loadError_ = j->error.empty() ? "failed" : j->error;
        app_.notify(loadError_, 8, Tone::Bad);
    } else {
        mesh_.reset(j->mesh.release());
        stats_ = j->stats;
        if (j->newFile) {
            path_ = j->path;
            fileInfo_ = j->info;
            loadMs_ = j->ms;
            label_ = mesh_->name;
            browser_.setCurrent(path_);
            loadError_.clear();
            appliedUp_ = j->up;
        }
        if (j->orient) {
            if (orients_.empty()) colorBeforeOrient_ = s_.color;
            orients_ = j->orients;
            orientIndex_ = j->orientIndex;
            if (j->base) orientBase_.reset(j->base.release());
            s_.color = 7;  // overhangs in colour: what would need support
        } else {
            clearOrientation();
        }
        highlight_ = -1;
        pickText_.clear();
        if (j->orient) {
            // A lower view than usual: the model's sides and the red
            // support footprint on the bed both show.
            view_.camera.setView(stlx::View::Iso);
            view_.camera.pitch = 22;
        }
        view_.setMesh(mesh_.get(), j->reframe);
        updateInfo();
        if (j->newFile)
            app_.notify(baseName() + ": " + count(stats_.triangles) + " triangles in " + fmt("%.0f ms", j->ms), 4, Tone::Good);
        else if (j->orient)
            app_.notify(j->label + "  (P: next, Save position to file: W)", 6, Tone::Good);
        else
            app_.notify(j->label + " done", 3, Tone::Good);
    }
    if (!pending_.empty()) {
        std::string p = pending_;
        pending_.clear();
        open(p);
    }
}

void Viewer::open(const std::string& pathIn) {
    std::string path = absolutePath(pathIn);
    struct stat st;
    if (::stat(path.c_str(), &st) != 0) {
        app_.notify(pathIn + ": not found", 6, Tone::Bad);
        return;
    }
    if (S_ISDIR(st.st_mode)) {
        setBrowserRoot(path);
        s_.showBrowser = true;
        app_.focus(browser_);
        return;
    }
    if (job_) {
        pending_ = path;  // the newest request wins
        return;
    }
    // Browse the file's folder if it is not under the browser's root.
    if (browser_.rootDir().empty() || path.compare(0, browser_.rootDir().size() + 1, browser_.rootDir() + "/") != 0) {
        size_t s = path.find_last_of('/');
        setBrowserRoot(s == std::string::npos ? std::string(".") : (s == 0 ? std::string("/") : path.substr(0, s)));
    }
    browser_.setCurrent(path);
    int up = s_.up;
    float overhang = static_cast<float>(s_.overhang);
    startJob("loading " + path, [path, up, overhang](Job& j) {
        j.path = path;
        j.newFile = true;
        j.reframe = true;
        j.up = up;
        j.mesh.reset(new stlx::Mesh);
        if (!stlx::loadStl(path, *j.mesh, j.error, stlx::LoadOptions(), &j.info)) {
            j.mesh.reset();
            return;
        }
        if (up) j.mesh->transform(upRotation(up));
        stlx::AnalyzeOptions ao;
        ao.overhangDegrees = overhang;
        j.stats = stlx::analyze(*j.mesh, ao, &j.mesh->objectOf);
    });
}

void Viewer::show(const stlx::Mesh& m, const std::string& label) {
    waitIdle();
    clearOrientation();
    mesh_.reset(new stlx::Mesh(m));
    if (mesh_->name.empty()) mesh_->name = label;
    stlx::AnalyzeOptions ao;
    ao.overhangDegrees = static_cast<float>(s_.overhang);
    stats_ = stlx::analyze(*mesh_, ao, &mesh_->objectOf);
    path_.clear();
    fileInfo_ = stlx::StlInfo();
    label_ = label;
    appliedUp_ = 0;
    view_.setMesh(mesh_.get(), true);
    updateInfo();
}

void Viewer::setBrowserRoot(const std::string& dir) {
    browser_.scan(dir, path_);
    std::string head = browser_.rootDir();
    // The home directory as ~ (shorter, and no user name on screenshots).
    const char* home = std::getenv("HOME");
    if (home && *home && head.compare(0, std::strlen(home), home) == 0 &&
        (head.size() == std::strlen(home) || head[std::strlen(home)] == '/'))
        head = "~" + head.substr(std::strlen(home));
    browserHeader_.setText(head + "  (" + count(browser_.fileCount()) + (browser_.truncated() ? "+" : "") + ")");
}

void Viewer::applyUpAxis(int newUp) {
    if (newUp == appliedUp_ || !mesh_) {
        s_.up = newUp;
        appliedUp_ = mesh_ ? appliedUp_ : newUp;
        return;
    }
    if (job_) return;
    int old = appliedUp_;
    s_.up = newUp;
    stlx::Mesh copy(*mesh_);
    float overhang = static_cast<float>(s_.overhang);
    startJob("up axis", [copy, old, newUp, overhang](Job& j) mutable {
        stlx::Mat4 m = upRotation(newUp) * upRotation(old).inverse();
        copy.transform(m);
        j.mesh.reset(new stlx::Mesh(copy));
        stlx::AnalyzeOptions ao;
        ao.overhangDegrees = overhang;
        j.stats = stlx::analyze(*j.mesh, ao, &j.mesh->objectOf);
        j.reframe = true;
    });
    job_->up = newUp;
    appliedUp_ = newUp;
}

void Viewer::repairMesh() {
    if (!mesh_ || job_) return;
    stlx::Mesh copy(*mesh_);
    float overhang = static_cast<float>(s_.overhang);
    startJob("repair", [copy, overhang](Job& j) mutable {
        float tol = copy.bounds().diagonal() * 1e-6f;
        stlx::RepairReport r = stlx::repair(copy, tol);
        j.mesh.reset(new stlx::Mesh(copy));
        stlx::AnalyzeOptions ao;
        ao.overhangDegrees = overhang;
        j.stats = stlx::analyze(*j.mesh, ao, &j.mesh->objectOf);
        j.label = "repair: " + r.summary();
        j.reframe = false;
    });
}

void Viewer::placeOnBed() {
    if (!mesh_ || job_) return;
    stlx::Mesh copy(*mesh_);
    float overhang = static_cast<float>(s_.overhang);
    startJob("placed on the bed", [copy, overhang](Job& j) mutable {
        copy.placeOnBed();
        j.mesh.reset(new stlx::Mesh(copy));
        stlx::AnalyzeOptions ao;
        ao.overhangDegrees = overhang;
        j.stats = stlx::analyze(*j.mesh, ao, &j.mesh->objectOf);
        j.reframe = true;
    });
}

// ----------------------------------------------------------- slicer view --

void Viewer::setLayer(int index) {
    if (!mesh_ || mesh_->empty()) return;
    s_.layers = true;
    float h = static_cast<float>(s_.layerHeight > 0 ? s_.layerHeight : 0.2);
    stlx::LayerInfo li = stlx::layerAt(shown()->bounds(), h, index);
    s_.layerPos = li.index * 100.0 / li.count;
    s_.layer = 0;
}

void Viewer::stepLayer(int delta) {
    if (!mesh_ || mesh_->empty()) return;
    if (!s_.layers) {  // the first step turns the preview on, at the last layer
        s_.layers = true;
        s_.layerPos = 100;
        return;
    }
    sync();
    setLayer(std::max(1, std::min(layer_.count, layer_.index + delta)));
}

// ------------------------------------------------------ print orientation --

namespace {

std::string describe(const std::vector<stlx::PrintOrientation>& list, int i) {
    const stlx::PrintOrientation& o = list[static_cast<size_t>(i)];
    return "print orientation " + std::to_string(static_cast<long long>(i + 1)) + " of " +
           std::to_string(static_cast<long long>(list.size())) +
           fmt(": support %.1f %%", o.overhangShare * 100) + fmt(", on the bed %.1f", o.contactArea) +
           fmt(", height %.1f", o.height);
}

}  // namespace

void Viewer::clearOrientation() {
    // Overhang colours turned on by the preview go back to what they were.
    if (!orients_.empty() && s_.color == 7) s_.color = colorBeforeOrient_;
    orients_.clear();
    orientIndex_ = 0;
    orientBase_.reset();
}

void Viewer::bestOrientation() {
    if (!mesh_ || job_) return;
    if (!orients_.empty()) {  // shown already: the next choice
        applyOrientation((orientIndex_ + 1) % static_cast<int>(orients_.size()));
        return;
    }
    stlx::Mesh copy(*mesh_);
    float overhang = static_cast<float>(s_.overhang);
    startJob("finding the print orientation", [copy, overhang](Job& j) mutable {
        stlx::OrientOptions oo;
        oo.overhangDegrees = overhang;
        j.orients = stlx::findPrintOrientations(copy, oo);
        if (j.orients.empty()) {
            j.error = "nothing to orient";
            return;
        }
        j.base.reset(new stlx::Mesh(copy));
        stlx::orientForPrint(copy, j.orients[0]);
        j.mesh.reset(new stlx::Mesh(copy));
        stlx::AnalyzeOptions ao;
        ao.overhangDegrees = overhang;
        j.stats = stlx::analyze(*j.mesh, ao, &j.mesh->objectOf);
        j.orient = true;
        j.orientIndex = 0;
        j.reframe = true;
        j.label = describe(j.orients, 0);
    });
}

void Viewer::applyOrientation(int index) {
    if (!orientBase_ || job_ || index < 0 || index >= static_cast<int>(orients_.size())) return;
    stlx::Mesh copy(*orientBase_);
    std::vector<stlx::PrintOrientation> list = orients_;
    float overhang = static_cast<float>(s_.overhang);
    startJob("turning the model", [copy, list, index, overhang](Job& j) mutable {
        stlx::orientForPrint(copy, list[static_cast<size_t>(index)]);
        j.mesh.reset(new stlx::Mesh(copy));
        stlx::AnalyzeOptions ao;
        ao.overhangDegrees = overhang;
        j.stats = stlx::analyze(*j.mesh, ao, &j.mesh->objectOf);
        j.orient = true;
        j.orients = list;
        j.orientIndex = index;
        j.reframe = true;
        j.label = describe(list, index);
    });
}

void Viewer::undoOrientation() {
    if (!orientBase_ || job_) return;
    stlx::Mesh copy(*orientBase_);
    float overhang = static_cast<float>(s_.overhang);
    s_.color = colorBeforeOrient_;
    startJob("orientation undone", [copy, overhang](Job& j) mutable {
        j.mesh.reset(new stlx::Mesh(copy));
        stlx::AnalyzeOptions ao;
        ao.overhangDegrees = overhang;
        j.stats = stlx::analyze(*j.mesh, ao, &j.mesh->objectOf);
        j.reframe = true;
    });
}

bool Viewer::writeOpenFile(std::string& error) {
    if (!mesh_ || path_.empty()) {
        error = "not from a file: use Save STL as";
        return false;
    }
    stlx::StlFormat f = fileInfo_.format == stlx::StlFormat::Ascii ? stlx::StlFormat::Ascii : stlx::StlFormat::Binary;
    if (!stlx::saveStl(path_, *mesh_, f, error)) return false;
    // The file now holds the model as shown.
    clearOrientation();
    s_.up = appliedUp_ = 0;
    struct stat st;
    if (::stat(path_.c_str(), &st) == 0) fileInfo_.fileSize = static_cast<std::uint64_t>(st.st_size);
    updateInfo();
    return true;
}

void Viewer::saveToFile() {
    if (!mesh_ || job_) return;
    if (path_.empty()) {
        app_.notify("not from a file: use Save STL as", 5, Tone::Warn);
        return;
    }
    std::string name = path_.substr(path_.find_last_of('/') + 1);
    app_.confirm("Save position to file",
                 "Write the model as shown (turned and on the bed) into\n" + name +
                     "?\nIts current position in the file is replaced.",
                 [this, name]() {
                     std::string err;
                     if (writeOpenFile(err))
                         app_.notify("saved the position to " + name, 5, Tone::Good);
                     else
                         app_.notify(err, 8, Tone::Bad);
                 },
                 "Save", "Cancel");
}

// ----------------------------------------------------------------- export --

std::string Viewer::baseName() const {
    std::string n = path_.empty() ? label_ : path_;
    size_t s = n.find_last_of('/');
    if (s != std::string::npos) n = n.substr(s + 1);
    size_t d = n.find_last_of('.');
    if (d != std::string::npos && d > 0) n = n.substr(0, d);
    return n.empty() ? std::string("model") : n;
}

void Viewer::exportPng() {
    if (!mesh_) return;
    app_.ask("Export picture", "PNG file (1920 x 1080, 3x supersampled)", baseName() + ".png", [this](const std::string& p) {
        gfx::Image img = view_.renderImage(1920, 1080, 3);
        std::string err;
        if (gfx::savePng(p, img, err))
            app_.notify("saved " + p, 5, Tone::Good);
        else
            app_.notify(err, 8, Tone::Bad);
    });
}

void Viewer::screenshot() {
    app_.ask("Save screen", "PNG file", baseName() + "-screen.png", [this](const std::string& p) {
        std::string err;
        // After the dialog closes: the next frame shows the view again.
        app_.after(0.15, [this, p]() {
            std::string e;
            if (gfx::ui::saveScreenshot(app_, p, e))
                app_.notify("saved " + p, 5, Tone::Good);
            else
                app_.notify(e, 8, Tone::Bad);
        });
    });
}

void Viewer::exportStl() {
    if (!mesh_) return;
    app_.ask("Save STL", "file (.stl binary; end in .ascii.stl for text)", baseName() + "-stlx.stl", [this](const std::string& p) {
        bool ascii = p.size() > 10 && p.compare(p.size() - 10, 10, ".ascii.stl") == 0;
        std::string err;
        if (stlx::saveStl(p, *mesh_, ascii ? stlx::StlFormat::Ascii : stlx::StlFormat::Binary, err))
            app_.notify("saved " + p, 5, Tone::Good);
        else
            app_.notify(err, 8, Tone::Bad);
    });
}

void Viewer::showHelp() {
    help_.clear();
    help_.appendLine("[b]Mouse[/b]");
    help_.appendLine("  left drag        orbit");
    help_.appendLine("  right drag       pan (also Shift + left drag)");
    help_.appendLine("  wheel            zoom");
    help_.appendLine("  click            pick a triangle (and measure with d)");
    help_.appendLine("  double click     orbit round the point clicked");
    help_.appendLine("  drag a bar       resize the panels");
    help_.appendLine("");
    help_.appendLine("[b]3D view keys[/b] (while it has the focus)");
    help_.appendLine("  arrows           orbit       Shift+arrows   pan");
    help_.appendLine("  + / -            zoom        [ / ]          roll");
    help_.appendLine("  Tab              next panel  Esc            back to the view");
    help_.appendLine("");
    std::string keys = app_.actions().helpText(16);
    help_.append(gfx::ui::escapeRich(keys));
    gfx::Rect scr = app_.screen();
    int w = std::min(scr.width - 4, 78), h = std::min(scr.height - 2, 44);
    help_.bounds = centered(scr, w, h);
    app_.openPopup(help_, false);
    // scrollTo counts the rows of the last draw: after the first one.
    app_.after(0.01, [this]() { help_.scrollTo(0); });
    app_.focus(help_);
    helpOpen_ = true;
}

// ------------------------------------------------------------------ frame --

void Viewer::sync() {
    stlx::RenderOptions& o = view_.options;
    o.mode = static_cast<stlx::RenderMode>(s_.mode);
    o.colorMode = static_cast<stlx::ColorMode>(s_.color);
    o.colormap = static_cast<stlx::Colormap>(s_.colormap);
    if (s_.material >= 0 && s_.material < static_cast<int>(materialNames_.size()) && o.material.name != materialNames_[s_.material])
        stlx::findMaterial(materialNames_[s_.material], o.material);
    o.lights = static_cast<stlx::LightRig>(s_.lights);
    o.lightIntensity = static_cast<float>(s_.lightIntensity);
    o.exposure = static_cast<float>(s_.exposure);
    o.creaseAngle = static_cast<float>(s_.crease);
    o.featureAngle = static_cast<float>(s_.feature);
    o.overhangAngle = static_cast<float>(s_.overhang);
    o.ambientOcclusion = s_.ao;
    o.aoStrength = static_cast<float>(s_.aoStrength);
    o.outline = s_.outline;
    o.showEdges = s_.edges;
    o.showWireframe = s_.wire;
    o.showObjects = s_.objects;
    o.colorObjects = s_.objectColors;
    // Supports: the view shows the model on them when they are ready.
    updateSupports();
    if (s_.supports != lastSupportsOn_) {
        lastSupportsOn_ = s_.supports;
        updateInfo();
    }
    {
        const stlx::Mesh* want = shown();
        if (view_.mesh() != want) view_.setMesh(want, false);
        o.highlightGroup = supportsShown() && supported_->hasGroups() ? static_cast<int>(supported_->groupNames.size() - 1) : -1;
    }
    o.layerPreview = false;
    gauge_.visible = false;
    map_.visible = false;
    if (s_.layers && mesh_ && !mesh_->empty()) {
        const stlx::Mesh* lm = shown();  // layers of what will be printed, supports too
        float h = static_cast<float>(s_.layerHeight > 0 ? s_.layerHeight : 0.2);
        stlx::Box3 b = lm->bounds();
        int n = stlx::layerAt(b, h, 0).count;
        if (s_.layer > 0) {  // a layer asked for by number (command line)
            s_.layerPos = std::min(100.0, s_.layer * 100.0 / n);
            s_.layer = 0;
        }
        int idx = static_cast<int>(std::ceil(std::max(0.0, std::min(100.0, s_.layerPos)) / 100.0 * n - 1e-6));
        layer_ = stlx::layerAt(b, h, std::max(1, idx));
        gauge_.visible = true;
        gauge_.color = stlx::toRgb(o.layerColor);
        gauge_.setRange(layer_.count, b.min.z, h, b.max.z);
        gauge_.setValue(layer_.index);
        if (profileMesh_ != lm || profileRev_ != lm->revision() || profileH_ != h) {
            gauge_.profile = stlx::layerAreas(*lm, h);
            profileMesh_ = lm;
            profileRev_ = lm->revision();
            profileH_ = h;
        }
        // The layer from above, in a box at the top right of the view.
        // The view's bounds are from the last layout: take off the gauge's
        // width if it was not shown yet (it is from this frame on).
        gfx::Rect vb = view_.bounds;
        if (gauge_.bounds.width <= 0) vb.width = std::max(0, vb.width - 16);
        map_.show(lm, layer_.top, h);
        map_.pixelMode = view_.pixelMode;
        map_.style.fill = o.layerColor;
        map_.title = " layer " + std::to_string(static_cast<long long>(layer_.index)) + " · z " + fmt("%.2f ", layer_.top);
        if (s_.layerMap && vb.width >= 48 && vb.height >= 14) {
            gfx::ui::Extent e = map_.sizeFor(std::max(8, std::min(22, vb.height * 2 / 5)), vb.width / 2);
            map_.bounds = gfx::rect(vb.x + vb.width - e.width - 1, vb.y + 1, e.width, e.height);
            map_.visible = true;
        }
        o.layerPreview = true;
        o.layerHeight = h;
        o.layerZ = layer_.top;
    }
    o.wireOpacity = static_cast<float>(s_.wireOpacity);
    o.showGrid = s_.grid;
    o.showShadow = s_.shadow;
    o.showBounds = s_.bounds;
    o.showAxes = s_.axes;
    o.cullBackFaces = s_.cull;
    o.clip = s_.clip;
    o.clipAxis = s_.clipAxis;
    o.clipPosition = static_cast<float>(s_.clipPos);
    o.clipFlip = s_.clipFlip;
    o.highlight = highlight_;
    view_.pixelMode = kPixelModes[((s_.pixels % 5) + 5) % 5];
    view_.supersample = s_.supersample;
    view_.camera.orthographic = s_.ortho;
    view_.camera.fovY = static_cast<float>(s_.fov);
    view_.autoRotate = s_.autoRotate;
    view_.autoRotateSpeed = static_cast<float>(s_.rotateSpeed);
    view_.showGizmo = s_.gizmo;
    view_.showStats = s_.stats;
    if (s_.theme >= 0 && s_.theme < static_cast<int>(themeNames_.size()) && app_.theme().name != themeNames_[s_.theme])
        app_.setTheme(gfx::theme(themeNames_[s_.theme]));
}

void Viewer::updateInfo() {
    info_.clear();
    if (!mesh_) {
        info_.add("", loadError_.empty() ? "no model: pick one in the browser" : loadError_, loadError_.empty() ? Tone::Normal : Tone::Bad);
        return;
    }
    const stlx::MeshStats& s = stats_;
    info_.heading(baseName());
    if (!path_.empty()) {
        info_.add("Format", std::string(stlx::formatName(fileInfo_.format)) + ", " + humanSize(fileInfo_.fileSize));
        info_.add("Loaded", fmt("%.0f ms", loadMs_));
    }
    info_.add("Triangles", count(s.triangles));
    info_.add("Vertices", count(s.vertices));
    info_.add("Size", fmtVec(s.size));
    info_.add("Volume", fmt("%.2f", std::fabs(s.volume)));
    info_.add("Area", fmt("%.2f", s.surfaceArea));
    if (s_.supports) {
        if (supportsShown()) {
            std::string v = std::string(stlx::supportTypeName(supFor_.type)) + ": " + count(supInfo_.points) + " points, " +
                            count(supInfo_.pillars) + (supFor_.type == stlx::SupportType::Tree ? " trunks" : " pillars") +
                            fmt(", %.0f mm3", supInfo_.volume);
            info_.add("Supports", v);
            if (supInfo_.lift.z > 0) info_.add("Lifted", fmt("%.2f", supInfo_.lift.z) + (supFor_.raft ? " (raft)" : ""));
        } else {
            info_.add("Supports", "working…");
        }
    }
    info_.add("Objects", count(s.objects) + (s.smallObjects ? " (" + count(s.smallObjects) + " tiny)" : std::string()));
    if (mesh_->hasGroups()) {
        std::string names;
        for (size_t g = 0; g < mesh_->groupNames.size(); ++g)
            names += (g ? ", " : "") + (mesh_->groupNames[g].empty() ? std::string("(unnamed)") : mesh_->groupNames[g]);
        info_.add("Groups", count(mesh_->groupNames.size()) + ": " + names);
    }
    bool good = s.watertight && s.consistent && s.outward;
    info_.add("Mesh", s.verdict(), good ? Tone::Good : Tone::Warn);
    if (s.genus >= 0) info_.add("Genus", std::to_string(static_cast<long long>(s.genus)));
    if (s.flippedNormals) info_.add("Bad normals", count(s.flippedNormals), Tone::Warn);
    if (s.degenerate) info_.add("Degenerate", count(s.degenerate), Tone::Warn);
    double pct = s.surfaceArea > 0 ? s.overhangArea / s.surfaceArea * 100 : 0;
    info_.add("Overhang", fmt("%.1f %%", pct) + fmt(" > %.0f°", s.overhangDegrees), pct > 10 ? Tone::Warn : Tone::Normal);
    if (!orients_.empty()) {
        const stlx::PrintOrientation& o = orients_[static_cast<size_t>(orientIndex_)];
        info_.add("Print", "choice " + std::to_string(static_cast<long long>(orientIndex_ + 1)) + " of " +
                               std::to_string(static_cast<long long>(orients_.size())),
                  Tone::Good);
        info_.add("Support", fmt("%.1f %% of the surface", o.overhangShare * 100), o.overhangShare > 0.1 ? Tone::Warn : Tone::Normal);
        info_.add("On the bed", fmt("%.1f", o.contactArea), o.contactArea > 0 ? Tone::Normal : Tone::Warn);
    }
    info_.add("Centre", fmtVec(s.centerOfMass, 1));
    info_.add("Min", fmtVec(s.bounds.min, 1));
    info_.add("Max", fmtVec(s.bounds.max, 1));
    if (fileInfo_.colored) info_.add("Colours", "per facet", Tone::Good);
}

void Viewer::updateStatus() {
    status_.clear();
    static const char* spin[] = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
    if (job_) {
        status_.addLeft(std::string(spin[(frame_ / 2) % 10]) + " " + job_->label, app_.theme().accentText, app_.theme().accent);
    } else {
        status_.addLeft(mesh_ ? baseName() : std::string("stlview"));
    }
    if (!pickText_.empty()) status_.addLeft(pickText_);
    if (s_.layers && mesh_)
        status_.addRight("layer " + std::to_string(static_cast<long long>(layer_.index)) + "/" +
                             std::to_string(static_cast<long long>(layer_.count)) + fmt("  z %.2f", layer_.top),
                         app_.theme().accentText, app_.theme().accent);
    status_.addRight(kModeLabels[s_.mode]);
    status_.addRight(s_.color == 0 ? materialNames_[s_.material] : std::string(kColorLabels[s_.color]));
    status_.addRight(kPixelLabels[s_.pixels]);
    if (mesh_) status_.addRight(fmt("%.0f ms", view_.stats().milliseconds));
    status_.addRight("? help");
}

void Viewer::tick() {
    ++frame_;
    finishJob();
    sync();
    updateStatus();
    // Titles follow the state.
    browserPanel_.setTitle(" Models ");
    settingsPanel_.setTitle(view_.measuring ? " Settings · measuring " : " Settings ");
}

int Viewer::run(int fps) {
    app_.run(fps, [this]() { tick(); });
    return 0;
}

}  // namespace stlview

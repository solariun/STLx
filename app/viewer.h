// ============================================================================
//  stlview - the STLx terminal viewer.  C++11.  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   app/viewer.h
//
//  Viewer: the whole interactive program, built from Graphicx widgets and
//  the STLx MeshView:
//
//   ┌ menu bar: File View Render Color Tools Help ─────────────────────────┐
//   │ STL browser │            3D view (MeshView)          │ Model info    │
//   │ (tree)      │                                        │ Settings form │
//   └ status: file · mode · colour · triangles · render ms · pick ─────────┘
//
//  Every key is also a menu item (Graphicx actions), panels are resized by
//  dragging their splitters and toggled with F2 / F3 / F11.  Files load
//  and are analysed on a background thread, so the interface never stops,
//  even for files of millions of triangles.
//
//  The variables below are the settings' single source of truth: keys,
//  menus and the settings form all change them, and sync() copies them
//  into the MeshView before each frame.
// ============================================================================
#ifndef STLVIEW_VIEWER_H
#define STLVIEW_VIEWER_H

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <graphicx/tui.h>
#include <stlx/gfx/gfx.h>
#include <stlx/orient.h>

#include "browser.h"

namespace stlview {

struct Settings {
    Settings();
    int mode, color, material, colormap, lights, pixels, clipAxis, up, theme;
    double lightIntensity, exposure, crease, feature, overhang, clipPos, aoStrength, fov, rotateSpeed, wireOpacity, layerHeight, layerPos;  // layerPos: 0..100 % of the height
    int layer;  // slicer preview: the layer shown, 1 = the first (clamped to the count; 0 = the last)
    int supersample;
    bool layers, objects;  // slicer preview; object / group boxes
    bool objectColors;     // with objects: each object in its own colour
    bool layerMap;         // while slicing: the layer from above in a box at the top of the view
    // Supports (stlx::generateSupports): shown with the model, saved with it on request.
    bool supports;
    int supportType;       // stlx::SupportType: 0 normal, 1 tree, 2 resin
    double supAngle, supSpacing, supDiameter, supTip, supTipLength, supGap, supElevation, raftThickness;
    bool raft, plateOnly, braces, islands;
    // Loads a type's preset values into the support settings.
    void supportPreset(int type);
    stlx::SupportOptions supportOptions() const;
    bool ao, outline, edges, wire, grid, shadow, bounds, axes, gizmo, cull, clip, clipFlip, ortho, autoRotate, stats;
    bool showBrowser, showPanel;
};

class Viewer {
public:
    explicit Viewer(const Settings& settings = Settings());
    ~Viewer();

    gfx::ui::App& app() { return app_; }
    stlx::MeshView& view() { return view_; }
    FileBrowser& browser() { return browser_; }
    Settings& settings() { return s_; }
    const stlx::Mesh* mesh() const { return mesh_.get(); }
    const stlx::MeshStats& stats() const { return stats_; }

    // Opens a file (background load); a directory goes to the browser.
    void open(const std::string& path);
    // Shows a mesh built by the program (a primitive, a test mesh).
    void show(const stlx::Mesh& mesh, const std::string& label);
    void setBrowserRoot(const std::string& dir);
    // True while a file loads or a mesh is re-analysed.
    bool busy() const;
    // Waits for the background job (tests, the command line).
    void waitIdle();

    // One frame's bookkeeping (finished loads, settings into the view,
    // status bar); App::run calls it before every frame.
    void tick();
    int run(int fps = 30);

    // Print orientation: the ranked choices found by "tools.orient" (empty
    // when none is shown) and the one shown.
    const std::vector<stlx::PrintOrientation>& orientations() const { return orients_; }
    int orientationIndex() const { return orientIndex_; }
    // The slicer preview's current layer (valid while settings().layers).
    const stlx::LayerInfo& layer() const { return layer_; }
    stlx::LayerGauge& gauge() { return gauge_; }
    // The model with its supports (while shown), and the last result.
    const stlx::Mesh* supported() const { return supportsShown() ? supported_.get() : 0; }
    const stlx::SupportResult& supportInfo() const { return supInfo_; }
    bool supportsBusy() const { return supTask_ != nullptr; }
    // Waits for the supports being made and shows them (tests, scripts).
    void waitForSupports();
    stlx::LayerMap& layerMap() { return map_; }
    // Writes the model as shown into the file it came from (its format
    // kept); "file.saveorient" asks first, then calls this.
    bool writeOpenFile(std::string& error);

    // Actions by id (the same as the menus run): "view.front", "render.next"...
    bool trigger(const std::string& id) { return app_.trigger(id); }

private:
    struct Job;
    struct SupportTask;
    void buildActions();
    void buildLayout();
    void buildSettingsForm();
    void sync();
    void updateInfo();
    void updateStatus();
    void startJob(const std::string& label, std::function<void(Job&)> work);
    void finishJob();
    void cycle(int& value, int count, int step);
    void exportPng();
    void exportStl();
    void screenshot();
    void showHelp();
    void applyUpAxis(int newUp);
    void repairMesh();
    void placeOnBed();
    void bestOrientation();
    void applyOrientation(int index);
    void undoOrientation();
    void clearOrientation();
    void saveToFile();
    void stepLayer(int delta);
    void setLayer(int index);
    std::string baseName() const;

    Settings s_;
    gfx::ui::App app_;
    gfx::ui::Toolbar menu_;
    FileBrowser browser_;
    gfx::ui::Panel browserPanel_, infoPanel_, settingsPanel_;
    gfx::ui::Label browserHeader_;
    stlx::MeshView view_;
    stlx::LayerGauge gauge_;  // beside the view while the slicer preview is on
    stlx::LayerMap map_;      // the layer from above, over the top of the view
    const stlx::Mesh* profileMesh_ = nullptr;  // what gauge_.profile was measured on
    std::uint64_t profileRev_ = 0;
    double profileH_ = 0;
    gfx::ui::KeyValue info_;
    gfx::ui::Form form_;
    gfx::ui::StatusBar status_;
    gfx::ui::Splitter leftSplit_, rightSplit_, panelSplit_;
    gfx::ui::TextView help_;
    bool helpOpen_;
    std::int64_t highlight_;
    unsigned frame_;

    std::unique_ptr<stlx::Mesh> mesh_;
    stlx::MeshStats stats_;
    stlx::StlInfo fileInfo_;
    std::string path_, label_, loadError_;
    double loadMs_;
    std::string pickText_;
    int appliedUp_;
    std::vector<stlx::PrintOrientation> orients_;
    int orientIndex_, colorBeforeOrient_;
    std::unique_ptr<stlx::Mesh> orientBase_;  // the mesh before it was turned
    stlx::LayerInfo layer_;  // the slicer preview's layer (when on)

    std::unique_ptr<Job> job_;
    // Supports: worked out in the background whenever the model or the
    // options change; the view shows the model lifted onto them.
    std::unique_ptr<SupportTask> supTask_;
    std::unique_ptr<stlx::Mesh> supported_;  // model + supports (withSupports)
    stlx::SupportResult supInfo_;            // counts (its mesh emptied)
    stlx::SupportOptions supFor_;            // what supported_ was made with
    const stlx::Mesh* supMesh_ = nullptr;    // ... and from which mesh and revision
    std::uint64_t supRev_ = 0;
    int lastSupportType_ = 0;
    bool lastSupportsOn_ = false;  // the info panel follows the switch
    void updateSupports();
    bool supportsShown() const;
    void saveWithSupports();
    // The mesh in the view: the model, or the model on its supports.
    const stlx::Mesh* shown() const;
    std::string pending_;
    std::vector<std::string> materialNames_, themeNames_;
};

}  // namespace stlview

#endif

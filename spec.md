# STLx — Specification (SDD), v1.6.0

**What it is.** STLx is a C++11 library with no dependencies that loads, checks, repairs and renders STL meshes,
plus **stlview**, a full terminal application built on it and on [Graphicx](https://github.com/solariun/Graphicx):
a file browser of every STL below a folder, an interactive 3D view (mouse orbit / pan / zoom, seven render modes,
eight colour modes, fourteen materials, four light rigs, five terminal pixel modes), model analysis, cut views,
measuring, repair, and PNG / STL export. Every core function lives in the library so any program can reuse it;
the terminal parts are a separate adapter library with a reusable Graphicx widget, `stlx::MeshView` (§0.1, D1).

**Status (2026-12-21).** v1.6.0 (supports: normal, tree, resin; save with supports); v1.5.0 (objects for multi-filament: split on load, painted per object); v1.4.0 (layer gauge and layer map); v1.3.0 (slicer preview, groups and object boxes); v1.2.0 (print orientation); v1.1.0 (wireframe overlay, quadrants by default); v1.0.0 written in one session: core library (`libstlx`), Graphicx adapter
(`libstlx-gfx`), `stlview`, four examples, two test programs. **Verified:** 575 checks pass (`make test`: 436 core,
139 interface), also under AddressSanitizer + UndefinedBehaviorSanitizer (E3); the core loads, analyses and renders
the five 0.8–2.2 M-triangle models in `../STL` (E2); every source compiles under D3 with no warning. **Not
verified:** a Linux build (P1); a real terminal session by a person (the screenshots are gfx-snap's emulator, E4).

This file is normative: a change of behaviour, API, file layout or tests is written here first. Where this file and
the code disagree, the disagreement is a defect to be resolved here first.

**Repository:** github.com/solariun/STLx (public). **Author:** Gustavo Campos. **License:** MIT (D2).

### Changelog

| Date | Change |
|---|---|
| 2026-12-21 | **v1.6.0.** Asked by Gustavo: "add support visualisation with full featured options and type, including choosing the distance from the base, so it can also be used for resin. also have the ability to save the new STL". New `stlx/support.h` (D24, §4.3): `generateSupports` with `SupportType` Normal / Tree / Resin and `SupportOptions` (overhang angle, spacing, diameter, tip diameter and length, gap = top Z distance, elevation = distance from the base, raft and its thickness / margin, base diameter, build plate only, islands, braces, sides, point cap; `preset(type)`), `SupportResult` (points, pillars, on the model, skipped, branches, braces, spacing used, volume, contact area, lift), `withSupports` (model lifted + a "supports" group). `RenderOptions::highlightGroup` / `highlightGroupColor` paint the supports. Viewer: `U` / Tools › Supports / Supports button; `Y` next type; Settings › Supports (every option; a new type loads its preset); a background worker rebuilds them when the model or an option changes and the view shows the model on them; layers and the layer map slice the supported model; info rows Supports and Lifted; `E` / File › Save with supports… writes a new STL (ASCII keeps the solids). CLI `--supports T` and the support options; `--save` then writes the supported model. Screenshots `supports-resin.png`, `supports-tree.png`. |
| 2026-12-21 | **v1.5.0.** Asked by Gustavo: "for the objects, please ungroup it on load so when objects is toggled on it shows all, potentially also changing each color", "to help identify locals for color or different filament from multifilament printers". New core `labelObjects` (D23): objects joined only across shared manifold edges and never across groups, numbered largest first; `MeshStats::objects`, `smallObjects` (under 0.5 % of the area); `analyze(…, &objectOf)`; new `Mesh::objectOf` / `hasObjects()`, which stlview fills on every load and edit and copies, `removeDegenerate` and `simplify` keep (so the moving proxy keeps the colours; `simplify` now also keeps groups), `append` drops. The renderer's objects (`shells()`: Shells colour mode and object boxes) use `mesh.objectOf` when set, else labelObjects. `RenderOptions::colorObjects` (default on): with `showObjects` in the Material colour mode every object is painted in its box's colour. Viewer: X now "Objects (colours and boxes)", Settings › Scene › Object colours, info "Objects n (k tiny)", `--info` prints objects and tiny. |
| 2026-12-21 | **v1.4.0.** Asked by Gustavo: "put a vertical gauge so a mouse the move up and down for the slice layer, make it really good", and, while it was being built, "also while the layer is being shown, also have a box at the top showing the actual layer in 2D like it was printed". `LayerGauge` (libstlx-gfx; D21) beside the 3D view while slicing: click / drag picks the layer, the wheel steps one (Shift ten), ▲ / ▼ step one, hover shows the layer under the pointer, round z ticks, a per-layer material profile from the new core `layerAreas` (cross-section area per layer, one pass over the triangles). `LayerMap` (libstlx-gfx; D22) over the top right of the view: the layer from above via the new core `renderLayer` (even-odd fill, outline, grid, the layer below as a ghost, overhangs in red, area and overhang area), wheel steps layers; `V`, Slice › Layer map, Settings › Slicer. Screenshot `layers.png` now shows both. |
| 2026-12-21 | **v1.3.1.** Fix, reported by Gustavo ("the slice is not updating, just moved to the last layer and still in the middle"): MeshView decides whether to redraw by comparing RenderOptions, and that comparison did not include the v1.3.0 fields (layer preview, height, z, colour; object boxes, group colour, box limit), so moving between layers or toggling the boxes kept the old picture until something else changed. They are now compared. New test-view checks that the screen changes when the layer moves (they fail without the fix). |
| 2026-12-21 | **v1.3.0.** Asked by Gustavo: "add a slicer preview with layer by layer view and also add a wireframe around every object, even if they are grouped, for the group have a different color and for each object another". Slicer preview (`RenderOptions::layerPreview`, `layerHeight`, `layerZ`, `layerColor`; `layerAt` in analysis.h; D18): `L`, Slice menu, Layers button, PgUp / PgDn / `{` `}` / `(` `)` / Home / End, Settings › Slicer (on, position %, layer height), status bar "layer i/n z", `--layers`, `--layer N`, `--layer-height H`. Groups in `Mesh` (`groupOf`, `groupNames`, `beginGroup`, `compactGroups`, `append(…, asGroup)`): the solids of a multi-solid ASCII file, written back as solids (D19). Object and group boxes (`showObjects`, `groupColor`, `maxObjectBoxes`; D20): `X`, Render menu, Objects button, Settings › Scene, `--objects`; info rows Objects and Groups; a pick names its group. New sample `--generate assembly` / `models/assembly.stl` (two groups, six objects). Clearing a print orientation (new file, save, shown mesh) now also restores the colour mode it had switched to overhangs. Screenshots `layers.png`, `objects.png`. |
| 2026-12-21 | **v1.2.0.** Asked by Gustavo: "add an option to visualize the best position for printing and also an option to save the position to the file". New `stlx/orient.h` (`findPrintOrientations`, `evaluatePrintOrientation`, `orientForPrint`, `rotationToBed`, §4.1, D15). Viewer: `P` / Tools › Best print orientation / Orient button finds the best choices in the background, turns the model onto the best one, shows overhangs in colour with the support footprint in red on the bed, from a lower camera; `P` again cycles through the choices, Tools › Undo the orientation goes back; `W` / File › Save position to file asks, then writes the model as shown into the file it came from (format kept, D16). Info panel rows Print / Support / On the bed. `--orient` on the command line (with `--info`: the ranked list). The overhang rule changed for `isOverhang`, the overhang colour mode and the orientation score: a face is on the bed only when its centre is (before: its lowest corner), so a slope rising from the bed counts as needing support (D17). |
| 2026-12-21 | **v1.1.1.** Asked by Gustavo, with a picture of narrow panels: "make the left and right panel like that, small for maximum visualization". Default widths: browser 13 % (min 20 cells), side column 15 % of the rest (min 28), information 25 % of the side (min 18 rows). Screenshots regenerated. |
| 2026-12-21 | **v1.1.0.** Asked by Gustavo: "add the option for wireframe as well" and "use Quadrant as the default pixels". `RenderOptions::showWireframe` and `wireOpacity` draw every triangle edge over any render mode (depth-tested in edgeColor; see-through and depth-cued in X-ray and points, where no surface hides them); `w` key, Render menu item, Wire toolbar button, Settings › Scene check and opacity slider, `--wire`. Edge drawing is faster: vertex screen positions are computed once per frame and each band skips the edges outside its rows (wireframe of the 2.15 M-triangle warrior at 640 × 480: 412 → 264 ms). Quadrants (2 × 2 per cell) is now the default pixel mode of the viewer and `--print`. New screenshot `torus-wire.png`. |
| 2026-12-21 | **v1.0.0.** Asked by Gustavo: "create another repo, using our Graphics … a terminal based and full featured and rich experience for rendering STL files … All core functionalities and items must be written as a lib on its own, so it can be reused by anyone"; during the work: Graphicx as a submodule with `git submodule sync` / `update --init --recursive` on every `make`; the three (later five) models in `../STL` as test cases; "add color to the STL rendering"; "a browser at the left side so we can see all the STL only files down the directory"; "all the controls for better experience, full featured"; screenshots in the README. Core: `math.h`, `mesh.h`, `stl_io.h`, `analysis.h`, `primitives.h`, `camera.h`, `render.h`, `stlx.h`. Adapter: `stlx/gfx/gfx.h` (`toImage`, `printMesh`, `MeshView`). App: `app/browser.*`, `app/viewer.*`, `app/main.cpp`. Tests `tests/test_core.cpp`, `tests/test_view.cpp`; examples `render-ppm`, `analyze`, `print`, `viewer`; `tools/screenshots.sh`; `models/` (six generated shapes). Defects found by the tests and fixed before the first commit: upper-case `SOLID` files were taken for binary; a file holding only `solid` was accepted; lines drew slightly different pixels depending on how rows were shared between threads (now clipped to the screen, not the band); the help text opened scrolled to its end; UBSan found float-to-int overflows in pixel bounds of geometry next to the eye (now clamped first). |

### How to read this document

§0 decisions, §1 files and build, §2 requirements (**R**), §3 architecture, §4–§8 each part as built, §9 evidence
(**E**), §10 open problems (**P**), §11 glossary. "As built" means read from the code on 2026-12-21.

## 0. Decisions

### 0.1 The layers

```
 core (libstlx)          math.h mesh.h stl_io.h analysis.h      no dependencies: C++11 standard library,
                         primitives.h camera.h render.h         POSIX file calls, std::thread
                         orient.h support.h
 adapter (libstlx-gfx)   stlx/gfx/gfx.h                         + Graphicx: toImage, printMesh, MeshView,
                                                                  LayerGauge, LayerMap
 application (stlview)   app/browser app/viewer app/main        + Graphicx widgets, layouts, actions, forms
```

A layer uses only the layers above it. A program that only needs to read, check or render STL links `libstlx`
alone (`examples/render-ppm.cpp`, `examples/analyze.cpp` prove it at every build).

### 0.2 Decisions

| # | Decision | Why |
|---|---|---|
| D1 | **The core knows nothing about terminals.** It renders into a `Framebuffer` (RGB + depth + triangle id); the adapter turns that into Graphicx cells. | "All core functionalities … a lib on its own, so it can be reused by anyone": the renderer serves GUIs, servers, thumbnails and tests too. |
| D2 | **MIT**, like Graphicx. | Reusable by anyone, GPL projects included. |
| D3 | **Strict C++11**: `-std=c++11 -pedantic-errors -Werror=c++14-extensions -Werror=c++17-extensions -Wall -Wextra`, no warning. | The owner's rule for every project. |
| D4 | **Graphicx as a git submodule** at `external/Graphicx`; every `make` runs `git submodule sync --recursive` and `git submodule update --init --recursive` first (`make UPDATE=0` skips it; a failed update warns and builds with what is there); Graphicx's sources are compiled into `build/libgraphicx.a`. | Gustavo: "use Graphicx as submodule, also on make add git submodule sync and update --init --recursive"; the same scheme as nanoemu. |
| D5 | **Indexed meshes, welded on load** (bit-exact corners share a vertex; `weld(tolerance)` for near ones). | Edges, shells, smooth normals and watertightness need shared vertices; STL itself stores a triangle soup. |
| D6 | **Deferred software rendering, banded across every core.** Vertices are transformed once; the raster stage writes only depth, triangle id and barycentrics; each pixel is shaded once afterwards; every stage splits the image into row bands, one thread each; results do not depend on the number of threads (tested, E1). | Real models have millions of triangles (the five in `../STL`: 0.8–2.2 M), mostly smaller than a pixel at terminal resolution: shading per triangle would waste nearly all the work. |
| D7 | **Interaction stays smooth on huge meshes**: `MeshView` renders only when something changed, supersamples when idle, and while the mouse moves it renders one sample per pixel from a vertex-clustered proxy (`simplify`, default above 250 000 triangles). | 1–2 M triangles take 130–210 ms a frame at full quality on 8 cores (E2); the proxy keeps orbiting responsive. |
| D8 | **Files are untrusted.** Binary counts are checked against the file size before allocating; NaN / infinite corners are skipped (or refused); a triangle limit; ASCII parse errors name the line; writes are atomic (temporary file + rename). | STL files come from anywhere (downloads, generators); Graphicx's D13 applies. |
| D9 | **Z is up** (the STL / 3D printing convention); `--up y` / `x` and the Tools menu rotate models made the other way. Views follow CAD: front looks along +Y, right along −X, top down −Z. | Slicers and CAD tools agree on it. |
| D10 | **Colour has two independent choices**: the render mode (how geometry looks) and the colour mode (where colour comes from); materials are named presets with base, back-face colour, ambient, specular, shininess and metal; lighting is computed in linear light and written as sRGB. | Gustavo: "also add color to the STL rendering"; plain STL has no colour, so the colour must come from analysis (height, slope, shells, overhangs, normals, depth) or from materials; files that do carry colours (VisCAM / Materialise) show them. |
| D11 | **The browser shows only STL files and only folders that hold them** (at any depth), with sizes; hidden and build / dependency folders are skipped; the scan is bounded (depth 10, 60 000 entries) and does not follow links. | Gustavo: "a browser at the left side so we can see all the STL only files down the directory". |
| D12 | **Every key is also a menu item** (Graphicx actions), every setting is also in the settings form, and both edit one set of variables (`Settings`), copied into the view before each frame. | Gustavo: "all the controls for better experience, full featured"; Graphicx D7 ("all keys must have at least a mouse button"). |
| D13 | **Loading, analysis, up-axis changes, repairs and placing on the bed run on a background thread**; the view keeps showing the previous mesh until the new one is ready; a newer open request replaces a queued one. | A 100 MB file takes about 0.7 s to load and analyse (E2): the interface must not stop. |
| D15 | **Print orientation is a score, searched then refined.** Directions tried: the 6 axes, 256 spread evenly (Fibonacci sphere), and the normals of the 48 largest flat areas; the best 12 are refined by hill climbing (8° down to 0.5°). Score = support volume / (surface × diagonal) + 0.004 × (1 − min(contact / 2 % of the surface, 1)) + 0.002 × height / diagonal. Above 200 000 triangles the search runs on every n-th triangle, then the best 24 are scored exactly. Choices returned are at least 20° apart. | Support material is what costs time, plastic and surface quality, so it dominates; a model balancing on a point fails, so too little contact costs; height breaks ties. Tuned on the primitives (box on its largest face, cone and cylinder on their bases, gear flat, a turned torus back flat) and the seven Meshy models (figurines with a base stay upright; the others roughly halve their support). |
| D16 | **Saving the position overwrites the open file, only after a confirmation**, keeping its format (binary stays binary, ASCII stays ASCII), atomically (D8). Afterwards the up-axis setting is reset to Z, since the file now holds the model as shown. A shown primitive has no file: Save STL as. | Gustavo asked to "save the position to the file"; overwriting is not reversible, so it asks. |
| D17 | **A face is on the bed when its centre is within 0.01 % of the diagonal of the lowest point** (overhang analysis, overhang colour mode, orientation score). | With the old lowest-corner rule a cone lying on its side looked support-free: every face along its underside touches the bed with one corner. |
| D18 | **The slicer preview is a cut, not a slicer.** Layer i (1-based) of height h tops at min z + i·h (the last at max z); the renderer discards everything above (the cut plane machinery on Z, replacing the user's cut while on), colours the inside seen through the cut (back faces) in layerColor as the cross-section, tints the top band [layerZ − h, layerZ] and draws its sliceZ outline, stripes lower layers every h where h ≥ 3 pixels, frames the full model's box faintly, and leaves the unprinted part out of the floor shadow. The viewer stores the position as 0–100 % (a slider whose range does not depend on the model); keys move one layer exactly. | Gustavo asked for a "slicer preview with layer by layer view". Toolpaths (perimeters, infill, G-code) are a different product; layer-by-layer geometry is what a terminal can show usefully and what the core already computes (sliceZ). |
| D19 | **Groups come from multi-solid ASCII files** (one per `solid … endsolid`, named by the solid line; groups without triangles and a single group are dropped), live per triangle in `Mesh::groupOf`, survive edits that drop triangles, and are written back as one solid each in ASCII. Binary STL has no place for them. `append(other, true)` makes groups in code. | The only grouping STL has. |
| D20 | **Objects are shells; boxes, not outlines.** Every object (labelObjects, D23) gets its axis-aligned box in its Shells-palette colour (the same colour as the Shells colour mode), the largest 256 at most; every group gets a dashed box 3 % of the model radius larger in groupColor (white), so a group's box surrounds its objects' boxes. Drawn without depth test (like a selection). | Gustavo: "a wireframe around every object, even if they are grouped, the group a different colour and each object another". A box reads at terminal resolution where a silhouette outline would not. |
| D21 | **The layer gauge maps rows to layers, the ends to the ends.** The track's rows split the layers evenly (top row = the last layer); a click or drag picks the middle layer of the row under the pointer, except that the top and bottom rows give the last and first layers so a fling always reaches the ends. Fine moves are the wheel (one layer) and ▲ / ▼, since a terminal row usually covers several layers. The profile shows each row's largest cross-section area, scaled to the largest of the model; printed rows are orange, the rest grey. It never takes the keyboard on a click (the view keeps its keys). | Gustavo: "a vertical gauge so the mouse moves up and down for the slice layer, make it really good". A gauge that also shows where the material is tells more than a bare slider. |
| D22 | **The layer map is drawn from the slice, not the 3D render.** renderLayer slices at the middle of the layer and fills even-odd by scanline, so holes stay holes, at a fixed scale (the model's footprint plus 4 %) and place for every layer; the slice one layer down marks what is supported: inside this layer but not the one below is overhang (red), not counted on the first layer (the bed carries it). Area comes from pixels (good to a few %), rendered at 2× and averaged. The map floats over the view's top right corner (about two fifths of its height, at most half its width, the footprint's shape) and hides when the view is under 48 × 14 cells. | Gustavo: "a box at the top showing the actual layer in 2D like it was printed". |
| D23 | **Objects are edge-connected parts, worked out on load and kept with the mesh.** labelObjects joins triangles across manifold edges (EdgeList neighbours) within one group: parts welded together only at a vertex, or meeting at a non-manifold edge, are separate objects, as a slicer separates parts for different filaments; numbered by triangle count, largest first. stlview runs it inside every load / edit job and stores it in Mesh::objectOf, so the renderer does not repeat it and the simplified proxy used while moving inherits the labels (colours stay put while orbiting millions of triangles). labelShells (vertex-connected) still gives MeshStats::shells and the genus. Tiny objects (< 0.5 % of the area) are counted, not hidden. | Gustavo: "ungroup it on load so when objects is toggled on it shows all … changing each color … to help identify locals for color or different filament from multifilament printers". |
| D24 | **Supports are sampled, cast straight down, and built as closed struts.** Every face that faces down more than the overhang angle (isOverhang, after the lift; with elevation 0 faces on the bed need none) is sampled on a fixed world grid `spacing` apart (one point per cell and surface; a cell's points closer than a spacing in z are one surface), plus the lowest vertex of every island (below all its neighbours, above the bed) when no grid point is near; past maxPoints the spacing grows. From each point a ray goes down to the highest upward-facing surface at or below it (a grid over x / y of the upward faces; faces looking down cannot be the first thing met from the air, and a top touching the face above is found): the bed or raft, or the model (skipped with buildPlateOnly, or when the room is shorter than the tips). Pillars are closed frustums (tip, shaft, foot or lower tip); trees cluster points in cells of four spacings into a trunk at their middle, with branches no shallower than 45°, and a branch that a walk down it shows to cross the model stands as a pillar; resin braces zigzag between neighbouring pillars on the plate. The pieces overlap rather than being joined (slicers take the union), so the support mesh is closed but not one manifold. The model's lowest point is its resting point: the lift puts it at raft + elevation. | Gustavo: "support visualisation with full featured options and type, including choosing the distance from the base, so it can also be used for resin … save the new STL". A slicer-grade support planner is out of scope; this shows where supports go, roughly how much, and gives a printable mesh. |
| D14 | **Screenshots are real**: `tools/screenshots.sh` runs `stlview` through Graphicx's `gfx-snap` (pseudo-terminal + terminal emulator) on the models in `$MODELS` (default `../STL`, else the built-in shapes). The browser shows the home directory as `~`. | Gustavo: "on the readme also add screenshots"; no user name in published pictures. |

## 1. Files and build

| Path | Contents |
|---|---|
| `include/stlx/math.h`, `src/math.cpp` | `Vec3`, `Vec4`, `Mat4`, `Box3`, `Ray`, `Color`, `intersect` |
| `include/stlx/mesh.h`, `src/mesh.cpp` | `Mesh`, `Tri`: building with welding, normals, bounds, transform, centre, bed, flip, weld, degenerate / unused removal, append, revision |
| `include/stlx/stl_io.h`, `src/stl_io.cpp` | `loadStl`, `loadStlFromMemory`, `encodeStl`, `saveStl`, `detectStlFormat`, `StlInfo`, `LoadOptions` |
| `include/stlx/analysis.h`, `src/analysis.cpp` | `EdgeList`, `MeshStats` / `analyze`, `isOverhang`, `labelShells`, `orientConsistently`, `repair`, `cornerNormals`, `simplify`, `sliceZ` |
| `include/stlx/primitives.h`, `src/primitives.cpp` | box, sphere, cylinder, cone, torus, gear; `makePrimitive(name)` |
| `include/stlx/camera.h`, `src/camera.cpp` | `Camera` (orbit, pan, zoom, roll, views, frame, rays), `View` |
| `include/stlx/render.h`, `src/render.cpp` | `Renderer`, `Framebuffer`, `RenderOptions`, `RenderMode`, `ColorMode`, `Colormap`, `LightRig`, `Material`, `colormap`, `pick`, `project` |
| `include/stlx/stlx.h` | the core umbrella header, `STLX_VERSION` |
| `include/stlx/gfx/gfx.h`, `src/gfx/gfx.cpp` | `toImage`, `cellPixels`, `printMesh`, `MeshView` (needs Graphicx) |
| `app/browser.*` | `FileBrowser` (a Graphicx `TreeView`), `findStlFiles`, `isStlName`, `humanSize` |
| `app/viewer.*` | `Viewer` (the interactive program), `Settings` |
| `app/main.cpp` | the command line (§8) |
| `examples/` | `render-ppm`, `analyze` (core only), `print`, `viewer` (adapter) |
| `tests/` | `test_core.cpp` (core, no Graphicx), `test_view.cpp` (adapter + app offscreen) |
| `tools/screenshots.sh` | the README's pictures (D14) |
| `models/` | six generated sample shapes (`make models`) |
| `docs/img/` | screenshots |
| `external/Graphicx` | the Graphicx submodule (D4) |

**Make targets:** `make` (libraries, `bin/stlview`, examples), `make lib` (only `build/libstlx.a`), `make test`,
`make models`, `make screenshots`, `make install` (`PREFIX`, `DESTDIR`), `make clean`. Variables: `GRAPHICX`,
`UPDATE=0`, `CXX`, `CXXFLAGS`.

## 2. Requirements

**R1 Build.** R1.1 Strict C++11 (D3). R1.2 The core needs nothing but the C++ standard library, POSIX file calls
and threads. R1.3 macOS and Linux. R1.4 Graphicx through the submodule, updated by `make` (D4).

**R2 Files.** R2.1 Read binary and ASCII STL, detected by content (a binary header starting with "solid" is still
binary when the size matches), keywords in any case, several solids per ASCII file. R2.2 Read VisCAM and
Materialise per-facet colours. R2.3 Write binary (with colours) and ASCII, atomically. R2.4 Hostile files (D8):
no allocation beyond what the file can hold, no crash on any bytes (fuzzed in the tests), errors with a reason.

**R3 Analysis.** Counts (triangles, vertices, edges), bounds and size, surface area, signed volume, centre of mass
and area centroid, shells, open / non-manifold / inconsistently wound edges, watertightness, outward orientation,
Euler characteristic and genus, degenerate triangles, stored normals that disagree with the winding, edge
lengths, overhang area for a given angle (bed faces excluded), a one-line verdict.

**R4 Edits and repair.** Transform (mirrors keep outward winding), centre, place on bed, flip, weld with tolerance,
remove degenerate and unused, orient consistently and outward per shell, simplify, append, slice at a height.
R4.1 Find the best orientations for 3D printing (least support, enough contact, low), turn the mesh to one and put it
on the bed (D15). R4.2 In the viewer: preview it (overhangs and their support footprint shown), cycle through the
choices, undo, and save the position into the file it came from (D16). R4.3 Keep the solids of multi-solid ASCII files
as groups (D19).

**R5b Slicer preview and objects.** R5b.1 Show the model printed up to any layer of a chosen height, step layer by
layer, show the cross-section and layer outline (D18). R5b.3 Pick the layer with the mouse on a gauge that shows the
material per layer (D21). R5b.4 Show the current layer flat from above, as printed, with its overhangs (D22). R6.1 Show the supports a print needs (normal, tree, resin) with every option, including the distance from the base and a raft (D24). R6.2 Save the model with its supports as a new STL. R5b.5 Paint each object in its own colour, objects found on load as the separate parts a multi-filament print could use (D23). R5b.2 Box every object in its own colour and every group in
another (D20).

**R5 Rendering.** R5.1 Render modes: shaded (smooth with a crease angle), flat, shaded + wire, hidden line
(feature edges + silhouettes on paper surfaces), wireframe (depth-cued, open edges red), points, x-ray. R5.2
Colour modes: material, file colours, normals, height, depth, slope, shells, overhang. R5.3 Six colormaps, fourteen
materials, four light rigs, intensity and exposure. R5.4 Screen-space ambient occlusion, outlines, feature edges, a wireframe overlay over any mode,
floor grid, floor shadow, bounding box, world axes, back-face culling, a cut plane on any axis with the inside in
the back colour, a highlighted triangle, gradient background. R5.5 Any pixel aspect (terminal cells). R5.6
Perspective and orthographic cameras with near-plane clipping (a camera inside the model works). R5.7 Picking (the
triangle and the exact point under a pixel) and projection of world points. R5.8 Output independent of the thread
count (D6).

**R6 Terminal adapter.** A framebuffer as a Graphicx `Image`; a mesh printed as terminal text in any pixel mode and
colour mode; `MeshView` (D7): mouse orbit / pan / zoom / pick / double-click focus, keys, turntable, axis gizmo,
statistics overlay, measuring between two picked points, offscreen pictures of any size, theme colours.

**R7 Application.** R7.1 Layout: menu bar with shortcut buttons, STL browser (D11), 3D view, model information,
settings form in collapsible sections, status bar; panels resized by dragging, hidden with F2 / F3 / F11. R7.2
Every function is a key and a menu item (D12) and the help screen lists them. R7.3 Background jobs (D13) with a
spinner in the status bar. R7.4 Export the view as a 1920 × 1080 PNG (3× supersampled), the whole screen as PNG,
the mesh as STL. R7.5 Batch modes on the command line (§8).

**R8 Documentation.** Every public declaration commented in its header; README with screenshots and the library
API; this file.

## 3. Architecture

```
 file ──loadStl──▶ Mesh (welded) ──analyze──▶ MeshStats            (background thread in stlview)
                     │
                     ├──Renderer.render(camera, options)──▶ Framebuffer ──toImage──▶ gfx::Image
                     │       1 vertices → clip space          (chunks on every core)        │
                     │       2 raster: depth, id, barycentrics (row bands)                    ▼
                     │       3 ambient occlusion (bands)                     Painter::image(PixelMode)
                     │       4 shading (bands)                                               │
                     │       5 outlines, shadow, lines (bands)                               ▼
                     └──simplify──▶ proxy Mesh (while moving)                     Graphicx Surface → terminal
```

`Renderer` caches what depends only on the mesh (corner normals for a crease angle, the edge list, feature edges,
shells), keyed by the mesh's address and `revision()`.

## 4. Core library, as built

**Mesh.** `addTriangle(a, b, c[, fileNormal[, colour]])` welds bit-exact corners through a hash table (−0 = +0),
freed by `finishBuilding()`; `addVertex` / `addTriangle(i, j, k)` build indexed meshes directly. Every change
recomputes normals and bumps `revision()`; `touch()` after editing the public vectors.

**STL I/O.** Binary when `84 + 50 × count == size`; else ASCII when the text starts with `solid` (any case) followed
within 4 KB by `facet` or `endsolid`; a "solid" start with control bytes is binary. ASCII numbers through `strtod`;
words cut at 256 bytes. Facets with NaN / infinite corners are skipped and counted (`StlInfo::skipped`), zero-area
facets dropped and counted (`degenerate`) unless `keepDegenerate`. Binary output never starts its header with
"solid"; colours written VisCAM style (bit 15 + RGB 5-5-5). `saveStl` writes `path.XXXXXX` (mkstemp), `fchmod 0644`,
renames.

**Analysis.** `EdgeList::build` sorts the 3n half-edges by vertex pair (faster than hashing at millions of
triangles); an edge with one triangle is open, with three or more non-manifold, two running the same direction
inconsistent. Volume and centroids are summed about the box centre (precision far from the origin). Shells: union-
find over vertices joined by triangles. Genus `(2 − χ) / 2` for a watertight single shell. Overhang: the normal
within `90° − angle` of straight down (`n.z < −cos(angle)`) and the triangle's centre above the bed (min z +
0.01 % of the diagonal, D17). `orientConsistently`: flood fill per shell across manifold edges, then shells that are
closed with negative volume are turned inside out. `simplify`: a grid of about √(target / 5) cells along the
longest side, each cell's vertices averaged, collapsed triangles dropped.

**Camera.** Eye direction from the target: `(sin yaw · cos pitch, −cos yaw · cos pitch, sin pitch)`; the up vector is
built perpendicular (no singularity at the poles), then rolled. `frame` fits the box's projected corners with
`fill` (0.85) of the view and sets near / far around the bounding sphere (3 radii, so grid and axes fit).

**Renderer.** Clip space via one view-projection matrix; triangles fully outside a frustum side are skipped;
triangles crossing the near plane are clipped (Sutherland–Hodgman on `z ≥ −w`, carrying barycentrics). Raster:
edge functions over the bounding box clipped to the band, NDC depth test, perspective-correct barycentrics (λ / w).
Shading: Blinn–Phong per light, hemisphere ambient (sky / ground by normal z), AO multiplying ambient fully and
diffuse partly, metal highlights tinted by the base colour, a soft shoulder instead of clipping, sRGB tables in
and out. AO: 16 samples (8 directions × 2 radii, radius = 1/40 of the smaller side) of linear depth, occlusion where a
neighbour is nearer by 2–100 % of 12 % of the model radius. Outlines: a 4-neighbour depth jump over 6 % of the radius
or the background. Shadow: every triangle (strided above 400 000) flattened onto the floor, where the floor is
visible, softened 3 × 3, darkening background pixels by up to 50 %; skipped when the eye is below the floor. Lines:
clipped to the near plane and the screen, DDA, depth-tested in linear depth with a 0.2 % + 0.4 %-of-radius bias,
alpha-blended in linear light. Grid: a "nice" step (1 / 2 / 5 × 10ⁿ) giving at most one line per 12 pixels over
1.3 × the model's footprint, every fifth line brighter.

### 4.1 Print orientation

`findPrintOrientations` (D15) prepares triangle areas once, scores every candidate direction on all cores, sorts,
refines the best, re-scores exactly when sampled, and keeps choices more than `minSeparation` apart. One score:
heights along `up = −down`; lowest and highest vertex give the height; a triangle facing down more than the overhang
angle is contact when within 10° of straight down and its highest corner within 0.3 % of the diagonal of the bed,
otherwise an overhang when its centre is above the bed; its support is area × |n·up| × centre height. `rotationToBed`
is the shortest rotation taking `down` to −Z (a half turn about X for +Z). `orientForPrint` = transform +
`placeOnBed`. Measured with 8 threads: 0.1–0.8 s for the 0.5–2.8 M-triangle Meshy models, under 3 ms for the
primitives.

The renderer, in the overhang colour mode, also flattens every overhang onto the bed and tints those floor pixels red
(the shadow pass, a second bit of its mask; triangles under a pixel mark their centre's pixel), since overhangs face
down and cannot be seen from above.

### 4.3 Supports

Lift = (raft ? raftThickness : 0) + elevation − min z. Grid points at ((i + ½)·s, (j + ½)·s) inside the projection of
each overhanging face (barycentric test in x / y), z from the face. A pillar's tip ends `gap` under the model and
tapers from the diameter to the tip diameter over the tip length (at most 45 % of the pillar); its foot on the bed
widens to baseDiameter (default twice the diameter) over up to 1.5 base radii; on the model it ends in a tip too,
`gap` above it. Trees: trunk top = min over the cluster of (tip bottom − horizontal distance to the trunk), so every
branch is at least 45°; trunk radius grows with the number of branches (up to twice). Braces: from just above the
feet to under the tips, zigzag segments about 1.5 spacings tall (at least one when there is room). Raft: a box under
the supports' and the model's footprint, past it by the margin. Volume: the frustums' polygon volumes plus the raft.

### 4.2 Layers, groups and object boxes

`layerAreas(mesh, h)`: for every triangle, the layers whose middle plane z = bottom + (k + ½)·h lies in its z range
get the segment where that plane cuts it, oriented along up × n (counter-clockwise round the outside), and add its
signed shoelace term (x₀y₁ − x₁y₀)/2; the sum is the enclosed area, holes negative. `renderLayer(mesh, z, h, fb)`:
sliceZ at z − h/2 (and z − 3h/2 for the layer below), scanline even-odd fill with pixel centres, grid lines on round
multiples of a 1-2-5 step about a tenth of the footprint, outline segments drawn last.

`layerAt(box, h, i)`: count = ⌈height / h − 10⁻⁴⌉, index clamped (0 or past the end = the last), top = min(bottom of
box + i·h, top of box). The renderer caches the sliceZ outline per (mesh revision, layerZ), sliced 1 % of a layer
below the top so a layer ending on a flat face still has an outline, and the per-object and per-group boxes per mesh
revision. Mesh groups: `beginGroup` starts a group (the triangles before it become group 0 named after the mesh),
`addTriangle` tags new triangles, `removeDegenerate` compacts `groupOf` with the triangles, `compactGroups` (run by
`finishBuilding`) renumbers and drops empty groups, and drops the grouping when one group is left.

## 5. Terminal adapter, as built

`cellPixels`: pixels per cell from Graphicx's `pixelsPerCell`, pixel aspect `(1 / across) / (2 / down)` (half
blocks and braille 1, quadrants 0.5). `MeshView::draw` compares a snapshot of camera, options, pixel mode, size and
mesh revision with the last render's and renders only on a difference or a change of quality (supersampling 1 while
moving or spinning and `supersample` otherwise; proxy on / off). The image is drawn with `Filter::Box` when
supersampled, `Nearest` otherwise. Moving lasts 0.35 s after the last input. Mouse: left drag orbits (a full width =
360°, a full height = 180°), right / middle / Shift+left drag pans, wheel zooms by 1.15, a click (press and release
without movement) picks, a second click within 0.4 s on the same cell sets the orbit target to the point. The gizmo
is a braille triad 9 × 5 cells bottom left, nearest axis drawn last; measurements are projected markers, a dotted
line and the distance label.

## 6. The browser, as built

`walk` recurses with `opendir`/`lstat` (links never followed), skipping names that start with `.` and
`node_modules`, `__pycache__`, `build`, `Library`, `venv`, `target`, `DerivedData`; at most depth 10 and 60 000
entries (`truncated()`, shown as "+" after the count). The tree holds folders only on the path to a file
(`▸ name/`, expanded), files as `name  size`; the open file is drawn in yellow and selected. Enter, → or a click on
the selected file opens it; Backspace browses the parent folder; `.` rescans; `n` / `N` open the next / previous file
(wrapping).

## 7. The viewer, as built

Layout: `column(menu fit, split(browser | split(view | split(info / settings))), status 1)`; the panes collapse
with `showIf`, the splitters keep their fractions. The side panels start narrow so the model gets most of the screen: the browser 13 % of the width (at least 20 cells), the information / settings column 15 % of the rest (at least 28 cells), the information panel 25 % of that column (at least 18 rows, its full list); at 250 columns that is 32 + 32 cells around a 186-cell view, at 120 columns 20 + 28 around 72. Dragging a bar changes them for the session.

Keys (each is also a menu item; `?` / F1 lists them): **File** Ctrl+O open path, F2 browser, n / N next / previous,
F5 reload, s export PNG, S save screen, Ctrl+S save STL (a name ending `.ascii.stl` writes ASCII), q quit. **View**
1–8 front, back, left, right, top, bottom, iso, iso-back; f / 0 fit; r reset; v orthographic; a turntable; + / −
zoom; F3 side panel; F11 / Z model only; \` statistics; Esc keys to the view. **Render** m / M mode, x pixel mode, Q
quality, l lights, * / / brighter / darker, o occlusion, u outlines, e edges, w wireframe overlay, g grid, h shadow, b bounds, A axes, G
gizmo, B cull. **Colour** c / C colour mode, k / K material, j colormap, t theme. **Slice** L slicer preview, PgUp / `}` next layer, PgDn / `{` previous, `)` / `(` ten layers, Home first, End
last. **Render** also X objects (colours and boxes). **Tools** U supports, Y next support type, d measure, D clear, \\
cut, \| cut axis, < / > move the cut, F flip it, y up axis, p place on bed, R repair, O overhangs, P best print orientation (again: the next
choice), Undo the orientation (menu). **File** also: W save position to file (asks first). In the 3D view:
arrows orbit, Shift+arrows pan, [ / ] roll.

Settings form sections: View (render, pixels, quality, orthographic, field of view, turntable, spin speed, gizmo,
statistics), Colour (mode, material, colormap, theme), Light (rig, intensity, exposure, occlusion and strength,
outlines, smoothing angle), Scene (grid, shadow, bounds, axes, object boxes, wireframe and its opacity, edges and their angle, culling),
Slicer (layer view, layer position %, layer height), Cut (on, axis,
position, flip), Model (up axis, overhang angle, Repair, On bed, Orient, Undo turn, Save to file, PNG, Save STL). While an
orientation is shown the information panel adds Print (choice n of N), Support (share of the surface) and On the
bed (contact area).

Information panel: name, format and file size, load time, triangles, vertices, size, volume, area, shells, verdict
(green when watertight, consistent and outward), genus, bad normals, degenerate triangles, overhang share, centre
of mass, bounds, file colours. Status bar: file (or a spinner and the running job), the last pick (triangle,
position, normal), mode, material or colour mode, pixel mode, render time.

## 8. Command line

`stlview [options] [file.stl | folder]` — no output option: the viewer (needs a terminal). `--print` (into the
terminal; `--size CxR`, `--256`), `--png FILE` (`--size WxH`, 2× supersampled), `--info`, `--save FILE` (`--ascii`)
do their job and exit. Model: `--generate NAME`, `--up z|y|x`, `--repair`, `--bed`, `--orient` (best print orientation; with
`--info` the ranked choices). Look: `--mode`, `--color`,
`--material`, `--colormap`, `--light`, `--pixels`, `--view`, `--theme`, `--ortho`, `--wire`, `--objects`, `--layers`, `--layer N`, `--layer-height H`, `--edges`, `--bounds`, `--axes`,
`--no-grid`, `--no-shadow`, `--no-ao`, `--no-outline`, `--no-browser`, `--no-panel`. Exit status 0, 1 (a file
error), 2 (usage).

## 9. Evidence

| # | What | Result |
|---|---|---|
| E1 | `make test` | test-core 436 checks, test-view 139 checks, 0 failed (2026-12-21, v1.6.0). Supports: type names; a T shape gets pillars under both wings only, a gap under the slab, closed pieces, withSupports' group and its ASCII round trip, a wider spacing needs fewer points; resin lift, raft on the bed under and past the model, tips reaching it, braces, contact area; plate only drops pillars that would stand on the model; tree branches into fewer trunks; the point cap grows the spacing; an island (a hanging cone's tip) found; nothing for an empty mesh or a box on the bed; in the viewer U, the supported mesh shown and painted, Supports / Lifted rows, resin preset on a type change, layers over the supports, an option change rebuilding, Y, U off, saving without supports refused. Objects: two boxes sharing a corner are one shell but two objects; a group boundary splits a box; objects never span groups and come largest first; analyze stores objectOf; copies keep it, an added triangle invalidates it, simplify and append keep / drop it; tiny objects by area; object colours change the picture and follow mesh.objectOf. layerAreas on a box (exact) and a cylinder; renderLayer area, overhang of a slab over a post (and none higher up the slab, on the first layer, or for an empty mesh); the gauge's size, count, profile, click at the bottom and the middle, wheel, ▲ ▼, drag to the top, the end rows; the layer map's place (top right inside the view), title, area, wheel, V. The view redraws at once when the layer moves and when object boxes are turned on and off. Layers and groups: a three-solid ASCII file (two groups kept with names, the empty one dropped), ASCII round trip keeping them, binary without them, a single solid without, append as a group, degenerate removal keeping groupOf aligned, the assembly (six watertight objects, two groups, on the bed); layerAt counts, first / last / past the end / bad height; a low layer shows less of the model, the last layer all of it, object boxes change the picture also for one object, the same picture on 1 and 7 threads; in the viewer L, the layer keys (one, ten, first, last), a layer by number, the layer height changing the count, X, the Groups row. Print orientation: rotationToBed for five directions; a turned cone back on its base (no overhang, base in contact, height 40); choices sorted and 20° apart; cylinder upright, box on its largest face; a turned torus back flat with score and analysis agreeing; same answer on 1 and 7 threads; empty mesh; the sampled path on a 240 000-triangle cylinder; in the viewer P, P again, undo, W asking and Escape leaving the file, writing into an ASCII file (still ASCII, turned, on the bed), no file for a primitive. Covers: math and inverse; all primitives watertight, consistent, outward, single-shell, with exact box volume / area / Euler / genus and sphere / torus volumes within 1–2 %; binary and ASCII round trips (welding restored, volumes equal); "solid" headers on binary files; VisCAM and Materialise colours and colour round trip; upper-case and multi-solid ASCII; oversize counts, truncation, NaN / ∞, limits, degenerate facets, quads, missing numbers; 200 rounds of random bytes; holes, shells, flips fixed, inside-out fixed, mirror transform, welding a jittered soup, overhang area, corner normals, slicing, simplification, edge lists, edits; camera views, framing (every corner inside, both projections), rays, zoom, pitch clamp; renderer coverage, lighting, picking, projection, culling, cut (40–60 % left), identical output on 1 and 7 threads (with and without the wireframe overlay), the overlay changing every mode but the two that already draw every edge, its opacity, every mode × colour mode, names, materials, empty mesh, zero framebuffer, camera inside the model, PPM, downsampling, file colours. Interface: printing in two pixel and colour modes, pixel geometry, MeshView render / pick / drag / wheel / keys / offscreen picture / two-click measure; the browser (hidden folders, folders without STL, case, neighbours); the viewer: load in the background, panels and menu shown, verdict, keys for mode, colour, pixels (quadrants by default), wireframe overlay, material, grid, views, next file, model-only toggle, help open / close, cut and its position, up axis (axes swapped), place on bed, repair, a shown primitive, a missing file, every non-file action run, tiny terminals. |
| E2 | `STLX_MODELS=../STL ./bin/test-core`, Apple M-series, 8 threads | All five Meshy AI models load, analyse and render (320 × 200): Obsidian King 816 923 triangles (92 ms), Black Purple Scale Dragon 1 160 635 (126 ms), Violet Wraith 1 386 700 (175 ms), The One Ring 1 494 851 (164 ms), Water Breathing Warrior 2 152 719 (208 ms). Loading + analysis in stlview: 0.24–0.36 s for the 39–55 MB files, 0.6–0.7 s for the 103 MB one. None of the five is watertight (3–45 open edges; some non-manifold), which the verdict reports. |
| E3 | Both test programs built with `-fsanitize=address,undefined` | 277 + 66 checks pass with no report (2026-12-21). The first run found float-to-int overflows in the pixel bounds of lines and triangles very close to the eye; pixel bounds are now clamped in float before conversion (`floorPx` / `ceilPx`). |
| E5 | `git clone --recursive https://github.com/solariun/STLx.git && make && make test` | Builds, 343 checks pass (2026-12-21, v1.0.0). |
| E6 | `STLX_MODELS=../STL ./bin/test-core` (v1.2.0), print orientation | 378 checks pass; the best choice never scores worse than the file's own position. Support volume, file position → best: dragon 44 165 → 39 330 (level on its base, contact 80 → 2 819), wraith 7 084 → 2 629, warrior 25 482 → 11 809, ring 161 877 → 138 313 (turned over), mask 3 001 → 1 077; the king (2 308 → 2 033, 6° tilt) and both ichigo figurines stay upright on their bases. |
| E4 | `make screenshots` | Sixteen pictures in `docs/img/`, each what stlview drew in a 100–160 column pseudo-terminal (gfx-snap). |

## 10. Open problems

| # | Problem |
|---|---|
| P1 | Not built on Linux yet (only macOS / clang). The code uses only POSIX calls, std::thread and the Graphicx layer. |
| P2 | Every-edge drawing (wireframe, shaded + wire, the overlay) costs ~3 M lines a frame at 2 M triangles: 264 ms wireframe, 520 ms shaded + wire at 640 × 480 on 8 cores (the depth test). While moving, MeshView draws the proxy instead; a still frame of a huge mesh stays slow. |
| P3 | Picking on the proxy (while moving) reports the position but not the triangle index. |
| P4 | No OBJ / 3MF / PLY input. STL only, by design for v1. |
| P6 | While the mouse moves, MeshView draws a simplified proxy of meshes over 250 000 triangles; object boxes and the layer outline are then computed on the proxy (vertex clustering can merge nearby objects) until the view is still again. |
| P7 | Binary STL cannot store groups: saving a grouped model as binary (Save STL as, or W on a binary file) loses them. |
| P5 | Ambient occlusion and outlines are tuned on the model radius; very thin or very deep scenes may want their own controls in the form. |

## 11. Glossary

**Shell**: a connected part of a mesh. **Watertight**: every edge shared by exactly two triangles. **Consistent**:
neighbouring triangles run their shared edge in opposite directions. **Outward**: positive signed volume.
**Feature edge**: two triangles meeting at more than the feature angle. **Silhouette**: an edge between a triangle
facing the eye and one facing away. **Overhang**: a downward face steeper than the overhang angle, not on the bed.
**Proxy**: the simplified copy drawn while moving. **Pixel mode**: how Graphicx packs pixels in a cell (half blocks
1 × 2, quadrants 2 × 2, braille 2 × 4).

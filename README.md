# STLx

A terminal 3D viewer for STL files, and the C++11 library behind it.

**stlview** has a browser on the left that lists every STL file below a folder. Next to it is an interactive 3D
view: drag with the mouse to orbit, pan and zoom. It offers seven render modes, a wireframe overlay for any of them, eight colour modes, fourteen
materials, four light setups and five ways of drawing pixels in a terminal. A side panel shows the model's checks
and settings: whether it is watertight, its volume and shells, overhangs, cut views, measurements and repair. It can also
find the best way to lay the model on a 3D printer's bed, show where support would go, and save that position into
the file. A slicer preview steps through the print layer by layer, and coloured boxes mark every object and every
group in the file.
Every function has a key and a menu item. Large models stay smooth: the five test models have 0.8 to 2.2 million
triangles, and each frame takes 90 to 210 ms at full quality on 8 cores.

All the work happens in **libstlx**, a library with no dependencies that you can use in your own programs. It reads,
checks, repairs and renders meshes into a plain RGB framebuffer. **libstlx-gfx** adds a reusable widget,
`stlx::MeshView`, for [Graphicx](https://github.com/solariun/Graphicx) terminal apps.

![stlview with the browser, the 3D view, model information and settings](docs/img/viewer.png)

| | |
|---|---|
| ![height colormap](docs/img/king-height.png) Height colour mode, turbo colormap, quadrant pixels | ![gold material](docs/img/warrior-gold.png) Gold material, dramatic lights |
| ![normals in braille](docs/img/ring-normals.png) Normals colour mode, braille pixels | ![x-ray](docs/img/wraith-xray.png) X-ray mode |
| ![hidden line](docs/img/king-hidden.png) Hidden-line mode in braille | ![gear with edges](docs/img/gear-overhang.png) Built-in gear, steel material, feature edges |
| ![best print orientation](docs/img/orient.png) Best print orientation (`P`): overhangs and the support footprint in red | ![wireframe overlay](docs/img/torus-wire.png) Wireframe overlay (`w`) on the shaded view |
| ![slicer preview](docs/img/layers.png) Slicer preview (`L`): layer 140 of 250, the layer gauge on the right, the layer from above at the top | ![objects and groups](docs/img/objects.png) Objects (`X`): one colour and box per object, dashed white box per group |
| ![resin supports](docs/img/supports-resin.png) Resin supports (`U`): lifted 6 mm, a raft, braced pillars | ![tree supports](docs/img/supports-tree.png) Tree supports: branches joining into trunks |
| ![menus](docs/img/menu.png) The Colour menu | |
| ![help](docs/img/help.png) Help, listing every key | |

`stlview --print` writes the picture into the terminal as text, for scripts and SSH sessions:

![printed into the terminal](docs/img/print.png)

## Build

You need a C++11 compiler (clang or gcc), `make` and `git`. Graphicx is a git submodule.

```bash
git clone --recursive https://github.com/solariun/STLx.git
```

```bash
cd STLx && make -j8
```

Every `make` first runs `git submodule sync --recursive` and `git submodule update --init --recursive`. To build
offline without that step, run `make UPDATE=0`.

| Target | What it builds |
|---|---|
| `make` | `build/libstlx.a`, `build/libstlx-gfx.a`, `bin/stlview`, the examples |
| `make lib` | only the core library, without Graphicx |
| `make test` | runs `bin/test-core` (277 checks) and `bin/test-view` (66 checks) |
| `make models` | writes seven sample models to `models/` (six shapes and a two-group assembly) |
| `make screenshots` | regenerates `docs/img/` (the `MODELS` folder defaults to `../STL`) |
| `make install` | headers, libraries and `stlview` under `PREFIX` (default `/usr/local`) |

The code is strict C++11 (`-std=c++11 -pedantic-errors`) and builds without warnings. It has been tested on macOS;
Linux should work but has not been checked yet.

## Using stlview

```bash
bin/stlview                   # browse STL files below the current folder
```

```bash
bin/stlview ~/models          # browse another folder
```

```bash
bin/stlview dragon.stl        # open a file, browsing its folder
```

**Mouse:** left drag orbits, right drag (or Shift + drag) pans, the wheel zooms. A click picks a triangle and a
double click makes the clicked point the centre of rotation. The side panels start narrow so the model fills most of the screen; F2 hides the browser, F3 the side panel, F11 both, and the bars between panels can be dragged, and so can
the sliders in the settings.

**Keys:** each key is also in the menus, and `?` or F1 shows them all.

| | |
|---|---|
| **File** | Ctrl+O open · F2 browser · n / N next / previous file · F5 reload · s PNG of the view (1920 × 1080) · S PNG of the screen · Ctrl+S save STL · W save position to file · E save with supports · q quit |
| **View** | 1–8 front, back, left, right, top, bottom, iso, iso back · f fit · r reset · v orthographic · a turntable · + / − zoom · arrows orbit · Shift+arrows pan · [ ] roll · F3 side panel · F11 model only · \` statistics |
| **Render** | m / M render mode · x pixel mode · Q quality · l lights · * / brightness · o ambient occlusion · u outlines · e edges · w wireframe overlay · X objects (colours and boxes) · g grid · h shadow · b bounding box · A axes · G gizmo · B back-face culling |
| **Colour** | c / C colour mode · k / K material · j colormap · t theme |
| **Tools** | d measure between two clicks · D clear · \\ cut plane · \| cut axis · < > move the cut · F flip it · y up axis · p place on bed · R repair · O overhang colour · P best print orientation (again: next choice) · U supports · Y next support type |
| **Slice** | L slicer preview · PgUp / } next layer · PgDn / { previous · ) / ( ten layers · Home first · End last · V layer map · on the gauge: click / drag, wheel (Shift: ten), ▲ ▼ |

**Render modes:** shaded, flat, shaded + wire, hidden line, wireframe, points, x-ray.
**Colour modes:** material, file colours, normals, height, depth, slope, shells, overhang.
**Wireframe overlay:** `w`, the Wire button or Settings › Scene draws every triangle edge over any render mode, with its own opacity slider.
**Pixel modes:** quadrants (the default), half blocks, braille, dots, ASCII.

### Slicer preview

Press `L` (or Slice › Slicer preview, or the **Layers** button) to see the model as printed up to one layer.
Everything above the layer is cut away. The cross-section shows in orange and the current layer is outlined. Printed
layers show as lines once they are big enough to see, and a faint frame marks the full model. Step through the
layers with PgUp / PgDn (or `}` / `{`). `)` / `(` move ten layers, and Home / End jump to the first and last. The
layer height (default 0.2) and the position are in Settings › Slicer. The status bar shows the layer number and its
height (z). On the command line, use `--layers`, `--layer N` and `--layer-height H`.

While the preview is on, a **layer gauge** stands at the right of the 3D view. The top is the last layer and printed
layers are filled orange. Click or drag anywhere on it to jump to that layer; dragging to the top or bottom reaches
the last or first layer. The wheel over it moves one layer (Shift: ten), and ▲ / ▼ step one. Hovering shows the
layer under the pointer. Beside the track, a bar shows how much material each layer prints (its cross-section
area), so you can see where the model is thick or thin.

A **layer map** at the top of the view shows the current layer flat, from above, as the printer lays it down. It
fills the layer's inside (holes stay open) on a grid, keeps its place and scale while you step, and shows the layer
below faintly. Parts of the layer with nothing under them (overhangs, which need support or bridging) are red, and
the caption gives the layer's area and its overhang. The wheel over the map also steps layers. `V` (or Slice › Layer
map, or Settings › Slicer) hides or shows it.

### Objects and groups

Press `X` (Render › Objects, or the **Objects** button) to paint every **object** in its own colour and draw a box
around it in the same colour. This helps plan multi-colour or multi-filament prints: each object is a part you could
give another filament. stlview works out the objects when it loads a file. An object is a part joined by shared
edges, so parts that only touch at a corner or meet at a non-manifold edge stay separate, and a group boundary always
splits them. Objects are numbered by size, largest first. The information panel shows how many there are and how many
are tiny (under 0.5 % of the surface: slivers and chips a modeller left behind). Settings › Scene › Object colours
keeps the boxes without the paint. Every **group** also gets a dashed white box, slightly larger, around all of its
objects. A group is one `solid … endsolid` block of a multi-solid ASCII STL file. The information
panel lists the object count and the group names, and a click reports the group of the triangle you clicked.
Multi-solid ASCII files keep their groups when saved as ASCII (binary STL cannot hold groups). Try it with
`stlview --generate assembly --objects`: six objects in two groups.

### Supports

Press `U` (Tools › Supports, or the **Supports** button) to see the supports a print would need. The model stands on
them in the view, and the supports are drawn in light blue. They are rebuilt in the background whenever you change
the model or an option. Choose the type in Settings › Supports (or press `Y` for the next type). Each type loads its
own sensible values:

| Type | For | What you get |
|---|---|---|
| Normal | FDM | straight pillars under every overhang, with a tapered tip that leaves a small gap under the model, a wide foot on the bed, and a small tip where a pillar has to stand on the model itself |
| Tree | FDM | branches from the overhangs that join into thicker trunks at 45° or steeper: less material and fewer marks. A branch that would pass through the model becomes a straight pillar instead |
| Resin | SLA / MSLA | thin pillars whose pointed tips touch the model, the model lifted off the plate, a raft under everything and zigzag braces between neighbouring pillars |

Settings › Supports also has:

- **Overhang angle:** how steeply a face must face down to need support.
- **Spacing:** the distance between support points.
- **Diameter**, **Tip diameter** and **Tip length**.
- **Gap (top Z):** the space left under the model (0 lets resin tips touch).
- **Elevation:** how far the model is lifted above the plate or raft. For resin, this is the distance from the base.
- **Raft** and its **thickness**.
- **Plate only:** no supports standing on the model.
- **Braces.**
- **Islands:** also support the lowest point of parts that start in mid-air, which a grid alone can miss.

The info panel shows the type, how many points and pillars there are, the support volume and how far the model is
lifted. The slicer preview (`L`) slices the model with its supports and raft, as they will print.

Press `E` (File › Save with supports…) to save the model lifted onto its supports as a new STL file. The open file is
not changed. A name ending in `.ascii.stl` writes text, keeping the model's solids and a `supports` solid apart.

From the command line, use `--supports normal|tree|resin`, followed by any of `--support-angle`,
`--support-spacing`, `--support-diameter`, `--support-tip`, `--support-tip-length`, `--support-gap`, `--elevation`,
`--raft` / `--no-raft`, `--raft-thickness`, `--plate-only`, `--braces` / `--no-braces`. With `--save out.stl`, the
saved file holds the model on its supports:

    stlview part.stl --supports resin --elevation 8 --save part-resin.stl

### Best print orientation

Press `P` (or Tools › Best print orientation, or the **Orient** button). stlview tries hundreds of ways to lay the
model on the bed and turns it onto the one that needs the least support. It prefers poses where a real face rests on
the bed, and lower ones when everything else is equal. Overhangs show in orange-red. The bed shows the support
footprint in red, which is where support material would stand. The information panel gives the support share and
the contact area.

- `P` again shows the next choice (up to six, each at least 20° from the others).
- Tools › Undo the orientation goes back to the file's position.
- `W` (File › Save position to file) asks first, then writes the model as shown into the file it came from. The
  file keeps its format (binary or ASCII).

On the command line, `--orient` does the same before `--png`, `--print` or `--save`, and `--orient --info` lists
the choices.

Loading and repairs run in the background, so the interface keeps responding while a 100 MB file loads.

### Command line

```bash
stlview model.stl --png out.png --size 1920x1080 --material gold --view iso
```

```bash
stlview model.stl --info          # size, volume, area, shells, watertight, genus, overhangs...
```

```bash
stlview model.stl --repair --bed --save fixed.stl
```

```bash
stlview model.stl --orient --save model-for-print.stl
```

```bash
stlview --generate torus --print --size 80x30 --color normals
```

Options: `--print`, `--png FILE`, `--info`, `--save FILE` (with `--ascii`), `--size`, `--generate box|sphere|cylinder|cone|torus|gear|assembly`,
`--up z|y|x`, `--repair`, `--bed`, `--orient`, `--mode`, `--color`, `--material`, `--colormap`, `--light`, `--pixels`,
`--view`, `--theme`, `--ortho`, `--wire`, `--objects`, `--supports T` (and the support options above), `--layers`, `--layer N`, `--layer-height H`, `--edges`, `--bounds`, `--axes`, `--no-grid`, `--no-shadow`, `--no-ao`,
`--no-outline`, `--256`, `--no-browser`, `--no-panel`. Run `stlview --help` for the details.

## Using the library

Include `<stlx/stlx.h>` and link `build/libstlx.a` (plus `-pthread`). It has no other dependencies.

```cpp
#include <cstdio>
#include <fstream>
#include <stlx/stlx.h>

int main() {
    stlx::Mesh mesh;
    std::string error;
    if (!stlx::loadStl("part.stl", mesh, error)) return 1;   // binary or ASCII, any size

    stlx::MeshStats s = stlx::analyze(mesh);                 // volume, area, shells, open edges, genus...
    std::printf("%s, volume %.1f\n", s.verdict().c_str(), s.volume);

    stlx::repair(mesh);                                      // weld, drop degenerates, fix orientation

    std::vector<stlx::PrintOrientation> best = stlx::findPrintOrientations(mesh);
    if (!best.empty()) stlx::orientForPrint(mesh, best[0]);  // least support, on the bed

    stlx::Framebuffer fb(1280, 720);
    stlx::Camera cam;
    cam.setView(stlx::View::Iso);
    cam.frame(mesh.bounds(), fb.aspect());

    stlx::RenderOptions o;
    o.colorMode = stlx::ColorMode::Height;
    stlx::findMaterial("copper", o.material);

    stlx::Renderer renderer;                                 // uses every core
    renderer.render(mesh, cam, o, fb);
    std::ofstream("part.ppm", std::ios::binary) << fb.ppm();
    stlx::saveStl("fixed.stl", mesh, stlx::StlFormat::Binary, error);
}
```

| Header | Contents |
|---|---|
| `stlx/math.h` | vectors, 4 × 4 matrices, boxes, rays, colours |
| `stlx/mesh.h` | `Mesh`: an indexed triangle mesh, welded on load, with groups (the solids of a file); transform, centre, place on bed, weld, clean up |
| `stlx/stl_io.h` | `loadStl`, `loadStlFromMemory`, `saveStl`, `encodeStl`: binary and ASCII, VisCAM / Materialise colours, safe on damaged files |
| `stlx/analysis.h` | `analyze`, edges, shells (objects), overhangs, `orientConsistently`, `repair`, `simplify`, `sliceZ`, `layerAt`, `layerAreas`, `labelObjects` |
| `stlx/orient.h` | `findPrintOrientations`, `orientForPrint`: the best ways to lay a model on a printer's bed |
| `stlx/support.h` | `generateSupports` (normal, tree, resin; lift, raft, braces, islands), `withSupports`: supports as a mesh, ready to save with the model |
| `stlx/primitives.h` | box, sphere, cylinder, cone, torus, gear |
| `stlx/camera.h` | orbit camera: views, framing, perspective / orthographic, picking rays |
| `stlx/render.h` | `Renderer` (multithreaded software rasterizer), `RenderOptions` (modes, materials, colormaps, layer preview, object boxes), `pick`, `project`, `renderLayer` (one layer from above) |

### In a Graphicx app

`MeshView` is a Graphicx widget with mouse and key controls, a turntable, a gizmo, picking and measuring.
`LayerGauge` (a mouse-driven layer picker with a material profile) and `LayerMap` (one layer from above) are the
slicer preview's widgets, reusable on their own. Link
`build/libstlx-gfx.a`, `build/libstlx.a` and Graphicx.

```cpp
#include <graphicx/tui.h>
#include <stlx/gfx/gfx.h>

int main(int argc, char** argv) {
    stlx::Mesh mesh;
    std::string error;
    if (argc < 2 || !stlx::loadStl(argv[1], mesh, error)) return 2;

    gfx::ui::App app(gfx::theme("blue"));
    stlx::MeshView view;
    view.setMesh(&mesh);
    view.autoRotate = true;
    app.bindKey('q', [&]() { app.quit(); });
    app.setLayout(gfx::ui::column().add(view, gfx::ui::flex()));
    app.focus(view);
    app.run(30);
}
```

To print a picture without an app, use `stlx::printMesh(mesh, columns, rows, options, pixelMode, view)`.
To get a `gfx::Image`, use `stlx::toImage(framebuffer)`.

The `examples/` folder has `render-ppm`, `analyze` (core library only), `print` and `viewer`.

## Design

[spec.md](spec.md) covers the decisions, requirements, how each part works, measurements and open problems.

## License

MIT, © 2026 Gustavo Campos. The sample models in the screenshots are not part of this repository.

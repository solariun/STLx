// STLx example (Graphicx adapter): the smallest interactive viewer - one
// MeshView filling the terminal.  Drag to orbit, wheel to zoom, q quits.
//
//   ./bin/example-viewer model.stl
// SPDX-License-Identifier: MIT
#include <cstdio>

#include <graphicx/tui.h>
#include <stlx/gfx/gfx.h>

int main(int argc, char** argv) {
    stlx::Mesh mesh;
    std::string error;
    if (argc < 2 || (!stlx::loadStl(argv[1], mesh, error) && !stlx::makePrimitive(argv[1], mesh))) {
        std::fprintf(stderr, "usage: %s model.stl|torus|gear...\n%s\n", argv[0], error.c_str());
        return 2;
    }
    gfx::ui::App app(gfx::theme("blue"));
    stlx::MeshView view;
    view.setMesh(&mesh);
    view.autoRotate = true;
    app.bindKey('q', [&]() { app.quit(); });
    app.bindKey(' ', [&]() { view.autoRotate = !view.autoRotate; });
    app.setLayout(gfx::ui::column().add(view, gfx::ui::flex()));
    app.focus(view);
    app.run(30);
    return 0;
}

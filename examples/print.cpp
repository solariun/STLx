// STLx example (Graphicx adapter): print a model into the terminal, one
// picture per pixel mode, no interface at all.
//
//   ./bin/example-print model.stl [columns rows]
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <iostream>

#include <stlx/gfx/gfx.h>

int main(int argc, char** argv) {
    stlx::Mesh mesh;
    std::string error;
    if (argc < 2 || (!stlx::loadStl(argv[1], mesh, error) && !stlx::makePrimitive(argv[1], mesh))) {
        std::fprintf(stderr, "usage: %s model.stl|torus|gear... [columns rows]\n%s\n", argv[0], error.c_str());
        return 2;
    }
    int cols = argc > 3 ? std::atoi(argv[2]) : 60, rows = argc > 3 ? std::atoi(argv[3]) : 20;
    stlx::RenderOptions o;
    stlx::findMaterial("orange", o.material);
    std::cout << stlx::printMesh(mesh, cols, rows, o, gfx::ui::PixelMode::HalfBlocks);
    o.colorMode = stlx::ColorMode::Height;
    std::cout << stlx::printMesh(mesh, cols, rows, o, gfx::ui::PixelMode::Quadrants, stlx::View::Front);
    return 0;
}

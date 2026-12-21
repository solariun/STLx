// STLx example (core library only, no Graphicx): load an STL, print its
// statistics and render it to a PPM picture.
//
//   ./bin/example-render-ppm model.stl out.ppm [width height] [mode] [color] [material]
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>

#include <stlx/stlx.h>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: " << argv[0] << " model.stl out.ppm [width height] [mode] [color] [material]\n";
        return 2;
    }
    stlx::Mesh mesh;
    std::string error;
    stlx::StlInfo info;
    if (!stlx::loadStl(argv[1], mesh, error, stlx::LoadOptions(), &info)) {
        if (!stlx::makePrimitive(argv[1], mesh)) {
            std::cerr << error << "\n";
            return 1;
        }
    }
    stlx::MeshStats s = stlx::analyze(mesh);
    std::printf("%s: %zu triangles, %zu vertices, %s, size %.2f x %.2f x %.2f, volume %.2f, area %.2f, %zu shells\n",
                mesh.name.c_str(), s.triangles, s.vertices, s.verdict().c_str(), s.size.x, s.size.y, s.size.z, s.volume,
                s.surfaceArea, s.shells);
    int w = argc > 4 ? std::atoi(argv[3]) : 640, h = argc > 4 ? std::atoi(argv[4]) : 480;
    stlx::RenderOptions o;
    if (argc > 5) stlx::parseRenderMode(argv[5], o.mode);
    if (argc > 6) stlx::parseColorMode(argv[6], o.colorMode);
    if (argc > 7) stlx::findMaterial(argv[7], o.material);
    stlx::Framebuffer fb(w, h);
    stlx::Camera cam;
    cam.setView(stlx::View::Iso);
    cam.frame(mesh.bounds(), fb.aspect());
    stlx::Renderer r;
    r.render(mesh, cam, o, fb);
    std::printf("rendered %dx%d in %.1f ms on %d threads\n", w, h, r.stats().milliseconds, r.stats().threads);
    std::ofstream(argv[2], std::ios::binary) << fb.ppm();
    return 0;
}

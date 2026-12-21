// STLx example (core library only): print a mesh report, optionally repair
// and save it.
//
//   ./bin/example-analyze model.stl [repaired.stl]
// SPDX-License-Identifier: MIT
#include <cstdio>

#include <stlx/stlx.h>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s model.stl [repaired.stl]\n", argv[0]);
        return 2;
    }
    stlx::Mesh mesh;
    std::string error;
    if (!stlx::loadStl(argv[1], mesh, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    stlx::MeshStats s = stlx::analyze(mesh);
    std::printf("%-12s %zu\n%-12s %zu\n%-12s %.3f x %.3f x %.3f\n%-12s %.3f\n%-12s %.3f\n%-12s %zu\n%-12s %s\n",
                "triangles", s.triangles, "vertices", s.vertices, "size", s.size.x, s.size.y, s.size.z, "volume", s.volume,
                "area", s.surfaceArea, "shells", s.shells, "verdict", s.verdict().c_str());
    if (argc > 2) {
        stlx::RepairReport r = stlx::repair(mesh, mesh.bounds().diagonal() * 1e-6f);
        std::printf("repair: %s\n", r.summary().c_str());
        if (!stlx::saveStl(argv[2], mesh, stlx::StlFormat::Binary, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
    }
    return 0;
}

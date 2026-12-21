// ============================================================================
//  STLx - load, analyse and render STL meshes.  C++11, no dependencies.
//  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   include/stlx/stl_io.h
//
//  What this file does
//  -------------------
//  Reads and writes STL files, both kinds:
//    binary  80-byte header, uint32 count, 50 bytes per triangle (normal,
//            3 corners, uint16 attribute), little endian
//    ASCII   "solid name / facet normal ... / outer loop / vertex ... /
//            endloop / endfacet / endsolid"
//  Binary files that start with "solid" (common) are recognised by their
//  size (84 + 50 * count).  Colour extensions of binary STL are read:
//    VisCAM / SolidView  attribute bit 15 set = 5-5-5 RGB colour per facet
//    Materialise Magics  "COLOR=" in the header = default colour; bit 15
//                        clear = 5-5-5 BGR colour per facet
//
//  Files are untrusted input: counts are checked against the file size,
//  NaN / infinite coordinates are rejected (or skipped, LoadOptions), and
//  a triangle limit protects memory.
//
//      stlx::Mesh mesh;
//      std::string error;
//      if (!stlx::loadStl("part.stl", mesh, error)) std::cerr << error;
// ============================================================================
#ifndef STLX_STL_IO_H
#define STLX_STL_IO_H

#include <cstddef>
#include <string>

#include "mesh.h"

namespace stlx {

enum class StlFormat { Unknown, Ascii, Binary };

struct LoadOptions {
    LoadOptions() : maxTriangles(100000000), skipInvalid(true), keepDegenerate(false) {}
    size_t maxTriangles;  // more than this: error (default 100 M)
    bool skipInvalid;     // NaN / infinite corners: skip the facet (true) or fail
    bool keepDegenerate;  // keep zero-area facets (default: dropped)
};

// What the loader found besides the mesh.
struct StlInfo {
    StlInfo() : format(StlFormat::Unknown), declaredTriangles(0), skipped(0), degenerate(0), colored(false), fileSize(0) {}
    StlFormat format;
    std::string header;        // binary: the 80-byte header (printable part); ASCII: the solid's name
    size_t declaredTriangles;  // binary: the count field; ASCII: facets read
    size_t skipped;            // facets with NaN / infinite corners
    size_t degenerate;         // zero-area facets dropped
    bool colored;              // per-facet colours found
    size_t fileSize;
};

// "ascii", "binary", "unknown".
const char* formatName(StlFormat format);
// Which kind `data` holds (by size, then by the "solid" / "facet" words).
StlFormat detectStlFormat(const unsigned char* data, size_t size);

bool loadStl(const std::string& path, Mesh& mesh, std::string& error, const LoadOptions& options = LoadOptions(),
             StlInfo* info = 0);
bool loadStlFromMemory(const unsigned char* data, size_t size, Mesh& mesh, std::string& error,
                       const LoadOptions& options = LoadOptions(), StlInfo* info = 0);

// The file's bytes.  Binary keeps per-facet colours (VisCAM style) when the
// mesh has them.  The normals written are the computed ones.
std::string encodeStl(const Mesh& mesh, StlFormat format = StlFormat::Binary);
// Writes atomically (a temporary file renamed over `path`).
bool saveStl(const std::string& path, const Mesh& mesh, StlFormat format, std::string& error);

}  // namespace stlx

#endif

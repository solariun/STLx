// STLx - src/stl_io.cpp: STL reading and writing (binary and ASCII).
// SPDX-License-Identifier: MIT
#include "stlx/stl_io.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace stlx {

namespace {

std::uint32_t le32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}
float lef(const unsigned char* p) {
    std::uint32_t u = le32(p);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}
Vec3 lev(const unsigned char* p) { return Vec3(lef(p), lef(p + 4), lef(p + 8)); }

void put32(std::string& s, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 255));
}
void putf(std::string& s, float f) {
    std::uint32_t u;
    std::memcpy(&u, &f, 4);
    put32(s, u);
}
void putv(std::string& s, const Vec3& v) {
    putf(s, v.x);
    putf(s, v.y);
    putf(s, v.z);
}

std::string printable(const unsigned char* p, size_t n) {
    std::string s;
    for (size_t i = 0; i < n && p[i]; ++i) s.push_back(p[i] >= 32 && p[i] < 127 ? static_cast<char>(p[i]) : ' ');
    while (!s.empty() && s[s.size() - 1] == ' ') s.erase(s.size() - 1);
    return s;
}

Color from555(unsigned v, bool bgr) {
    int a = v & 31, b = (v >> 5) & 31, c = (v >> 10) & 31;
    int r = bgr ? a : c, g = b, bl = bgr ? c : a;
    return color(r * 255 / 31, g * 255 / 31, bl * 255 / 31);
}

bool addFacet(Mesh& mesh, const Vec3* v, const Vec3& n, const Color* col, const LoadOptions& o, StlInfo& info,
              std::string& error) {
    if (!isFinite(v[0]) || !isFinite(v[1]) || !isFinite(v[2])) {
        if (!o.skipInvalid) {
            error = "facet with a NaN or infinite coordinate";
            return false;
        }
        ++info.skipped;
        return true;
    }
    if (!o.keepDegenerate && !(triangleArea(v[0], v[1], v[2]) > 0)) {
        ++info.degenerate;
        return true;
    }
    if (mesh.triangleCount() >= o.maxTriangles) {
        error = "more triangles than the limit";
        return false;
    }
    Vec3 fn = isFinite(n) ? n : Vec3();
    if (col)
        mesh.addTriangle(v[0], v[1], v[2], fn, *col);
    else
        mesh.addTriangle(v[0], v[1], v[2], fn);
    return true;
}

bool loadBinary(const unsigned char* d, size_t size, Mesh& mesh, std::string& error, const LoadOptions& o,
                StlInfo& info) {
    if (size < 84) {
        error = "binary STL shorter than its 84-byte header";
        return false;
    }
    size_t count = le32(d + 80);
    info.declaredTriangles = count;
    info.header = printable(d, 80);
    size_t room = (size - 84) / 50;
    if (count > room) {
        error = "binary STL says " + std::to_string(static_cast<unsigned long long>(count)) +
                " triangles but the file holds " + std::to_string(static_cast<unsigned long long>(room));
        return false;
    }
    if (count > o.maxTriangles) {
        error = "binary STL has more triangles than the limit";
        return false;
    }
    // Colours: Materialise ("COLOR=" in the header) or VisCAM (bit 15 set).
    const char* hdr = reinterpret_cast<const char*>(d);
    bool magics = false;
    Color defaultColor = color(200, 200, 200);
    for (size_t i = 0; i + 10 <= 80; ++i)
        if (std::memcmp(hdr + i, "COLOR=", 6) == 0) {
            magics = true;
            defaultColor = color(d[i + 6], d[i + 7], d[i + 8]);
            break;
        }
    bool anyColor = false;
    for (size_t i = 0; i < count && !anyColor; ++i) {
        unsigned attr = d[84 + i * 50 + 48] | (d[84 + i * 50 + 49] << 8);
        if (magics ? (attr & 0x8000) == 0 && attr != 0 : (attr & 0x8000) != 0) anyColor = true;
    }
    info.colored = anyColor;
    mesh.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const unsigned char* f = d + 84 + i * 50;
        Vec3 n = lev(f), v[3] = {lev(f + 12), lev(f + 24), lev(f + 36)};
        unsigned attr = f[48] | (f[49] << 8);
        Color c = defaultColor;
        if (anyColor) {
            if (magics) {
                if ((attr & 0x8000) == 0) c = from555(attr, true);
            } else if (attr & 0x8000) {
                c = from555(attr, false);
            }
        }
        if (!addFacet(mesh, v, n, anyColor ? &c : 0, o, info, error)) return false;
    }
    return true;
}

// ASCII: a tiny tokenizer over the buffer.
struct Lexer {
    const char* p;
    const char* end;
    size_t line;
    void skip() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '\f' || *p == '\v')) {
            if (*p == '\n') ++line;
            ++p;
        }
    }
    bool word(std::string& w) {
        skip();
        w.clear();
        while (p < end && !(*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '\f' || *p == '\v')) {
            if (w.size() < 256) w.push_back(*p);
            ++p;
        }
        return !w.empty();
    }
    bool number(float& f) {
        std::string w;
        if (!word(w)) return false;
        char* e = 0;
        errno = 0;
        double v = std::strtod(w.c_str(), &e);
        if (e == w.c_str() || *e) return false;
        f = static_cast<float>(v);
        return true;
    }
    std::string restOfLine() {
        std::string s;
        while (p < end && (*p == ' ' || *p == '\t')) ++p;
        while (p < end && *p != '\n' && *p != '\r') {
            if (s.size() < 256) s.push_back(*p >= 32 && *p < 127 ? *p : ' ');
            ++p;
        }
        return s;
    }
};

bool lowerEq(const std::string& a, const char* b) {
    size_t n = std::strlen(b);
    if (a.size() != n) return false;
    for (size_t i = 0; i < n; ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c != b[i]) return false;
    }
    return true;
}

bool loadAscii(const unsigned char* d, size_t size, Mesh& mesh, std::string& error, const LoadOptions& o,
               StlInfo& info) {
    Lexer lx = {reinterpret_cast<const char*>(d), reinterpret_cast<const char*>(d) + size, 1};
    std::string w;
    if (!lx.word(w) || !lowerEq(w, "solid")) {
        error = "ASCII STL must start with \"solid\"";
        return false;
    }
    info.header = lx.restOfLine();
    mesh.name = info.header;
    mesh.beginGroup(info.header);  // each solid a group (dropped when there is one)
    mesh.reserve(size / 250);
    bool ended = false;
    for (;;) {
        if (!lx.word(w)) {
            // Tolerate a missing endsolid after facets; nothing at all is a cut file.
            if (!ended && info.declaredTriangles == 0) {
                error = "ASCII STL ends before any facet";
                return false;
            }
            break;
        }
        if (lowerEq(w, "endsolid")) {
            ended = true;
            lx.restOfLine();
            // Some files hold several solids: go on with the next one.
            if (!lx.word(w)) break;
            if (!lowerEq(w, "solid")) {
                error = "unexpected \"" + w + "\" after endsolid at line " + std::to_string(static_cast<unsigned long long>(lx.line));
                return false;
            }
            mesh.beginGroup(lx.restOfLine());
            continue;
        }
        if (!lowerEq(w, "facet")) {
            error = "expected \"facet\" at line " + std::to_string(static_cast<unsigned long long>(lx.line)) + ", got \"" + w + "\"";
            return false;
        }
        Vec3 n, v[3];
        if (!lx.word(w) || !lowerEq(w, "normal") || !lx.number(n.x) || !lx.number(n.y) || !lx.number(n.z)) {
            error = "bad facet normal at line " + std::to_string(static_cast<unsigned long long>(lx.line));
            return false;
        }
        if (!lx.word(w) || !lowerEq(w, "outer") || !lx.word(w) || !lowerEq(w, "loop")) {
            error = "expected \"outer loop\" at line " + std::to_string(static_cast<unsigned long long>(lx.line));
            return false;
        }
        for (int k = 0; k < 3; ++k)
            if (!lx.word(w) || !lowerEq(w, "vertex") || !lx.number(v[k].x) || !lx.number(v[k].y) || !lx.number(v[k].z)) {
                error = "bad vertex at line " + std::to_string(static_cast<unsigned long long>(lx.line));
                return false;
            }
        if (!lx.word(w) || !lowerEq(w, "endloop") || !lx.word(w) || !lowerEq(w, "endfacet")) {
            error = "expected \"endloop endfacet\" at line " + std::to_string(static_cast<unsigned long long>(lx.line)) +
                    " (only triangles are allowed)";
            return false;
        }
        ++info.declaredTriangles;
        if (!addFacet(mesh, v, n, 0, o, info, error)) return false;
    }
    return true;
}

std::string fmt(float f) {
    char b[32];
    std::snprintf(b, sizeof b, "%.7e", static_cast<double>(f));
    return b;
}

}  // namespace

namespace {
// The 5 bytes at p equal `w` (lower case), ignoring case.
bool strncaseeq(const unsigned char* p, const char* w) {
    for (int k = 0; k < 5; ++k) {
        unsigned char c = p[k];
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
        if (c != static_cast<unsigned char>(w[k])) return false;
    }
    return true;
}
}  // namespace

const char* formatName(StlFormat f) {
    return f == StlFormat::Ascii ? "ascii" : (f == StlFormat::Binary ? "binary" : "unknown");
}

StlFormat detectStlFormat(const unsigned char* d, size_t size) {
    if (size >= 84) {
        size_t count = le32(d + 80);
        if (count <= (size - 84) / 50 && 84 + count * 50 == size) return StlFormat::Binary;
    }
    // "solid" followed (soon) by "facet" or "endsolid": ASCII.
    size_t i = 0;
    while (i < size && (d[i] == ' ' || d[i] == '\t' || d[i] == '\r' || d[i] == '\n')) ++i;
    if (size - i >= 5 && strncaseeq(d + i, "solid")) {
        size_t lim = size < i + 4096 ? size : i + 4096;
        for (size_t j = i + 5; j + 5 <= lim; ++j)
            if (strncaseeq(d + j, "facet") || strncaseeq(d + j, "endso")) return StlFormat::Ascii;
        // Non-printable bytes near the start: binary with a "solid" header.
        for (size_t j = i; j < lim; ++j)
            if (d[j] == 0 || d[j] > 126) return size >= 84 ? StlFormat::Binary : StlFormat::Unknown;
        return StlFormat::Ascii;
    }
    return size >= 84 ? StlFormat::Binary : StlFormat::Unknown;
}

bool loadStlFromMemory(const unsigned char* data, size_t size, Mesh& mesh, std::string& error,
                       const LoadOptions& options, StlInfo* infoOut) {
    StlInfo info;
    info.fileSize = size;
    mesh.clear();
    error.clear();
    info.format = detectStlFormat(data, size);
    bool ok;
    if (info.format == StlFormat::Ascii)
        ok = loadAscii(data, size, mesh, error, options, info);
    else if (info.format == StlFormat::Binary)
        ok = loadBinary(data, size, mesh, error, options, info);
    else {
        error = "not an STL file (too short)";
        ok = false;
    }
    mesh.finishBuilding();
    if (!ok) mesh.clear();
    if (infoOut) *infoOut = info;
    return ok;
}

bool loadStl(const std::string& path, Mesh& mesh, std::string& error, const LoadOptions& options, StlInfo* info) {
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }
    struct stat st;
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        error = path + ": not a regular file";
        return false;
    }
    std::string buf;
    try {
        buf.resize(static_cast<size_t>(st.st_size));
    } catch (...) {
        ::close(fd);
        error = path + ": file too large";
        return false;
    }
    size_t got = 0;
    while (got < buf.size()) {
        ssize_t n = ::read(fd, &buf[got], buf.size() - got);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        got += static_cast<size_t>(n);
    }
    ::close(fd);
    buf.resize(got);
    bool ok = loadStlFromMemory(reinterpret_cast<const unsigned char*>(buf.data()), buf.size(), mesh, error, options, info);
    if (!ok) error = path + ": " + error;
    if (ok && mesh.name.empty()) {
        size_t s = path.find_last_of('/');
        std::string base = s == std::string::npos ? path : path.substr(s + 1);
        size_t dot = base.find_last_of('.');
        mesh.name = dot == std::string::npos ? base : base.substr(0, dot);
    }
    return ok;
}

std::string encodeStl(const Mesh& mesh, StlFormat format) {
    std::string out;
    if (format == StlFormat::Ascii) {
        std::string name;
        for (size_t i = 0; i < mesh.name.size(); ++i) {
            char c = mesh.name[i];
            name.push_back(c >= 33 && c < 127 ? c : '_');
        }
        if (name.empty()) name = "stlx";
        // One solid per group (a multi-solid file), else one.
        size_t groups = mesh.hasGroups() ? mesh.groupNames.size() : 1;
        for (size_t g = 0; g < groups; ++g) {
            std::string gname = name;
            if (mesh.hasGroups()) {
                gname.clear();
                for (size_t i = 0; i < mesh.groupNames[g].size(); ++i) {
                    char c = mesh.groupNames[g][i];
                    gname.push_back(c >= 33 && c < 127 ? c : '_');
                }
                if (gname.empty()) gname = "group" + std::to_string(static_cast<unsigned long long>(g + 1));
            }
            out += "solid " + gname + "\n";
            for (size_t i = 0; i < mesh.triangleCount(); ++i) {
                if (mesh.hasGroups() && mesh.groupOf[i] != g) continue;
                Vec3 n = i < mesh.normals.size() ? mesh.normals[i] : Vec3();
                out += "  facet normal " + fmt(n.x) + " " + fmt(n.y) + " " + fmt(n.z) + "\n    outer loop\n";
                for (int k = 0; k < 3; ++k) {
                    const Vec3& v = mesh.corner(i, k);
                    out += "      vertex " + fmt(v.x) + " " + fmt(v.y) + " " + fmt(v.z) + "\n";
                }
                out += "    endloop\n  endfacet\n";
            }
            out += "endsolid " + gname + "\n";
        }
        return out;
    }
    out.reserve(84 + mesh.triangleCount() * 50);
    std::string hdr = "STLx binary STL";
    if (!mesh.name.empty()) hdr += ": " + mesh.name;
    // Never start a binary header with "solid" (readers would guess ASCII).
    hdr.resize(80, ' ');
    out += hdr;
    put32(out, static_cast<std::uint32_t>(mesh.triangleCount()));
    bool col = mesh.hasColors();
    for (size_t i = 0; i < mesh.triangleCount(); ++i) {
        putv(out, i < mesh.normals.size() ? mesh.normals[i] : Vec3());
        for (int k = 0; k < 3; ++k) putv(out, mesh.corner(i, k));
        unsigned attr = 0;
        if (col) {
            Color c = mesh.colors[i];
            attr = 0x8000u | ((c.r >> 3) << 10) | ((c.g >> 3) << 5) | (c.b >> 3);
        }
        out.push_back(static_cast<char>(attr & 255));
        out.push_back(static_cast<char>(attr >> 8));
    }
    return out;
}

bool saveStl(const std::string& path, const Mesh& mesh, StlFormat format, std::string& error) {
    std::string data = encodeStl(mesh, format == StlFormat::Unknown ? StlFormat::Binary : format);
    std::string tmp = path + ".XXXXXX";
    std::vector<char> name(tmp.begin(), tmp.end());
    name.push_back('\0');
    int fd = ::mkstemp(&name[0]);
    if (fd < 0) {
        error = path + ": " + std::strerror(errno);
        return false;
    }
    size_t done = 0;
    while (done < data.size()) {
        ssize_t n = ::write(fd, data.data() + done, data.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            error = path + ": " + std::strerror(errno);
            ::close(fd);
            ::unlink(&name[0]);
            return false;
        }
        done += static_cast<size_t>(n);
    }
    ::fchmod(fd, 0644);
    if (::close(fd) != 0 || ::rename(&name[0], path.c_str()) != 0) {
        error = path + ": " + std::strerror(errno);
        ::unlink(&name[0]);
        return false;
    }
    return true;
}

}  // namespace stlx

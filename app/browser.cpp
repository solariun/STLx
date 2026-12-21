// stlview - app/browser.cpp: the STL file tree.
// SPDX-License-Identifier: MIT
#include "browser.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

namespace stlview {

bool isStlName(const std::string& n) {
    if (n.size() < 5) return false;
    std::string e = n.substr(n.size() - 4);
    for (size_t i = 0; i < e.size(); ++i)
        if (e[i] >= 'A' && e[i] <= 'Z') e[i] = static_cast<char>(e[i] - 'A' + 'a');
    return e == ".stl";
}

std::string humanSize(unsigned long long b) {
    char s[32];
    if (b < 1024) std::snprintf(s, sizeof s, "%llu B", b);
    else if (b < 1024ull * 1024) std::snprintf(s, sizeof s, "%.1f KB", b / 1024.0);
    else if (b < 1024ull * 1024 * 1024) std::snprintf(s, sizeof s, "%.1f MB", b / (1024.0 * 1024));
    else std::snprintf(s, sizeof s, "%.2f GB", b / (1024.0 * 1024 * 1024));
    return s;
}

std::string absolutePath(const std::string& path) {
    char buf[PATH_MAX];
    if (::realpath(path.empty() ? "." : path.c_str(), buf)) return buf;
    return path;
}

namespace {

bool skipDir(const std::string& n) {
    if (n.empty() || n[0] == '.') return true;
    static const char* skip[] = {"node_modules", "__pycache__", "build", "Library", "venv", "target", "DerivedData"};
    for (size_t i = 0; i < sizeof skip / sizeof skip[0]; ++i)
        if (n == skip[i]) return true;
    return false;
}

void walk(const std::string& dir, int depth, const ScanLimits& lim, size_t& seen, bool& truncated,
          std::vector<std::pair<std::string, unsigned long long> >& out) {
    if (depth > lim.maxDepth) {
        truncated = true;
        return;
    }
    DIR* d = ::opendir(dir.c_str());
    if (!d) return;
    std::vector<std::string> subdirs;
    while (struct dirent* e = ::readdir(d)) {
        if (++seen > lim.maxEntries) {
            truncated = true;
            break;
        }
        std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        std::string path = dir == "/" ? "/" + name : dir + "/" + name;
        struct stat st;
        if (::lstat(path.c_str(), &st) != 0) continue;  // links are not followed (no loops)
        if (S_ISDIR(st.st_mode)) {
            if (!skipDir(name)) subdirs.push_back(path);
        } else if (S_ISREG(st.st_mode) && isStlName(name)) {
            out.push_back(std::make_pair(path, static_cast<unsigned long long>(st.st_size)));
        }
    }
    ::closedir(d);
    for (size_t i = 0; i < subdirs.size() && !(seen > lim.maxEntries); ++i) walk(subdirs[i], depth + 1, lim, seen, truncated, out);
}

bool lessPath(const std::pair<std::string, unsigned long long>& a, const std::pair<std::string, unsigned long long>& b) {
    return a.first < b.first;
}

}  // namespace

std::vector<std::string> findStlFiles(const std::string& dir, const ScanLimits& lim) {
    std::vector<std::pair<std::string, unsigned long long> > found;
    size_t seen = 0;
    bool trunc = false;
    walk(absolutePath(dir), 0, lim, seen, trunc, found);
    std::sort(found.begin(), found.end(), lessPath);
    std::vector<std::string> out;
    for (size_t i = 0; i < found.size(); ++i) out.push_back(found[i].first);
    return out;
}

FileBrowser::FileBrowser() : truncated_(false) {
    border = false;
    indent = 2;
    onActivate = [this](gfx::ui::TreeNode& n) {
        if (n.id == 1) {
            if (onOpen) onOpen(n.key);
        } else {
            setExpanded(n, !n.expanded);
        }
    };
}

void FileBrowser::scan(const std::string& dir, const std::string& select) {
    root_ = absolutePath(dir);
    std::vector<std::pair<std::string, unsigned long long> > found;
    size_t seen = 0;
    truncated_ = false;
    walk(root_, 0, ScanLimits(), seen, truncated_, found);
    std::sort(found.begin(), found.end(), lessPath);
    files_.clear();
    sizes_.clear();
    for (size_t i = 0; i < found.size(); ++i) {
        files_.push_back(found[i].first);
        sizes_.push_back(found[i].second);
    }
    if (!select.empty()) current_ = select;
    build();
}

void FileBrowser::build() {
    TreeView::select(0);
    root.clear();
    std::map<std::string, gfx::ui::TreeNode*> dirs;
    std::string base = root_ == "/" ? "" : root_;
    gfx::ui::TreeNode* selectMe = 0;
    for (size_t i = 0; i < files_.size(); ++i) {
        const std::string& f = files_[i];
        std::string rel = f.compare(0, base.size() + 1, base + "/") == 0 ? f.substr(base.size() + 1) : f;
        gfx::ui::TreeNode* parent = &root;
        std::string acc;
        size_t pos = 0;
        for (;;) {
            size_t s = rel.find('/', pos);
            if (s == std::string::npos) break;
            std::string part = rel.substr(pos, s - pos);
            acc += (acc.empty() ? "" : "/") + part;
            std::map<std::string, gfx::ui::TreeNode*>::iterator it = dirs.find(acc);
            if (it == dirs.end()) {
                gfx::ui::TreeNode& n = parent->add("\xE2\x96\xB8 " + part + "/", 0, base + "/" + acc);
                n.expanded = true;
                dirs[acc] = &n;
                parent = &n;
            } else {
                parent = it->second;
            }
            pos = s + 1;
        }
        std::string name = rel.substr(pos);
        gfx::ui::TreeNode& leaf = parent->add(name + "  " + humanSize(sizes_[i]), 1, f);
        if (f == current_) selectMe = &leaf;
    }
    if (selectMe) TreeView::select(selectMe);
    else {
        std::vector<gfx::ui::TreeNode*> rows = visibleNodes();
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i]->id == 1) {
                TreeView::select(rows[i]);
                break;
            }
    }
    setCurrent(current_);
}

void FileBrowser::setCurrent(const std::string& path) {
    current_ = path;
    // Walk every node (iteratively) and colour the current one.
    std::vector<gfx::ui::TreeNode*> stack;
    stack.push_back(&root);
    while (!stack.empty()) {
        gfx::ui::TreeNode* n = stack.back();
        stack.pop_back();
        if (n->id == 1) n->useColor = n->key == path;
        if (n->id == 1 && n->key == path) {
            n->color = gfx::hex(0xFFD000);
            if (selectedNode() != n) TreeView::select(n);
        }
        for (size_t i = 0; i < n->children.size(); ++i) stack.push_back(n->children[i].get());
    }
}

void FileBrowser::up() {
    std::string parent = root_;
    size_t s = parent.find_last_of('/');
    if (s == std::string::npos) return;
    parent = s == 0 ? "/" : parent.substr(0, s);
    scan(parent, current_);
}

std::string FileBrowser::neighbour(int dir) const {
    if (files_.empty()) return std::string();
    long at = -1;
    for (size_t i = 0; i < files_.size(); ++i)
        if (files_[i] == current_) at = static_cast<long>(i);
    long n = static_cast<long>(files_.size());
    long next = at < 0 ? 0 : ((at + dir) % n + n) % n;
    return files_[static_cast<size_t>(next)];
}

bool FileBrowser::handle(const gfx::ui::Event& e) {
    if (e.isKey(gfx::terminal::KeyBackspace)) {
        up();
        return true;
    }
    if (e.isChar('.')) {
        rescan();
        return true;
    }
    if (e.isKey(gfx::terminal::KeyRight)) {
        gfx::ui::TreeNode* n = selectedNode();
        if (n && n->id == 1) {
            if (onOpen) onOpen(n->key);
            return true;
        }
    }
    return TreeView::handle(e);
}

}  // namespace stlview

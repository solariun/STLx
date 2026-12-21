// ============================================================================
//  stlview - the STLx terminal viewer.  C++11.  SPDX-License-Identifier: MIT
// ----------------------------------------------------------------------------
//  File:   app/browser.h
//
//  FileBrowser: a tree of a directory and everything below it that holds
//  STL files, and nothing else (folders without STL files anywhere below
//  are left out).  Files show their size.  Enter / a click on a file
//  opens it (onOpen); Backspace goes up one directory (rescans); `.`
//  rescans.  The scan has limits (depth, entries) so pointing it at a home
//  directory stays quick; hidden folders and build / dependency folders
//  are skipped.
// ============================================================================
#ifndef STLVIEW_BROWSER_H
#define STLVIEW_BROWSER_H

#include <functional>
#include <string>
#include <vector>

#include <graphicx/controls.h>

namespace stlview {

struct ScanLimits {
    ScanLimits() : maxDepth(10), maxEntries(60000) {}
    int maxDepth;
    size_t maxEntries;
};

// True for names ending in .stl (any case).
bool isStlName(const std::string& name);
// "1.2 KB", "55.3 MB".
std::string humanSize(unsigned long long bytes);
// The absolute, normalised form of a path ("" stays the current directory).
std::string absolutePath(const std::string& path);
// Every STL file below `dir` (sorted, paths), within the limits.
std::vector<std::string> findStlFiles(const std::string& dir, const ScanLimits& limits = ScanLimits());

class FileBrowser : public gfx::ui::TreeView {
public:
    FileBrowser();
    // Scans `dir` and shows it; keeps `select` (a file path) selected if
    // it is in the tree.
    void scan(const std::string& dir, const std::string& select = std::string());
    void rescan() { scan(root_, current_); }
    void up();  // parent directory
    const std::string& rootDir() const { return root_; }
    size_t fileCount() const { return files_.size(); }
    const std::vector<std::string>& files() const { return files_; }
    bool truncated() const { return truncated_; }
    // Marks `path` as the file being shown (bold, selected).
    void setCurrent(const std::string& path);
    // The file after / before the current one in tree order ("" none).
    std::string neighbour(int direction) const;

    std::function<void(const std::string& path)> onOpen;

    bool handle(const gfx::ui::Event& e);

private:
    void build();
    std::string root_, current_;
    std::vector<std::string> files_;
    std::vector<unsigned long long> sizes_;
    bool truncated_;
};

}  // namespace stlview

#endif

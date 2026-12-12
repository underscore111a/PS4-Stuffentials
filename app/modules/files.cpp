// PS4 Stuffentials - file manager operations.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "modules/files.h"

#include <algorithm>
#include <fstream>

#include "core/log.h"

namespace stf {

void FileBrowser::setRoots(const std::vector<std::string>& roots) {
  roots_ = roots;
  if (path_.empty() && !roots_.empty()) {
    std::string err;
    navigate(roots_[0], &err);
  }
}

bool FileBrowser::navigate(const std::string& target, std::string* error) {
  std::string p = path::normalize(target);
  if (p.empty() || !dirExists(p)) {
    if (error) *error = "not a folder: " + target;
    return false;
  }
  if (!path_.empty() && p != path_) backStack_.push_back(path_);
  if (backStack_.size() > 40) backStack_.erase(backStack_.begin());
  path_ = p;
  cursor = 0;
  refresh();
  return true;
}

bool FileBrowser::goUp() {
  if (path_.empty()) return false;
  if (path_ == "/") return false;
  std::string parent = path::parent(path_);
  if (parent.empty() || parent == path_) return false;
  backStack_.push_back(path_);
  path_ = parent;
  cursor = 0;
  refresh();
  return true;
}

bool FileBrowser::goBack() {
  if (backStack_.empty()) return false;
  path_ = backStack_.back();
  backStack_.pop_back();
  cursor = 0;
  refresh();
  return true;
}

void FileBrowser::refresh() {
  std::vector<DirEntry> raw = listDir(path_);
  if (!filter_.empty()) {
    std::vector<DirEntry> filtered;
    for (const DirEntry& e : raw) {
      if (containsNoCase(e.name, filter_)) filtered.push_back(e);
    }
    raw.swap(filtered);
  }
  std::sort(raw.begin(), raw.end(), [this](const DirEntry& a, const DirEntry& b) {
    if (a.isDir != b.isDir) return a.isDir > b.isDir;
    if (sort_ == SortMode::Size && !a.isDir && a.size != b.size) return a.size > b.size;
    if (sort_ == SortMode::Modified && a.mtime != b.mtime) return a.mtime > b.mtime;
    return toLower(a.name) < toLower(b.name);
  });
  entries_ = std::move(raw);
  clampCursor();
}

void FileBrowser::setSortMode(SortMode m) {
  sort_ = m;
  refresh();
}

const char* FileBrowser::sortLabel() const {
  switch (sort_) {
    case SortMode::Size: return "Size";
    case SortMode::Modified: return "Modified";
    default: return "Name";
  }
}

void FileBrowser::cycleSortMode() {
  int next = ((int)sort_ + 1) % 3;
  setSortMode((SortMode)next);
}

void FileBrowser::setFilter(const std::string& query) {
  filter_ = trim(query);
  refresh();
}

void FileBrowser::clampCursor() {
  if (entries_.empty()) cursor = 0;
  else cursor = std::max(0, std::min(cursor, (int)entries_.size() - 1));
}

const DirEntry* FileBrowser::selected() const {
  if (entries_.empty() || cursor < 0 || cursor >= (int)entries_.size()) return nullptr;
  return &entries_[(size_t)cursor];
}

bool FileBrowser::selectedIsDir() const {
  const DirEntry* e = selected();
  return e && e->isDir;
}

uint64_t FileBrowser::selectedSize() const {
  const DirEntry* e = selected();
  if (!e) return 0;
  if (!e->isDir) return e->size;
  return measureRecursive(path::join(path_, e->name));
}

uint64_t FileBrowser::measureRecursive(const std::string& p, int depth) const {
  if (depth > 8) return 0;
  uint64_t total = 0;
  for (const DirEntry& e : listDir(p, true)) {
    if (e.isDir) total += measureRecursive(path::join(p, e.name), depth + 1);
    else total += e.size;
  }
  return total;
}

std::string FileBrowser::statusLine() const {
  uint64_t files = 0, folders = 0, bytes = 0;
  for (const DirEntry& e : entries_) {
    if (e.isDir) folders++;
    else {
      files++;
      bytes += e.size;
    }
  }
  char buf[256];
  std::snprintf(buf, sizeof buf, "%llu folders \xC2\xB7 %llu files \xC2\xB7 %s", (unsigned long long)folders,
                (unsigned long long)files, formatBytes(bytes).c_str());
  return buf;
}

bool FileBrowser::makeFolder(const std::string& name, std::string* error) {
  std::string n = trim(name);
  if (n.empty()) {
    if (error) *error = "Folder name is empty";
    return false;
  }
  if (n.find('/') != std::string::npos || n.find('\\') != std::string::npos || n == "." || n == "..") {
    if (error) *error = "Invalid folder name";
    return false;
  }
  std::string full = path::join(path_, n);
  if (dirExists(full) || fileExists(full)) {
    if (error) *error = "Already exists: " + n;
    return false;
  }
  if (!ensureDir(full)) {
    if (error) *error = "Cannot create folder (read-only?)";
    return false;
  }
  refresh();
  for (size_t i = 0; i < entries_.size(); i++) {
    if (entries_[i].name == n && entries_[i].isDir) cursor = (int)i;
  }
  return true;
}

bool FileBrowser::renameSelected(const std::string& newName, std::string* error) {
  const DirEntry* e = selected();
  if (!e) {
    if (error) *error = "Nothing selected";
    return false;
  }
  std::string n = trim(newName);
  if (n.empty() || n.find('/') != std::string::npos || n.find('\\') != std::string::npos) {
    if (error) *error = "Invalid name";
    return false;
  }
  std::string from = path::join(path_, e->name);
  std::string to = path::join(path_, n);
  if (from == to) return true;
  if (fileExists(to) || dirExists(to)) {
    if (error) *error = "Already exists: " + n;
    return false;
  }
  if (!renamePath(from, to)) {
    if (error) *error = "Rename failed (read-only?)";
    return false;
  }
  refresh();
  return true;
}

bool FileBrowser::deleteSelected(std::string* error) {
  const DirEntry* e = selected();
  if (!e) {
    if (error) *error = "Nothing selected";
    return false;
  }
  std::string full = path::join(path_, e->name);
  bool ok = e->isDir ? removeDirRecursive(full) : removeFile(full);
  if (!ok) {
    if (error) *error = "Delete failed (read-only?)";
    return false;
  }
  refresh();
  return true;
}

bool FileBrowser::copyRecursive(const std::string& from, const std::string& to,
                                const std::function<bool(uint64_t, uint64_t)>& progress, uint64_t total,
                                uint64_t& done, std::string* error) {
  if (dirExists(from)) {
    if (!ensureDir(to)) {
      if (error) *error = "cannot create " + to;
      return false;
    }
    for (const DirEntry& e : listDir(from, true)) {
      if (!copyRecursive(path::join(from, e.name), path::join(to, e.name), progress, total, done, error))
        return false;
    }
    return true;
  }
  // Stream in chunks so progress stays responsive on large files.
  std::ifstream in(from, std::ios::binary);
  if (!in) {
    if (error) *error = "cannot read " + from;
    return false;
  }
  std::ofstream out(to, std::ios::binary | std::ios::trunc);
  if (!out) {
    if (error) *error = "cannot write " + to;
    return false;
  }
  std::vector<char> buf(256 * 1024);
  while (in) {
    in.read(buf.data(), (std::streamsize)buf.size());
    std::streamsize n = in.gcount();
    if (n <= 0) break;
    out.write(buf.data(), n);
    if (!out) {
      if (error) *error = "write failed (disk full?)";
      return false;
    }
    done += (uint64_t)n;
    if (progress && !progress(done, total)) {
      if (error) *error = "cancelled";
      return false;
    }
  }
  return true;
}

bool FileBrowser::transferSelected(const std::string& destDir, bool move,
                                   const std::function<bool(uint64_t, uint64_t)>& progress, std::string* error) {
  const DirEntry* e = selected();
  if (!e) {
    if (error) *error = "Nothing selected";
    return false;
  }
  std::string from = path::join(path_, e->name);
  std::string to = path::join(destDir, e->name);
  if (path::normalize(from) == path::normalize(to)) {
    if (error) *error = "Source and destination are the same";
    return false;
  }
  if (dirExists(to) || fileExists(to)) {
    if (error) *error = "A file with that name already exists in the destination";
    return false;
  }
  uint64_t total = e->isDir ? measureRecursive(from) : e->size;
  uint64_t done = 0;
  if (!copyRecursive(from, to, progress, total, done, error)) {
    // Clean partial output so a retry does not collide.
    removeDirRecursive(to);
    return false;
  }
  if (move && !removeDirRecursive(from)) removeFile(from);
  refresh();
  logInfo("files: %s %s -> %s (%s)", move ? "moved" : "copied", from.c_str(), to.c_str(),
          formatBytes(done).c_str());
  return true;
}

}  // namespace stf

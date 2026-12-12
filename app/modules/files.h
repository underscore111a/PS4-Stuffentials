// PS4 Stuffentials - file manager operations.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/util.h"

namespace stf {

class FileBrowser {
 public:
  enum class SortMode { Name = 0, Size, Modified };

  void setRoots(const std::vector<std::string>& roots);
  const std::vector<std::string>& roots() const { return roots_; }

  bool navigate(const std::string& path, std::string* error);
  bool goUp();
  bool goBack();
  bool canGoBack() const { return !backStack_.empty(); }
  void refresh();

  void setSortMode(SortMode m);
  SortMode sortMode() const { return sort_; }
  const char* sortLabel() const;
  void cycleSortMode();
  void setFilter(const std::string& query);
  const std::string& filter() const { return filter_; }

  const std::string& path() const { return path_; }
  const std::vector<DirEntry>& entries() const { return entries_; }
  int count() const { return (int)entries_.size(); }
  bool empty() const { return entries_.empty(); }

  int cursor = 0;
  void clampCursor();
  const DirEntry* selected() const;
  bool selectedIsDir() const;

  bool makeFolder(const std::string& name, std::string* error);
  bool renameSelected(const std::string& newName, std::string* error);
  bool deleteSelected(std::string* error);
  // Copies (or moves) the selected entry into `destDir`.
  bool transferSelected(const std::string& destDir, bool move,
                        const std::function<bool(uint64_t, uint64_t)>& progress, std::string* error);

  uint64_t selectedSize() const;
  std::string statusLine() const;

 private:
  bool copyRecursive(const std::string& from, const std::string& to,
                     const std::function<bool(uint64_t, uint64_t)>& progress, uint64_t total,
                     uint64_t& done, std::string* error);
  uint64_t measureRecursive(const std::string& path, int depth = 0) const;

  std::vector<std::string> roots_;
  std::string path_;
  std::vector<DirEntry> entries_;
  std::vector<std::string> backStack_;
  SortMode sort_ = SortMode::Name;
  std::string filter_;
};

}  // namespace stf

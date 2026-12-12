// PS4 Stuffentials - self updater (GitHub releases + signed-by-hash manifest).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace stf {

struct UpdateManifest {
  std::string app;
  std::string repo;
  std::string version;
  std::string tag;
  std::string asset;
  std::string sha256;
  std::string minVersion;
  std::string notes;
  uint64_t size = 0;
  bool valid = false;
  std::string error;
};

struct UpdateInfo {
  bool checked = false;
  bool available = false;
  std::string installedVersion;
  std::string latestVersion;
  std::string tag;
  std::string publishedAt;
  std::string notes;
  std::string assetName;
  std::string assetUrl;
  std::string manifestName;
  std::string manifestUrl;
  uint64_t assetSize = 0;
  std::string sha256;
  std::string error;
  std::string releasePageUrl;
};

struct UpdateResult {
  bool ok = false;
  std::string error;
  std::string savedPath;
  std::string sha256;
  uint64_t bytes = 0;
};

class UpdateService {
 public:
  UpdateService();
  // Queries the GitHub API, downloads and validates the manifest.
  UpdateInfo check();
  // Downloads the verified package. Progress returns false to cancel.
  UpdateResult download(const UpdateInfo& info, const std::function<bool(uint64_t, uint64_t)>& progress);
  // Parses and validates a manifest JSON document against the running build.
  static UpdateManifest parseManifest(const std::string& json, std::string* error);

  void setUpdateDirectory(const std::string& dir) { updateDir_ = dir; }
  const std::string& updateDirectory() const { return updateDir_; }

 private:
  std::string updateDir_;
};

// Explains where the verified package was written and how installation works.
std::string updateInstallNote(const UpdateInfo& info, const UpdateResult& result);

}  // namespace stf

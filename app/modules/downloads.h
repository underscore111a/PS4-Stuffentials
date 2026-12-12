// PS4 Stuffentials - download queue backed by the HTTPS client.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace stf {

enum class JobState { Queued, Running, Done, Failed, Cancelled };

struct DownloadJob {
  std::string url;
  std::string fileName;
  std::string destPath;
  std::string error;
  JobState state = JobState::Queued;
  uint64_t received = 0;
  uint64_t total = 0;
  double startedAt = 0;
  double finishedAt = 0;
  double speed = 0;  // bytes/second
  bool cancelRequested = false;
};

class DownloadManager {
 public:
  void setDirectory(const std::string& dir) { dir_ = dir; }
  const std::string& directory() const { return dir_; }

  bool add(const std::string& url, std::string* error);
  int jobCount() const { return (int)jobs_.size(); }
  std::vector<DownloadJob>& jobs() { return jobs_; }
  const std::vector<DownloadJob>& jobs() const { return jobs_; }

  bool hasQueued() const;
  bool anyActive() const;
  // Runs the next queued job. The progress callback receives (received,total)
  // and returns false to cancel. `pump` is invoked between chunks by the caller
  // through the progress callback.
  bool runNext(const std::function<bool(uint64_t, uint64_t)>& progress, std::string* error);

  void cancelAll();
  void retryFailed(int index);
  void removeAt(int index);
  void clearFinished();
  void clearAll();

  static std::string suggestedFileName(const std::string& url);

 private:
  std::vector<DownloadJob> jobs_;
  std::string dir_;
};

}  // namespace stf

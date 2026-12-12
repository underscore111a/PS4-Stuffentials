// PS4 Stuffentials - download queue backed by the HTTPS client.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "modules/downloads.h"

#include <algorithm>
#include <cstdio>

#include "core/http.h"
#include "core/log.h"
#include "core/util.h"

namespace stf {

std::string DownloadManager::suggestedFileName(const std::string& url) {
  std::string p = urlPathOf(url);
  std::string name = urlDecode(path::fileName(p));
  if (name.empty() || name == "/") name = "download";
  // Strip query fragments that survived decoding.
  size_t cut = name.find_first_of("?#");
  if (cut != std::string::npos) name = name.substr(0, cut);
  std::string clean;
  for (char c : name) {
    bool bad = c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' ||
               c == '>' || c == '|' || (unsigned char)c < 0x20;
    clean.push_back(bad ? '_' : c);
  }
  clean = trim(clean);
  if (clean.empty() || clean == "." || clean == "..") clean = "download";
  if (clean.size() > 120) clean = clean.substr(0, 120);
  return clean;
}

bool DownloadManager::add(const std::string& url, std::string* error) {
  std::string err;
  if (!isValidHttpsUrl(url, &err)) {
    if (error) *error = err;
    return false;
  }
  DownloadJob job;
  job.url = url;
  job.fileName = suggestedFileName(url);
  std::string base = path::baseName(job.fileName);
  std::string ext = path::extension(job.fileName);
  std::string candidate = job.fileName;
  int n = 1;
  for (;;) {
    bool clash = false;
    for (const DownloadJob& j : jobs_) {
      if (j.fileName == candidate && j.state != JobState::Failed && j.state != JobState::Cancelled)
        clash = true;
    }
    if (!clash && !fileExists(path::join(dir_, candidate))) break;
    candidate = base + "-" + std::to_string(n++) + (ext.empty() ? "" : "." + ext);
  }
  job.fileName = candidate;
  job.destPath = path::join(dir_, candidate);
  jobs_.push_back(job);
  logInfo("downloads: queued %s -> %s", url.c_str(), job.destPath.c_str());
  return true;
}

bool DownloadManager::hasQueued() const {
  for (const DownloadJob& j : jobs_) {
    if (j.state == JobState::Queued) return true;
  }
  return false;
}

bool DownloadManager::anyActive() const {
  for (const DownloadJob& j : jobs_) {
    if (j.state == JobState::Running) return true;
  }
  return false;
}

bool DownloadManager::runNext(const std::function<bool(uint64_t, uint64_t)>& progress, std::string* error) {
  DownloadJob* job = nullptr;
  for (DownloadJob& j : jobs_) {
    if (j.state == JobState::Queued) {
      job = &j;
      break;
    }
  }
  if (!job) return false;
  if (!ensureDir(dir_)) {
    job->state = JobState::Failed;
    job->error = "cannot create download folder";
    if (error) *error = job->error;
    return true;
  }
  job->state = JobState::Running;
  job->received = 0;
  job->total = 0;
  job->speed = 0;
  job->startedAt = nowSecondsApprox();
  job->destPath = path::join(dir_, job->fileName);
  std::string tmp = job->destPath + ".part";

  double startTime = job->startedAt;
  bool cancelled = false;
  std::string dlError;
  auto onProgress = [&](uint64_t received, uint64_t total) {
    job->received = received;
    job->total = total;
    double elapsed = nowSecondsApprox() - startTime;
    if (elapsed > 0.25) job->speed = (double)received / elapsed;
    if (!progress) return true;
    if (!progress(received, total)) {
      cancelled = true;
      return false;
    }
    return true;
  };

  bool ok = httpDownload(job->url, tmp, onProgress, &dlError);
  job->finishedAt = nowSecondsApprox();
  job->speed = 0;
  if (cancelled) {
    removeFile(tmp);
    job->state = JobState::Cancelled;
    job->error = "cancelled";
    if (error) *error = job->error;
    logInfo("downloads: cancelled %s", job->url.c_str());
    return true;
  }
  if (!ok) {
    removeFile(tmp);
    job->state = JobState::Failed;
    job->error = dlError.empty() ? "download failed" : dlError;
    if (error) *error = job->error;
    logWarn("downloads: %s failed: %s", job->url.c_str(), job->error.c_str());
    return true;
  }
  if (!renamePath(tmp, job->destPath)) {
    removeFile(tmp);
    job->state = JobState::Failed;
    job->error = "cannot write to download folder";
    if (error) *error = job->error;
    return true;
  }
  job->received = fileSize(job->destPath);
  job->total = job->received;
  job->state = JobState::Done;
  job->error.clear();
  if (error) error->clear();
  logInfo("downloads: finished %s (%s)", job->destPath.c_str(), formatBytes(job->received).c_str());
  return true;
}

void DownloadManager::cancelAll() {
  for (DownloadJob& j : jobs_) {
    if (j.state == JobState::Queued) {
      j.state = JobState::Cancelled;
      j.error = "cancelled";
    }
  }
}

void DownloadManager::retryFailed(int index) {
  if (index < 0 || index >= (int)jobs_.size()) return;
  DownloadJob& j = jobs_[(size_t)index];
  if (j.state == JobState::Failed || j.state == JobState::Cancelled) {
    j.state = JobState::Queued;
    j.error.clear();
    j.received = 0;
    j.total = 0;
  }
}

void DownloadManager::removeAt(int index) {
  if (index < 0 || index >= (int)jobs_.size()) return;
  jobs_.erase(jobs_.begin() + index);
}

void DownloadManager::clearFinished() {
  jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(),
                             [](const DownloadJob& j) {
                               return j.state == JobState::Done || j.state == JobState::Failed ||
                                      j.state == JobState::Cancelled;
                             }),
              jobs_.end());
}

void DownloadManager::clearAll() {
  jobs_.clear();
}

}  // namespace stf

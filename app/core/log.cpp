// PS4 Stuffentials - in-app logging.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/log.h"

#include <cstdio>
#include <ctime>
#include <deque>
#include "core/lock.h"

#include "core/appinfo.h"
#include "core/util.h"

namespace stf {
namespace log {
namespace {

Mutex g_mutex;
std::deque<std::string> g_recent;
std::string g_dir;
std::string g_path;
bool g_ready = false;

const char* levelName(LogLevel l) {
  switch (l) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Error: return "ERROR";
  }
  return "INFO";
}

void rotateIfNeeded() {
  if (g_path.empty()) return;
  if (fileSize(g_path) < 512 * 1024) return;
  std::string old = g_path + ".1";
  removeFile(old);
  renamePath(g_path, old);
}

}  // namespace

void init(const std::string& directory) {
  LockGuard<Mutex> lock(g_mutex);
  g_dir = directory;
  ensureDir(directory);
  g_path = path::join(directory, "stuffentials.log");
  g_ready = true;
  rotateIfNeeded();
}

void shutdown() {
  LockGuard<Mutex> lock(g_mutex);
  g_ready = false;
}

std::string logPath() {
  LockGuard<Mutex> lock(g_mutex);
  return g_path;
}

void writeLine(LogLevel level, const std::string& line) {
  LockGuard<Mutex> lock(g_mutex);
  if (!g_ready) return;

  std::time_t t = std::time(nullptr);
  std::tm tmv{};
#if defined(_WIN32)
  localtime_s(&tmv, &t);
#else
  localtime_r(&t, &tmv);
#endif
  char stamp[32];
  std::snprintf(stamp, sizeof stamp, "%04d-%02d-%02d %02d:%02d:%02d", tmv.tm_year + 1900, tmv.tm_mon + 1,
                tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
  std::string entry = std::string(stamp) + " [" + levelName(level) + "] " + line;
  g_recent.push_back(entry);
  while (g_recent.size() > 400) g_recent.pop_front();

  FILE* f = std::fopen(g_path.c_str(), "ab");
  if (f) {
    std::fprintf(f, "%s\n", entry.c_str());
    std::fclose(f);
  }
}

void write(LogLevel level, const char* fmt, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  writeLine(level, buf);
}

std::vector<std::string> recent(int maxLines) {
  LockGuard<Mutex> lock(g_mutex);
  std::vector<std::string> out;
  int n = (int)g_recent.size();
  int start = n > maxLines ? n - maxLines : 0;
  for (int i = start; i < n; i++) out.push_back(g_recent[(size_t)i]);
  return out;
}

}  // namespace log

void logInfo(const char* fmt, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  log::writeLine(LogLevel::Info, buf);
}

void logWarn(const char* fmt, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  log::writeLine(LogLevel::Warn, buf);
}

void logError(const char* fmt, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  log::writeLine(LogLevel::Error, buf);
}

}  // namespace stf

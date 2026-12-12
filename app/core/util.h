// PS4 Stuffentials - shared utility helpers.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace stf {

// ---------------------------------------------------------------- strings
std::string trim(const std::string& s);
std::string toLower(const std::string& s);
std::string toUpper(const std::string& s);
bool startsWith(const std::string& s, const std::string& prefix);
bool endsWith(const std::string& s, const std::string& suffix);
bool containsNoCase(const std::string& haystack, const std::string& needle);
std::vector<std::string> split(const std::string& s, char sep);
std::string join(const std::vector<std::string>& parts, const std::string& sep);
std::string replaceAll(std::string s, const std::string& from, const std::string& to);
std::string capitalize(std::string s);

// Number / size formatting.
std::string formatBytes(uint64_t bytes);
std::string formatCount(uint64_t n);
std::string formatDuration(double seconds);      // 1:04:07 or 4:07
std::string formatSpeed(double bytesPerSecond);
std::string toString(double v, int decimals = 1);
std::string hexEncode(const uint8_t* data, size_t len);

// ---------------------------------------------------------------- paths
namespace path {
std::string join(const std::string& a, const std::string& b);
std::string fileName(const std::string& p);
std::string parent(const std::string& p);
std::string extension(const std::string& p);     // lowercase, without dot
std::string baseName(const std::string& p);      // without extension
std::string normalize(const std::string& p);
bool isAbsolute(const std::string& p);
bool hasTraversal(const std::string& p);         // contains ".." segments
std::string stem(const std::string& p);
}  // namespace path

// ---------------------------------------------------------------- files
bool fileExists(const std::string& path);
bool dirExists(const std::string& path);
bool readFile(const std::string& path, std::string& out);
bool writeFile(const std::string& path, const std::string& data);
bool writeFileAtomic(const std::string& path, const std::string& data);
bool ensureDir(const std::string& path);
bool removeFile(const std::string& path);
bool removeDirRecursive(const std::string& path);
uint64_t fileSize(const std::string& path);
bool copyFile(const std::string& from, const std::string& to);
bool renamePath(const std::string& from, const std::string& to);
uint64_t freeSpace(const std::string& path);

struct DirEntry {
  std::string name;
  bool isDir = false;
  uint64_t size = 0;
  int64_t mtime = 0;  // unix seconds, 0 when unknown
};
std::vector<DirEntry> listDir(const std::string& path, bool includeHidden = false);

// ---------------------------------------------------------------- time
std::string formatClock(int hour, int minute, bool use24h);
std::string formatDateLong(int year, int month, int day);
std::string formatDateShort(int year, int month, int day);
std::string formatRelativeTime(int64_t unixSeconds);
int64_t nowUnix();
// Monotonic seconds, unaffected by wall-clock changes. Used for transfer timing.
double nowSecondsApprox();

}  // namespace stf

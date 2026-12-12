// PS4 Stuffentials - shared utility helpers.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/util.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace stf {

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (unsigned char)s[a] <= ' ') a++;
  while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
  return s.substr(a, b - a);
}

std::string toLower(const std::string& s) {
  std::string r = s;
  for (char& c : r) c = (char)std::tolower((unsigned char)c);
  return r;
}

std::string toUpper(const std::string& s) {
  std::string r = s;
  for (char& c : r) c = (char)std::toupper((unsigned char)c);
  return r;
}

bool startsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}

bool endsWith(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

bool containsNoCase(const std::string& h, const std::string& n) {
  if (n.empty()) return true;
  return toLower(h).find(toLower(n)) != std::string::npos;
}

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == sep) { out.push_back(cur); cur.clear(); }
    else cur.push_back(c);
  }
  out.push_back(cur);
  return out;
}

std::string join(const std::vector<std::string>& parts, const std::string& sep) {
  std::string out;
  for (size_t i = 0; i < parts.size(); i++) {
    if (i) out += sep;
    out += parts[i];
  }
  return out;
}

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
  if (from.empty()) return s;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
  return s;
}

std::string capitalize(std::string s) {
  if (!s.empty()) s[0] = (char)std::toupper((unsigned char)s[0]);
  return s;
}

std::string formatBytes(uint64_t bytes) {
  const char* units[] = {"B", "KB", "MB", "GB", "TB"};
  double v = (double)bytes;
  int u = 0;
  while (v >= 1024.0 && u < 4) { v /= 1024.0; u++; }
  char buf[64];
  if (u == 0) std::snprintf(buf, sizeof buf, "%llu B", (unsigned long long)bytes);
  else if (v >= 100.0) std::snprintf(buf, sizeof buf, "%.0f %s", v, units[u]);
  else if (v >= 10.0) std::snprintf(buf, sizeof buf, "%.1f %s", v, units[u]);
  else std::snprintf(buf, sizeof buf, "%.2f %s", v, units[u]);
  return buf;
}

std::string formatCount(uint64_t n) {
  char buf[64];
  if (n >= 1000000ULL) std::snprintf(buf, sizeof buf, "%.1fM", (double)n / 1000000.0);
  else if (n >= 10000ULL) std::snprintf(buf, sizeof buf, "%.1fK", (double)n / 1000.0);
  else std::snprintf(buf, sizeof buf, "%llu", (unsigned long long)n);
  return buf;
}

std::string formatDuration(double seconds) {
  if (seconds < 0 || !std::isfinite(seconds)) seconds = 0;
  long long total = (long long)(seconds + 0.5);
  long long h = total / 3600;
  long long m = (total % 3600) / 60;
  long long s = total % 60;
  char buf[32];
  if (h > 0) std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", h, m, s);
  else std::snprintf(buf, sizeof buf, "%lld:%02lld", m, s);
  return buf;
}

std::string formatSpeed(double bytesPerSecond) {
  if (bytesPerSecond <= 0) return "--";
  return formatBytes((uint64_t)bytesPerSecond) + "/s";
}

std::string toString(double v, int decimals) {
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
  return buf;
}

std::string hexEncode(const uint8_t* data, size_t len) {
  static const char* digits = "0123456789abcdef";
  std::string out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; i++) {
    out.push_back(digits[data[i] >> 4]);
    out.push_back(digits[data[i] & 15]);
  }
  return out;
}

namespace path {

std::string join(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  if (isAbsolute(b)) return b;
  std::string r = a;
  if (r.back() != '/' && r.back() != '\\') r.push_back('/');
  return r + b;
}

std::string fileName(const std::string& p) {
  size_t pos = p.find_last_of("/\\");
  if (pos == std::string::npos) return p;
  return p.substr(pos + 1);
}

std::string parent(const std::string& p) {
  if (p.empty()) return p;
  size_t pos = p.find_last_of("/\\");
  if (pos == std::string::npos) return ".";
  if (pos == 0) return p.substr(0, 1);
  std::string r = p.substr(0, pos);
  if (r.size() == 2 && r[1] == ':') r.push_back('/');
  return r;
}

std::string extension(const std::string& p) {
  std::string f = fileName(p);
  size_t pos = f.find_last_of('.');
  if (pos == std::string::npos || pos == 0) return "";
  return toLower(f.substr(pos + 1));
}

std::string baseName(const std::string& p) {
  std::string f = fileName(p);
  size_t pos = f.find_last_of('.');
  if (pos == std::string::npos || pos == 0) return f;
  return f.substr(0, pos);
}

std::string stem(const std::string& p) {
  std::string r = p;
  while (r.size() > 1 && (r.back() == '/' || r.back() == '\\')) r.pop_back();
  return fileName(r);
}

std::string normalize(const std::string& p) {
  if (p.empty()) return p;
  bool abs = isAbsolute(p);
  std::string s = replaceAll(p, "\\", "/");
  std::string drive;
  if (s.size() >= 2 && std::isalpha((unsigned char)s[0]) && s[1] == ':') {
    drive = s.substr(0, 2);
    s = s.substr(2);
    abs = true;
  }
  std::vector<std::string> out;
  for (const std::string& part : split(s, '/')) {
    if (part.empty() || part == ".") continue;
    if (part == "..") {
      if (!out.empty() && out.back() != "..") out.pop_back();
      else if (!abs) out.push_back("..");
      continue;
    }
    out.push_back(part);
  }
  std::string r = stf::join(out, std::string("/"));
  if (!drive.empty()) r = drive + "/" + r;
  else if (abs) r = "/" + r;
  if (r.empty()) r = abs ? "/" : ".";
  return r;
}

bool isAbsolute(const std::string& p) {
  if (p.empty()) return false;
  if (p[0] == '/' || p[0] == '\\') return true;
  return p.size() > 1 && p[1] == ':';
}

bool hasTraversal(const std::string& p) {
  for (const std::string& part : split(replaceAll(p, "\\", "/"), '/')) {
    if (part == "..") return true;
  }
  return false;
}

}  // namespace path

bool fileExists(const std::string& p) {
  std::error_code ec;
  return std::filesystem::is_regular_file(p, ec);
}

bool dirExists(const std::string& p) {
  std::error_code ec;
  return std::filesystem::is_directory(p, ec);
}

bool readFile(const std::string& p, std::string& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  std::streamoff n = f.tellg();
  if (n < 0) { f.clear(); f.seekg(0, std::ios::beg); n = 0; }
  f.seekg(0, std::ios::beg);
  out.resize((size_t)n);
  if (n > 0) f.read(&out[0], n);
  bool ok = (bool)f || f.eof();
  return ok;
}

bool writeFile(const std::string& p, const std::string& data) {
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  if (!data.empty()) f.write(data.data(), (std::streamsize)data.size());
  return (bool)f;
}

bool writeFileAtomic(const std::string& p, const std::string& data) {
  std::string tmp = p + ".tmp";
  if (!writeFile(tmp, data)) return false;
  if (fileExists(p) && !removeFile(p)) { removeFile(tmp); return false; }
  if (!renamePath(tmp, p)) { removeFile(tmp); return false; }
  return true;
}

bool ensureDir(const std::string& p) {
  std::error_code ec;
  if (dirExists(p)) return true;
  std::filesystem::create_directories(p, ec);
  return dirExists(p);
}

bool removeFile(const std::string& p) {
  std::error_code ec;
  return std::filesystem::remove(p, ec);
}

bool removeDirRecursive(const std::string& p) {
  std::error_code ec;
  std::filesystem::remove_all(p, ec);
  return !dirExists(p);
}

uint64_t fileSize(const std::string& p) {
  std::error_code ec;
  auto sz = std::filesystem::file_size(p, ec);
  if (ec) return 0;
  return (uint64_t)sz;
}

bool copyFile(const std::string& from, const std::string& to) {
  std::error_code ec;
  if (!std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec))
    return false;
  return true;
}

bool renamePath(const std::string& from, const std::string& to) {
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
  if (!ec) return true;
  // Cross-device: fall back to copy + delete.
  if (copyFile(from, to)) return removeFile(from);
  return false;
}

uint64_t freeSpace(const std::string& p) {
  std::error_code ec;
  auto info = std::filesystem::space(p, ec);
  if (ec) return 0;
  return (uint64_t)info.available;
}

std::vector<DirEntry> listDir(const std::string& p, bool includeHidden) {
  std::vector<DirEntry> out;
  std::error_code ec;
  std::filesystem::directory_iterator it(p, std::filesystem::directory_options::skip_permission_denied, ec);
  if (ec) return out;
  for (const auto& e : it) {
    std::error_code ec2;
    DirEntry d;
    d.name = e.path().filename().string();
    if (d.name.empty()) continue;
    if (!includeHidden && !d.name.empty() && d.name[0] == '.') continue;
    d.isDir = e.is_directory(ec2);
    if (!d.isDir) d.size = e.is_regular_file(ec2) ? (uint64_t)e.file_size(ec2) : 0;
    auto t = e.last_write_time(ec2);
    if (!ec2) {
      // Convert file clock to unix seconds without relying on C++20.
      auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
          t - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
      d.mtime = (int64_t)std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
    }
    out.push_back(d);
  }
  std::sort(out.begin(), out.end(), [](const DirEntry& a, const DirEntry& b) {
    if (a.isDir != b.isDir) return a.isDir > b.isDir;
    return toLower(a.name) < toLower(b.name);
  });
  return out;
}

std::string formatClock(int hour, int minute, bool use24h) {
  char buf[32];
  if (use24h) {
    std::snprintf(buf, sizeof buf, "%02d:%02d", hour, minute);
  } else {
    int h12 = hour % 12;
    if (h12 == 0) h12 = 12;
    std::snprintf(buf, sizeof buf, "%d:%02d %s", h12, minute, hour < 12 ? "AM" : "PM");
  }
  return buf;
}

std::string formatDateLong(int year, int month, int day) {
  static const char* months[] = {"January", "February", "March", "April", "May", "June",
                                 "July", "August", "September", "October", "November", "December"};
  static const char* days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  int m = std::max(1, std::min(12, month)) - 1;
  // Zeller's congruence for the weekday.
  int y = year, d = day;
  int mm = m + 1;
  if (mm < 3) { mm += 12; y -= 1; }
  int k = y % 100, j = y / 100;
  int h = (d + (13 * (mm + 1)) / 5 + k + k / 4 + j / 4 + 5 * j) % 7;
  int wd = ((h + 6) % 7);
  char buf[96];
  std::snprintf(buf, sizeof buf, "%s, %s %d", days[wd], months[m], day);
  return buf;
}

std::string formatDateShort(int year, int month, int day) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", year, month, day);
  return buf;
}

std::string formatRelativeTime(int64_t unixSeconds) {
  int64_t delta = nowUnix() - unixSeconds;
  if (unixSeconds <= 0) return "never";
  if (delta < 0) delta = 0;
  if (delta < 60) return "just now";
  if (delta < 3600) return std::to_string(delta / 60) + " min ago";
  if (delta < 86400) return std::to_string(delta / 3600) + " h ago";
  if (delta < 86400 * 7) return std::to_string(delta / 86400) + " d ago";
  if (delta < 86400 * 30) return std::to_string(delta / (86400 * 7)) + " wk ago";
  if (delta < 86400 * 365) return std::to_string(delta / (86400 * 30)) + " mo ago";
  return std::to_string(delta / (86400 * 365)) + " y ago";
}

int64_t nowUnix() {
  return (int64_t)std::time(nullptr);
}

double nowSecondsApprox() {
  using clock = std::chrono::steady_clock;
  static const clock::time_point start = clock::now();
  return std::chrono::duration<double>(clock::now() - start).count();
}

}  // namespace stf

// PS4 Stuffentials - version parsing / comparison.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/version.h"

#include <cstdio>
#include <cstdlib>

#include "core/util.h"

namespace stf {

Version Version::parse(const std::string& text) {
  Version v;
  std::string s = trim(text);
  if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s = s.substr(1);
  // Drop pre-release / build metadata.
  size_t cut = s.find_first_of("-+ ");
  if (cut != std::string::npos) s = s.substr(0, cut);
  if (s.empty()) return v;
  std::vector<std::string> parts = split(s, '.');
  if (parts.size() > 4) parts.resize(4);
  int* slots[4] = {&v.major, &v.minor, &v.patch, &v.build};
  for (size_t i = 0; i < parts.size(); i++) {
    const std::string& p = parts[i];
    if (p.empty()) return v;
    for (char c : p) {
      if (c < '0' || c > '9') return v;
    }
    *slots[i] = std::atoi(p.c_str());
  }
  v.valid = true;
  return v;
}

std::string Version::toString() const {
  char buf[32];
  if (build > 0) std::snprintf(buf, sizeof buf, "%d.%d.%d.%d", major, minor, patch, build);
  else std::snprintf(buf, sizeof buf, "%d.%d.%d", major, minor, patch);
  return buf;
}

int compareVersions(const Version& a, const Version& b) {
  if (a.major != b.major) return a.major < b.major ? -1 : 1;
  if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
  if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
  if (a.build != b.build) return a.build < b.build ? -1 : 1;
  return 0;
}

bool versionGreater(const std::string& candidate, const std::string& installed) {
  Version a = Version::parse(candidate);
  Version b = Version::parse(installed);
  if (!a.valid || !b.valid) return false;
  return compareVersions(a, b) > 0;
}

// Build identity, declared in core/appinfo.h. The stamp is injected by the
// build (-DSTF_BUILD_STAMP); it falls back to the compile date.
#ifndef STF_BUILD_STAMP
#define STF_BUILD_STAMP __DATE__
#endif

const char* buildStamp() { return STF_BUILD_STAMP; }

const char* buildConfigName() {
#if defined(STF_PS4)
  return "PS4";
#elif defined(_WIN32)
  return "Windows host";
#elif defined(__linux__)
  return "Linux host";
#else
  return "Unknown platform";
#endif
}

}  // namespace stf

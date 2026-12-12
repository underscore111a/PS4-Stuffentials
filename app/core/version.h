// PS4 Stuffentials - version parsing / comparison.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>

namespace stf {

struct Version {
  int major = 0;
  int minor = 0;
  int patch = 0;
  int build = 0;   // optional 4th component
  bool valid = false;

  static Version parse(const std::string& text);  // accepts "v1.2.3", "1.2", "1.2.3.4"
  std::string toString() const;
};

// <0 when a<b, 0 when equal, >0 when a>b.
int compareVersions(const Version& a, const Version& b);
bool versionGreater(const std::string& candidate, const std::string& installed);

}  // namespace stf

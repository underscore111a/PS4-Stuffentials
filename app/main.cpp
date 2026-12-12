// PS4 Stuffentials - entry point.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdio>
#include <cstring>

#include "app.h"

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
  setvbuf(stdout, nullptr, _IONBF, 0);
#endif

  stf::App app;
  for (int i = 1; i < argc; i++) {
    if (std::strncmp(argv[i], "--shot", 6) == 0) app.enableShotMode();
  }
  int rc = app.run();
  if (rc != 0) {
    std::fprintf(stderr, "PS4 Stuffentials failed to start (rc=%d)\n", rc);
  }
  return rc;
}

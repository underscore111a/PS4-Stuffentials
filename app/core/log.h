// PS4 Stuffentials - in-app logging.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdarg>
#include <string>
#include <vector>

namespace stf {

enum class LogLevel { Debug, Info, Warn, Error };

namespace log {

void init(const std::string& directory);
void shutdown();
void write(LogLevel level, const char* fmt, ...);
void writeLine(LogLevel level, const std::string& line);

// Most recent lines, newest last (for the System page).
std::vector<std::string> recent(int maxLines = 200);
std::string logPath();

}  // namespace log

void logInfo(const char* fmt, ...);
void logWarn(const char* fmt, ...);
void logError(const char* fmt, ...);

}  // namespace stf

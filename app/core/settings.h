// PS4 Stuffentials - persisted user settings and small app state.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace stf {

struct Bookmark {
  std::string title;
  std::string url;
};

struct Settings {
  // Interface
  bool clock24h = true;
  bool reduceMotion = false;
  bool showFps = false;
  std::string startSection = "home";

  // Audio / background music
  bool bgmEnabled = true;
  float bgmVolume = 0.45f;   // 0..1
  bool duckWhilePlaying = true;

  // Media
  float mediaVolume = 0.9f;
  std::string lastMediaPath;
  bool mediaShuffle = false;
  int mediaRepeat = 0;  // 0=off, 1=all, 2=one

  // Browser
  std::string browserHome = "stuffentials://start";
  std::string searchEngine = "duckduckgo";
  bool blockRemoteImages = false;

  // Updates
  bool updateCheckOnStart = true;

  // Network
  int connectTimeoutSec = 15;

  // Data locations
  std::string downloadDir;
  std::string mediaDir;

  std::vector<Bookmark> bookmarks;
};

class SettingsStore {
 public:
  bool load(const std::string& path);
  bool save() const;
  void resetToDefaults();

  Settings& get() { return settings_; }
  const Settings& get() const { return settings_; }
  const std::string& path() const { return path_; }

 private:
  Settings settings_;
  std::string path_;
};

// Browser history lives beside the settings file.
struct HistoryEntry {
  std::string title;
  std::string url;
  int64_t visitedAt = 0;
};

class HistoryStore {
 public:
  bool load(const std::string& path);
  bool save() const;
  void add(const std::string& title, const std::string& url);
  void clear();
  const std::vector<HistoryEntry>& entries() const { return entries_; }

 private:
  std::vector<HistoryEntry> entries_;
  std::string path_;
};

}  // namespace stf

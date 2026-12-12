// PS4 Stuffentials - persisted user settings and small app state.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/settings.h"

#include <algorithm>

#include "core/json.h"
#include "core/log.h"
#include "core/util.h"

namespace stf {

bool SettingsStore::load(const std::string& path) {
  path_ = path;
  resetToDefaults();
  Json root;
  std::string err;
  if (!fileExists(path_)) {
    save();
    return false;
  }
  if (!Json::loadFile(path_, root, &err)) {
    logWarn("settings: %s", err.c_str());
    return false;
  }
  if (!root.isObject()) return false;

  settings_.clock24h = root.boolean("clock24h", settings_.clock24h);
  settings_.reduceMotion = root.boolean("reduceMotion", settings_.reduceMotion);
  settings_.showFps = root.boolean("showFps", settings_.showFps);
  settings_.startSection = root.str("startSection", settings_.startSection);

  settings_.bgmEnabled = root.boolean("bgmEnabled", settings_.bgmEnabled);
  settings_.bgmVolume = (float)root.num("bgmVolume", settings_.bgmVolume);
  settings_.duckWhilePlaying = root.boolean("duckWhilePlaying", settings_.duckWhilePlaying);

  settings_.mediaVolume = (float)root.num("mediaVolume", settings_.mediaVolume);
  settings_.lastMediaPath = root.str("lastMediaPath", settings_.lastMediaPath);
  settings_.mediaShuffle = root.boolean("mediaShuffle", settings_.mediaShuffle);
  settings_.mediaRepeat = (int)root.integer("mediaRepeat", settings_.mediaRepeat);

  settings_.browserHome = root.str("browserHome", settings_.browserHome);
  settings_.searchEngine = root.str("searchEngine", settings_.searchEngine);
  settings_.blockRemoteImages = root.boolean("blockRemoteImages", settings_.blockRemoteImages);

  settings_.updateCheckOnStart = root.boolean("updateCheckOnStart", settings_.updateCheckOnStart);
  settings_.connectTimeoutSec = (int)root.integer("connectTimeoutSec", settings_.connectTimeoutSec);

  settings_.downloadDir = root.str("downloadDir", settings_.downloadDir);
  settings_.mediaDir = root.str("mediaDir", settings_.mediaDir);

  if (root.has("bookmarks") && root.child("bookmarks").isArray()) {
    settings_.bookmarks.clear();
    for (const Json& b : root.child("bookmarks").items()) {
      Bookmark bm;
      bm.title = b.str("title");
      bm.url = b.str("url");
      if (!bm.url.empty()) settings_.bookmarks.push_back(bm);
    }
  }

  // Clamp everything that could break rendering or audio.
  if (settings_.bgmVolume < 0) settings_.bgmVolume = 0;
  if (settings_.bgmVolume > 1) settings_.bgmVolume = 1;
  if (settings_.mediaVolume < 0) settings_.mediaVolume = 0;
  if (settings_.mediaVolume > 1) settings_.mediaVolume = 1;
  if (settings_.connectTimeoutSec < 5) settings_.connectTimeoutSec = 5;
  if (settings_.connectTimeoutSec > 60) settings_.connectTimeoutSec = 60;
  return true;
}

bool SettingsStore::save() const {
  if (path_.empty()) return false;
  Json root = Json::object();
  root["version"] = 1;
  root["clock24h"] = settings_.clock24h;
  root["reduceMotion"] = settings_.reduceMotion;
  root["showFps"] = settings_.showFps;
  root["startSection"] = settings_.startSection;
  root["bgmEnabled"] = settings_.bgmEnabled;
  root["bgmVolume"] = settings_.bgmVolume;
  root["duckWhilePlaying"] = settings_.duckWhilePlaying;
  root["mediaVolume"] = settings_.mediaVolume;
  root["lastMediaPath"] = settings_.lastMediaPath;
  root["mediaShuffle"] = settings_.mediaShuffle;
  root["mediaRepeat"] = settings_.mediaRepeat;
  root["browserHome"] = settings_.browserHome;
  root["searchEngine"] = settings_.searchEngine;
  root["blockRemoteImages"] = settings_.blockRemoteImages;
  root["updateCheckOnStart"] = settings_.updateCheckOnStart;
  root["connectTimeoutSec"] = settings_.connectTimeoutSec;
  root["downloadDir"] = settings_.downloadDir;
  root["mediaDir"] = settings_.mediaDir;
  Json marks = Json::array();
  for (const Bookmark& b : settings_.bookmarks) {
    Json m = Json::object();
    m["title"] = b.title;
    m["url"] = b.url;
    marks.push(m);
  }
  root["bookmarks"] = marks;
  return root.saveFile(path_, 2);
}

void SettingsStore::resetToDefaults() {
  settings_ = Settings();
}

bool HistoryStore::load(const std::string& path) {
  path_ = path;
  entries_.clear();
  Json root;
  std::string err;
  if (!Json::loadFile(path_, root, &err)) return false;
  if (!root.isArray()) return false;
  for (const Json& e : root.items()) {
    HistoryEntry h;
    h.title = e.str("title");
    h.url = e.str("url");
    h.visitedAt = e.integer("visitedAt", 0);
    if (!h.url.empty()) entries_.push_back(h);
  }
  return true;
}

bool HistoryStore::save() const {
  if (path_.empty()) return false;
  Json root = Json::array();
  for (const HistoryEntry& h : entries_) {
    Json e = Json::object();
    e["title"] = h.title;
    e["url"] = h.url;
    e["visitedAt"] = (double)h.visitedAt;
    root.push(e);
  }
  return root.saveFile(path_, 0);
}

void HistoryStore::add(const std::string& title, const std::string& url) {
  if (url.empty()) return;
  for (auto it = entries_.begin(); it != entries_.end(); ++it) {
    if (it->url == url) {
      entries_.erase(it);
      break;
    }
  }
  HistoryEntry h;
  h.title = title.empty() ? url : title;
  h.url = url;
  h.visitedAt = nowUnix();
  entries_.insert(entries_.begin(), h);
  if (entries_.size() > 120) entries_.resize(120);
}

void HistoryStore::clear() {
  entries_.clear();
}

}  // namespace stf

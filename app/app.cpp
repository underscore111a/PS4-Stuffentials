// PS4 Stuffentials - application shell, navigation, chrome and modals.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "app.h"

#include <algorithm>
#include <cmath>

#include "core/appinfo.h"
#include "core/http.h"
#include "core/log.h"
#include "core/util.h"

namespace stf {

namespace {
constexpr float kSidebarItemY = 226.f;
constexpr float kSidebarItemH = 62.f;
constexpr float kSidebarItemGap = 8.f;

std::string titleCase(const std::string& s) { return capitalize(s); }

}  // namespace

App::App() = default;

App::~App() = default;

// ------------------------------------------------------------------ lifecycle

bool App::init() {
  std::string error;
  if (!platform::init(1920, 1080, kAppName, &error)) {
    logError("platform init failed: %s", error.c_str());
    return false;
  }

  std::string root = platform::dataDir();
  ensureDir(root);
  log::init(path::join(root, "logs"));
  logInfo("app: starting %s %s (%s)", kAppName, kAppVersion, buildStamp());
  ensureDir(platform::cacheDir());
  ensureDir(platform::downloadsDir());
  ensureDir(platform::updatesDir());
  ensureDir(path::join(root, "Media"));

  settings_.load(path::join(root, "settings.json"));
  Settings& s = settings_.get();
  if (s.downloadDir.empty()) s.downloadDir = platform::downloadsDir();
  if (s.mediaDir.empty()) s.mediaDir = path::join(root, "Media");
  ensureDir(s.downloadDir);
  ensureDir(s.mediaDir);
  downloads_.setDirectory(s.downloadDir);
  updates_.setUpdateDirectory(platform::updatesDir());
  history_.load(path::join(root, "history.json"));

  text_.load(platform::assetsDir(), &error);
  if (!error.empty()) logWarn("fonts: %s", error.c_str());

  canvas_.resize(1920, 1080);
  backdrop_.resize(1920, 1080);
  backdropSection_ = -1;

  std::vector<std::string> roots = {platform::dataDir(), s.downloadDir, s.mediaDir, platform::assetsDir()};
#ifdef STF_PS4
  for (const char* usb : {"/mnt/usb0", "/mnt/usb1", "/mnt/usb2"}) {
    if (dirExists(usb)) roots.push_back(usb);
  }
#endif
  files_.setRoots(roots);

  audio_.init(48000);
  audio_.setMediaVolume(s.mediaVolume);
  audio_.setBackgroundVolume(s.bgmVolume);
  audio_.setDuckWhilePlaying(s.duckWhilePlaying);
  platform::audioStart(48000, [this](float* stereo, int frames) { audio_.render(stereo, frames); });

  mediaShuffle_ = s.mediaShuffle;
  mediaRepeat_ = s.mediaRepeat;

  browser_.setContext(s.bookmarks, &history_.entries(), s.browserHome);
  browser_.setSearchEngine(s.searchEngine);
  {
    std::string berr;
    browser_.navigate(s.browserHome, &berr);
  }
  browserAddress_ = browser_.url().empty() ? s.browserHome : browser_.url();

  loadBackgroundMusic();
  audio_.setBackgroundEnabled(s.bgmEnabled);
  rescanMedia();

  clock_ = platform::localTime();
  refreshDisks();
  refreshNetwork();
  lastClockRefresh_ = lastDiskRefresh_ = lastNetRefresh_ = platform::nowSeconds();
  startTime_ = lastFrameTime_ = platform::nowSeconds();
  lastFrameTime_ = platform::nowSeconds();

  // Honour the saved start section.
  std::string start = toLower(s.startSection);
  Section target = Section::Home;
  for (int i = 0; i < kSectionCount; i++) {
    if (start == toLower(sectionName((Section)i))) target = (Section)i;
  }
  section_ = target;
  focusGroup_ = 1;
  focusOrder_[1] = 0;
  logInfo("app: ready (%s %s)", kAppName, kAppVersion);
  return true;
}

void App::shutdown() {
  saveSettings();
  platform::audioStop();
  audio_.shutdown();
  video_.close();
  logInfo("app: shutting down");
  platform::shutdown();
  log::shutdown();
}

int App::run() {
  if (!init()) return 1;
  while (!quit_) frame();
  shutdown();
  return 0;
}

void App::frame() {
  double now = platform::nowSeconds();
  double dt = now - lastFrameTime_;
  if (dt < 0) dt = 0;
  if (dt > 0.25) dt = 0.25;
  lastFrameTime_ = now;
  if (dt > 0.0001) fpsSmoothed_ = fpsSmoothed_ * 0.92 + (1.0 / dt) * 0.08;

  // --shot mode: land on each section, screenshot it, exit. Deterministic
  // visual verification without controller input.
  if (shotMode_) {
    static const Section order[] = {Section::Home, Section::Browser, Section::Media,
                                    Section::Files, Section::Downloads, Section::System,
                                    Section::Network, Section::Updates, Section::Settings};
    const int phase = frameCount_ % 24;
    const int idx = frameCount_ / 24;
    if (phase == 0 && idx < 9) {
      section_ = order[idx];
      scroll_[(Section)idx] = 0;
    }
    if (phase == 20 && idx < 9) {
      std::string dir = path::join(platform::dataDir(), "screenshots");
      ensureDir(dir);
      char name[64];
      std::snprintf(name, sizeof(name), "section-%02d.png", idx);
      canvas_.writePng(path::join(dir, name));
    }
    if (idx >= 9 && phase == 22) quit_ = true;
  }

  InputFrame in;
  if (!platform::poll(in)) {
    quit_ = true;
    return;
  }
  if (in.quit) {
    quit_ = true;
    return;
  }
  update(in, dt);
  audio_.pump();

  // Screenshot dump (host: F12). Used for visual verification and docs.
  if (in.pressedBtn(Button::Ps)) {
    std::string dir = path::join(platform::dataDir(), "screenshots");
    ensureDir(dir);
    char name[64];
    std::snprintf(name, sizeof(name), "stf-%04d.png", (int)frameCount_);
    canvas_.writePng(path::join(dir, name));
    toast("Screenshot saved", theme::kSuccess);
  }

  if (video_.isOpen() && !video_.isStillImage()) {
    video_.update(dt);
  }
  if (audio_.hasMedia() && audio_.mediaEnded()) {
    if (!mediaAutoAdvanced_) {
      mediaAutoAdvanced_ = true;
      if (mediaRepeat_ == 2) {
        audio_.seekMedia(0.0);
        audio_.setPaused(false);
        mediaAutoAdvanced_ = false;
      } else if (mediaList_.size() > 1 && (mediaRepeat_ == 1 || mediaPlayer_ + 1 < (int)mediaList_.size())) {
        nextMediaTrack(1);
      }
    }
  } else {
    mediaAutoAdvanced_ = false;
  }
  render();
  present();
  frameCount_++;

  if (now - lastClockRefresh_ >= 1.0) {
    clock_ = platform::localTime();
    lastClockRefresh_ = now;
  }
  if (now - lastDiskRefresh_ >= 6.0) {
    refreshDisks();
    lastDiskRefresh_ = now;
  }
  if (now - lastNetRefresh_ >= 20.0) {
    refreshNetwork();
    lastNetRefresh_ = now;
  }
  // Auto update check once, a moment after launch so the first frame paints.
  if (!bootUpdateChecked_ && settings_.get().updateCheckOnStart && frameCount_ > 45) {
    bootUpdateChecked_ = true;
    updateInfo_ = updates_.check();
    if (updateInfo_.available) {
      toast("Update " + updateInfo_.latestVersion + " is available", theme::kInfo);
    }
  }
}

// ------------------------------------------------------------------ input

void App::update(const InputFrame& in, double dt) {
  (void)dt;
  lastMouseX_ = in.mouseX;
  lastMouseY_ = in.mouseY;

  if (keyboard_.isOpen()) {
    keyboard_.update(in);
    if (keyboard_.confirmed()) {
      keyboard_.clearConfirmed();
      std::string value = keyboard_.text();
      auto submit = keyboardSubmit_;
      keyboardSubmit_ = nullptr;
      if (submit) submit(value);
    }
    return;
  }

  if (menu_.active) {
    if (in.pressedBtn(Button::Up)) menu_.focus = std::max(0, menu_.focus - 1);
    if (in.pressedBtn(Button::Down))
      menu_.focus = std::min((int)menu_.items.size() - 1, menu_.focus + 1);
    if (in.pressedBtn(Button::Circle)) {
      menu_ = MenuState();
      return;
    }
    if (in.pressedBtn(Button::Cross) && !menu_.items.empty()) {
      Action action = menu_.items[(size_t)menu_.focus].second;
      menu_ = MenuState();
      if (action) action();
      return;
    }
    if (in.mouseClicked) {
      for (size_t i = 0; i < menu_.items.size(); i++) {
        float y = 300.f + (float)i * 62.f;
        Rect row(880.f, y, 640.f, 56.f);
        if (row.contains(in.mouseX, in.mouseY)) {
          Action action = menu_.items[i].second;
          menu_ = MenuState();
          if (action) action();
          return;
        }
      }
    }
    return;
  }

  if (info_.active) {
    if (in.pressedBtn(Button::Down) || in.pressedBtn(Button::R2)) info_.scroll += 90.f;
    if (in.pressedBtn(Button::Up) || in.pressedBtn(Button::L2)) info_.scroll = std::max(0.f, info_.scroll - 90.f);
    if (in.pressedBtn(Button::Circle) || in.pressedBtn(Button::Cross) || in.pressedBtn(Button::Options))
      info_ = InfoState();
    if (in.wheel != 0) info_.scroll = std::max(0.f, info_.scroll - in.wheel * 60.f);
    return;
  }

  if (confirm_.active) {
    if (in.pressedBtn(Button::Circle)) {
      confirm_ = ConfirmState();
      return;
    }
    if (in.pressedBtn(Button::Cross)) {
      Action action = confirm_.onConfirm;
      confirm_ = ConfirmState();
      if (action) action();
      return;
    }
    return;
  }

  if (in.pressedBtn(Button::L1)) {
    cycleSection(-1);
    return;
  }
  if (in.pressedBtn(Button::R1)) {
    cycleSection(1);
    return;
  }
  if (in.pressedBtn(Button::Options)) {
    globalMenu();
    return;
  }
  if (in.pressedBtn(Button::Triangle)) {
    sectionContextMenu();
    return;
  }

  // Settings sliders / choices take left and right.
  if (section_ == Section::Settings && focusGroup_ == 1) {
    int row = focusOrder_[1];
    Settings& s = settings_.get();
    if (row == 4) {
      if (in.pressedBtn(Button::Left) || in.pressedBtn(Button::Right)) {
        s.bgmVolume = std::max(0.f, std::min(1.f, s.bgmVolume + (in.pressedBtn(Button::Right) ? 0.05f : -0.05f)));
        audio_.setBackgroundVolume(s.bgmVolume);
        saveSettings();
        return;
      }
    } else if (row == 6) {
      if (in.pressedBtn(Button::Left) || in.pressedBtn(Button::Right)) {
        s.mediaVolume =
            std::max(0.f, std::min(1.f, s.mediaVolume + (in.pressedBtn(Button::Right) ? 0.05f : -0.05f)));
        audio_.setMediaVolume(s.mediaVolume);
        saveSettings();
        return;
      }
    } else if (row == 8) {
      if (in.pressedBtn(Button::Left) || in.pressedBtn(Button::Right)) {
        static const char* names[] = {"home", "browser", "media", "files", "downloads",
                                      "system", "network", "updates", "settings"};
        int cur = 0;
        for (int i = 0; i < kSectionCount; i++) {
          if (toLower(s.startSection) == names[i]) cur = i;
        }
        cur = (cur + (in.pressedBtn(Button::Right) ? 1 : kSectionCount - 1)) % kSectionCount;
        s.startSection = names[cur];
        saveSettings();
        return;
      }
    } else if (row == 9) {
      if (in.pressedBtn(Button::Left) || in.pressedBtn(Button::Right)) {
        static const char* engines[] = {"duckduckgo", "wikipedia", "startpage"};
        int cur = 0;
        for (int i = 0; i < 3; i++) {
          if (toLower(s.searchEngine) == engines[i]) cur = i;
        }
        cur = (cur + (in.pressedBtn(Button::Right) ? 1 : 2)) % 3;
        s.searchEngine = engines[cur];
        browser_.setSearchEngine(s.searchEngine);
        saveSettings();
        return;
      }
    }
  }

  int dx = 0, dy = 0;
  if (in.pressedBtn(Button::Left)) dx = -1;
  if (in.pressedBtn(Button::Right)) dx = 1;
  if (in.pressedBtn(Button::Up)) dy = -1;
  if (in.pressedBtn(Button::Down)) dy = 1;
  if (dx == 0 && dy == 0) {
    if (in.axisX < -0.55f) dx = -1;
    else if (in.axisX > 0.55f) dx = 1;
    if (in.axisY < -0.55f) dy = -1;
    else if (in.axisY > 0.55f) dy = 1;
  }
  if (dx || dy) {
    moveFocus(dx, dy);
    return;
  }

  if (in.pressedBtn(Button::Cross)) {
    activateFocused();
    return;
  }

  if (in.pressedBtn(Button::Circle)) {
    // Circle steps back inside a section before leaving it.
    if (section_ == Section::Media && videoFullscreen_) {
      videoFullscreen_ = false;
    } else if (section_ == Section::Browser && browser_.canGoBack()) {
      browserBack();
    } else if (section_ == Section::Files) {
      if (!files_.goBack()) files_.goUp();
      filesNotice_.clear();
    } else if (section_ == Section::Media && mediaPlayer_ >= 0) {
      mediaPlayer_ = -1;
    } else if (section_ != Section::Home) {
      switchSection(Section::Home);
    }
    return;
  }

  if (in.pressedBtn(Button::Square)) {
    switch (section_) {
      case Section::Browser: browserReload(); break;
      case Section::Media:
        if (video_.isOpen() && mediaPlayer_ >= 0) videoFullscreen_ = !videoFullscreen_;
        else if (audio_.hasMedia()) audio_.togglePause();
        break;
      case Section::Files: files_.refresh(); break;
      case Section::Downloads: downloads_.clearFinished(); break;
      case Section::Updates:
        if (!updateBusy_) {
          updateBusy_ = true;
          pumpProgress("Checking for updates", "api.github.com", 0, 0);
          updateInfo_ = updates_.check();
          updateBusy_ = false;
          toast(updateInfo_.error.empty() ? (updateInfo_.available ? "Update available" : "You are up to date")
                                          : updateInfo_.error,
                updateInfo_.available ? theme::kInfo : theme::kTextDim);
        }
        break;
      default: break;
    }
    return;
  }

  if (in.wheel != 0) {
    scroll_[section_] = std::max(0.f, scroll_[section_] - in.wheel * 70.f);
  }

  if (in.mouseClicked) {
    for (auto it = widgets_.rbegin(); it != widgets_.rend(); ++it) {
      if (it->rect.contains(in.mouseX, in.mouseY)) {
        Action action = it->action;
        if (action) action();
        return;
      }
    }
  }
}

// ------------------------------------------------------------------ navigation

Rect App::contentArea() const { return Rect(theme::kContentX, 176.f, theme::kContentW, 800.f); }

Rect App::modalArea() const { return canvas_.bounds(); }

int App::addWidget(const Rect& rect, Action action, int group) {
  Widget w;
  w.rect = rect;
  w.group = group;
  w.order = groupCounts_[group]++;
  w.action = std::move(action);
  widgets_.push_back(std::move(w));
  return widgets_.back().order;
}

bool App::focused(int group, int order) const {
  return focusGroup_ == group && focusOrder_[group] == order;
}

bool App::hovered(const Rect& rect) const {
  return lastMouseX_ >= 0 && rect.contains(lastMouseX_, lastMouseY_);
}

void App::moveFocus(int dx, int dy) {
  if (groupCounts_[0] == 0 && groupCounts_[1] == 0) return;
  if (focusGroup_ == 0) {
    if (dy) {
      focusOrder_[0] = std::max(0, std::min(groupCounts_[0] - 1, focusOrder_[0] + dy));
    }
    if (dx > 0 && groupCounts_[1] > 0) {
      const Widget* cur = nullptr;
      for (const Widget& w : widgets_) {
        if (w.group == 0 && w.order == focusOrder_[0]) cur = &w;
      }
      float cy = cur ? cur->rect.cy() : 400.f;
      int bestOrder = 0;
      float best = 1e9f;
      for (const Widget& w : widgets_) {
        if (w.group != 1) continue;
        if (!w.rect.intersect(contentArea()).empty() || w.rect.cy() < contentArea().bottom()) {
          float d = std::fabs(w.rect.cy() - cy);
          if (d < best) {
            best = d;
            bestOrder = w.order;
          }
        }
      }
      focusGroup_ = 1;
      focusOrder_[1] = bestOrder;
      ensureFocusedVisible();
    }
    return;
  }

  const Widget* cur = nullptr;
  for (const Widget& w : widgets_) {
    if (w.group == 1 && w.order == focusOrder_[1]) cur = &w;
  }
  if (!cur) {
    focusOrder_[1] = 0;
    return;
  }
  float cx = cur->rect.cx(), cy = cur->rect.cy();
  int bestOrder = -1;
  float bestScore = 1e9f;
  for (const Widget& w : widgets_) {
    if (w.group != 1 || w.order == focusOrder_[1]) continue;
    if (w.rect.intersect(contentArea()).empty()) continue;
    float dxc = w.rect.cx() - cx;
    float dyc = w.rect.cy() - cy;
    float primary = 0, secondary = 0;
    if (dx > 0) {
      primary = dxc;
      secondary = std::fabs(dyc);
    } else if (dx < 0) {
      primary = -dxc;
      secondary = std::fabs(dyc);
    } else if (dy > 0) {
      primary = dyc;
      secondary = std::fabs(dxc);
    } else if (dy < 0) {
      primary = -dyc;
      secondary = std::fabs(dxc);
    }
    if (primary < 12.f) continue;
    float score = primary + secondary * 0.65f;
    if (score < bestScore) {
      bestScore = score;
      bestOrder = w.order;
    }
  }
  if (bestOrder >= 0) {
    focusOrder_[1] = bestOrder;
    ensureFocusedVisible();
  } else if (dx < 0 && groupCounts_[0] > 0) {
    int best = 0;
    float bestD = 1e9f;
    for (const Widget& w : widgets_) {
      if (w.group != 0) continue;
      float d = std::fabs(w.rect.cy() - cy);
      if (d < bestD) {
        bestD = d;
        best = w.order;
      }
    }
    focusGroup_ = 0;
    focusOrder_[0] = best;
  }
}

void App::activateFocused() {
  for (const Widget& w : widgets_) {
    if (w.group == focusGroup_ && w.order == focusOrder_[focusGroup_]) {
      Action action = w.action;
      if (action) action();
      return;
    }
  }
}

void App::ensureFocusedVisible() {
  if (focusGroup_ != 1) return;
  Rect view = contentArea();
  for (const Widget& w : widgets_) {
    if (w.group != 1 || w.order != focusOrder_[1]) continue;
    if (w.rect.y < view.y + 6.f) scroll_[section_] -= (view.y + 6.f - w.rect.y);
    if (w.rect.bottom() > view.bottom() - 6.f) scroll_[section_] += (w.rect.bottom() - (view.bottom() - 6.f));
    scroll_[section_] = std::max(0.f, scroll_[section_]);
    return;
  }
}

void App::switchSection(Section s) {
  if (section_ == s) return;
  section_ = s;
  scroll_[section_] = 0;
  focusGroup_ = 1;
  // Land on the first widget of the new section after it renders.
  focusOrder_[1] = 0;
  if (section_ == Section::Media) rescanMedia();
  if (section_ == Section::System) refreshDisks();
  // Network state is cached and refreshed on its normal timer or explicitly
  // from the screen.  Keeping section changes side-effect-free prevents a
  // slow or unavailable network service from destabilising navigation.
}

void App::cycleSection(int dir) {
  int n = kSectionCount;
  int idx = (int)section_;
  idx = (idx + dir + n) % n;
  switchSection((Section)idx);
}

// ------------------------------------------------------------------ modals

void App::openMenu(const std::string& title, std::vector<std::pair<std::string, Action>> items) {
  menu_.active = true;
  menu_.title = title;
  menu_.items = std::move(items);
  menu_.focus = 0;
}

void App::askConfirm(const std::string& title, const std::string& body, const std::string& confirmLabel,
                     Action onConfirm, bool danger) {
  confirm_.active = true;
  confirm_.title = title;
  confirm_.body = body;
  confirm_.confirmLabel = confirmLabel;
  confirm_.onConfirm = std::move(onConfirm);
  confirm_.danger = danger;
}

void App::showInfo(const std::string& title, const std::string& body) {
  info_.active = true;
  info_.title = title;
  info_.body = body;
  info_.scroll = 0;
}

void App::openKeyboard(const std::string& title, const std::string& initial, const std::string& hint,
                       std::function<void(const std::string&)> onSubmit) {
  keyboard_.open(title, initial, 220, hint);
  keyboardSubmit_ = std::move(onSubmit);
}

void App::toast(const std::string& text, Color color) {
  Toast t;
  t.text = text;
  t.color = color;
  t.until = platform::nowSeconds() + 3.6;
  toasts_.push_back(t);
  if (toasts_.size() > 4) toasts_.pop_front();
}

void App::globalMenu() {
  std::vector<std::pair<std::string, Action>> items;
  items.push_back({"Settings", [this]() { switchSection(Section::Settings); }});
  items.push_back({"Check for updates", [this]() {
                     if (updateBusy_) return;
                     updateBusy_ = true;
                     pumpProgress("Checking for updates", "api.github.com", 0, 0);
                     updateInfo_ = updates_.check();
                     updateBusy_ = false;
                     switchSection(Section::Updates);
                   }});
  items.push_back({settings_.get().bgmEnabled ? "Turn background music off" : "Turn background music on",
                   [this]() { toggleBackgroundMusic(); }});
  items.push_back({"Browser help", [this]() {
                     browserNavigate("stuffentials://help");
                   }});
  items.push_back({"About Stuffentials", [this]() {
                     showInfo(kAppName, std::string(kAppVersion) + "\n\n" + kAppTagline +
                                             "\n\nA homebrew multitool for PlayStation 4: media player, "
                                             "reader, file manager, downloader and updater.\n\n"
                                             "Version " + kAppVersion + " (" + buildStamp() + ", " +
                                             buildConfigName() + ")\n"
                                             "Title ID " + kTitleId + "\n\n"
                                             "Licensed under GPL-2.0-or-later. Source, licence records and "
                                             "build notes are in the repository:\n" + kRepoUrl);
                   }});
  items.push_back({"Exit Stuffentials", [this]() {
                     quit_ = true;
                   }});
  openMenu("Menu", std::move(items));
}

void App::sectionContextMenu() {
  if (section_ == Section::Browser) {
    std::vector<std::pair<std::string, Action>> items;
    items.push_back({"Address bar", [this]() {
                       openKeyboard("Address or search", browserAddress_, "example.com",
                                    [this](const std::string& v) { browserNavigate(v); });
                     }});
    items.push_back({"Reload", [this]() { browserReload(); }});
    items.push_back({"Add bookmark", [this]() {
                       if (browser_.url().empty()) return;
                       Bookmark b;
                       b.title = browser_.title().empty() ? browser_.url() : browser_.title();
                       b.url = browser_.url();
                       auto& list = settings_.get().bookmarks;
                       bool exists = false;
                       for (const Bookmark& e : list) {
                         if (e.url == b.url) exists = true;
                       }
                       if (!exists) list.push_back(b);
                       saveSettings();
                       toast("Bookmark added", theme::kSuccess);
                     }});
    items.push_back({"New tab", [this]() {
                       browser_.newTab();
                       browserAddress_ = browser_.url();
                       scroll_[Section::Browser] = 0;
                       toast("Opened new tab", theme::kInfo);
                     }});
    if (browser_.tabCount() > 1) {
      items.push_back({"Close current tab", [this]() {
                         if (browser_.closeTab(browser_.activeTabIndex())) {
                           browserAddress_ = browser_.url();
                           scroll_[Section::Browser] = 0;
                         }
                       }});
    }
    items.push_back({"Find in page", [this]() {
                       openKeyboard("Find in page", browser_.findQuery(), "search text", [this](const std::string& q) {
                         browser_.setFindQuery(trim(q));
                         if (trim(q).empty()) toast("Find cleared", theme::kTextDim);
                         else toast("Highlighting: " + trim(q), theme::kInfo);
                       });
                     }});
    items.push_back({"Zoom in", [this]() {
                       browser_.setZoom(browser_.zoom() + 0.15f);
                       toast("Zoom " + std::to_string((int)std::lround(browser_.zoom() * 100.f)) + "%", theme::kInfo);
                     }});
    items.push_back({"Zoom out", [this]() {
                       browser_.setZoom(browser_.zoom() - 0.15f);
                       toast("Zoom " + std::to_string((int)std::lround(browser_.zoom() * 100.f)) + "%", theme::kInfo);
                     }});
    items.push_back({"Bookmarks", [this]() { browserNavigate("stuffentials://start"); }});
    items.push_back({"History", [this]() { browserNavigate("stuffentials://history"); }});
    items.push_back({"Open in OrbisWeb", [this]() {
                       std::string err;
                       if (platform::launchApp(kOrbisWebTitleId, &err)) {
                         toast("Launching OrbisWeb", theme::kInfo);
                       } else {
                         showInfo("OrbisWeb not available", err);
                       }
                     }});
    openMenu("Browser", std::move(items));
    return;
  }
  if (section_ == Section::Files) {
    const DirEntry* e = files_.selected();
    std::vector<std::pair<std::string, Action>> items;
    if (e) {
      items.push_back({"Open", [this]() {
                         const DirEntry* sel = files_.selected();
                         if (!sel) return;
                         if (sel->isDir) {
                           std::string err;
                           if (!files_.navigate(path::join(files_.path(), sel->name), &err)) toast(err, theme::kDanger);
                         } else {
                           std::string full = path::join(files_.path(), sel->name);
                           MediaKind kind = mediaKindFor(full);
                           if (kind != MediaKind::None) {
                             playMediaPath(full);
                           } else {
                             toast("Nothing to open this file with", theme::kTextDim);
                           }
                         }
                       }});
    }
    items.push_back({"New folder", [this]() {
                       openKeyboard("New folder", "", "Folder name", [this](const std::string& name) {
                         std::string err;
                         if (!files_.makeFolder(name, &err)) toast(err, theme::kDanger);
                         else toast("Folder created", theme::kSuccess);
                       });
                     }});
    if (e) {
      items.push_back({"File info", [this]() {
                         const DirEntry* sel = files_.selected();
                         if (!sel) return;
                         std::string full = path::join(files_.path(), sel->name);
                         std::string ext = path::extension(sel->name);
                         uint64_t sz = sel->isDir ? files_.selectedSize() : sel->size;
                         std::string body = "Name: " + sel->name + "\nType: " +
                                            (sel->isDir ? "Folder" : (ext.empty() ? "File" : toUpper(ext) + " file")) +
                                            "\nSize: " + formatBytes(sz) + " (" + std::to_string(sz) + " bytes)\nPath: " + full;
                         showInfo("File information", body);
                       }});
      items.push_back({"Rename", [this]() {
                         const DirEntry* sel = files_.selected();
                         if (!sel) return;
                         std::string oldName = sel->name;
                         openKeyboard("Rename", oldName, "New name", [this, oldName](const std::string& name) {
                           std::string err;
                           if (name == oldName) return;
                           if (!files_.renameSelected(name, &err)) toast(err, theme::kDanger);
                           else toast("Renamed", theme::kSuccess);
                         });
                       }});
      auto copyDest = [this](bool move) {
        std::vector<std::pair<std::string, Action>> dests;
        for (const std::string& root : files_.roots()) {
          dests.push_back({root, [this, root, move]() {
                             std::string err;
                             auto progress = [this, move](uint64_t got, uint64_t total) {
                               return pumpProgress(move ? "Moving" : "Copying", files_.selected() ? files_.selected()->name : "",
                                                   got, total);
                             };
                             if (!files_.transferSelected(root, move, progress, &err)) {
                               if (err != "cancelled") toast(err, theme::kDanger);
                             } else {
                               toast(move ? "Moved" : "Copied", theme::kSuccess);
                             }
                           }});
        }
        openMenu(move ? "Move to" : "Copy to", std::move(dests));
      };
      items.push_back({"Copy to...", [copyDest]() { copyDest(false); }});
      items.push_back({"Move to...", [copyDest]() { copyDest(true); }});
      items.push_back({"Delete", [this]() {
                         const DirEntry* sel = files_.selected();
                         if (!sel) return;
                         std::string name = sel->name;
                         bool dir = sel->isDir;
                         askConfirm("Delete", "Delete " + std::string(dir ? "folder " : "file ") + name +
                                                  "? This cannot be undone.", "Delete",
                                    [this]() {
                                      std::string err;
                                      if (!files_.deleteSelected(&err)) toast(err, theme::kDanger);
                                      else toast("Deleted", theme::kSuccess);
                                    },
                                    true);
                       }});
    }
    items.push_back({"Sort: " + std::string(files_.sortLabel()), [this]() {
                       files_.cycleSortMode();
                       toast("Sorted by " + std::string(files_.sortLabel()), theme::kInfo);
                     }});
    items.push_back({"Filter by name", [this]() {
                       openKeyboard("Filter files", files_.filter(), "leave blank to clear", [this](const std::string& q) {
                         files_.setFilter(q);
                       });
                     }});
    items.push_back({"Refresh", [this]() { files_.refresh(); }});
    openMenu("Files", std::move(items));
    return;
  }
  if (section_ == Section::Downloads) {
    std::vector<std::pair<std::string, Action>> items;
    items.push_back({"Add download", [this]() {
                       openKeyboard("Download from URL", "https://", "https://example.com/file.zip",
                                    [this](const std::string& url) {
                                      std::string err;
                                      if (!downloads_.add(trim(url), &err)) toast(err, theme::kDanger);
                                      else toast("Added to queue", theme::kSuccess);
                                    });
                     }});
    items.push_back({"Start queue", [this]() {
                       while (downloads_.hasQueued()) {
                         std::string err;
                         bool ran = downloads_.runNext(
                             [this](uint64_t got, uint64_t total) {
                               return pumpProgress("Downloading", downloads_.jobs().empty()
                                                                     ? std::string()
                                                                     : downloads_.jobs().back().fileName,
                                                   got, total);
                             },
                             &err);
                         if (!ran) break;
                       }
                       toast("Queue finished", theme::kSuccess);
                     }});
    items.push_back({"Clear finished", [this]() { downloads_.clearFinished(); }});
    items.push_back({"Open download folder", [this]() {
                       std::string err;
                       if (!files_.navigate(settings_.get().downloadDir, &err)) toast(err, theme::kDanger);
                       else switchSection(Section::Files);
                     }});
    openMenu("Downloads", std::move(items));
    return;
  }
  if (section_ == Section::Media) {
    std::vector<std::pair<std::string, Action>> items;
    items.push_back({"Rescan media folder", [this]() { rescanMedia(); }});
    items.push_back({mediaShuffle_ ? "Shuffle: On" : "Shuffle: Off", [this]() {
                       mediaShuffle_ = !mediaShuffle_;
                       settings_.get().mediaShuffle = mediaShuffle_;
                       saveSettings();
                       toast(mediaShuffle_ ? "Shuffle on" : "Shuffle off", theme::kInfo);
                     }});
    const char* repLabel = mediaRepeat_ == 0 ? "Repeat: Off" : (mediaRepeat_ == 1 ? "Repeat: All" : "Repeat: One");
    items.push_back({repLabel, [this]() {
                       mediaRepeat_ = (mediaRepeat_ + 1) % 3;
                       settings_.get().mediaRepeat = mediaRepeat_;
                       saveSettings();
                       toast(mediaRepeat_ == 0 ? "Repeat off" : (mediaRepeat_ == 1 ? "Repeat all" : "Repeat one"), theme::kInfo);
                     }});
    items.push_back({settings_.get().bgmEnabled ? "Background music off" : "Background music on",
                     [this]() { toggleBackgroundMusic(); }});
    items.push_back({"Open media folder", [this]() {
                       std::string err;
                       if (!files_.navigate(mediaDir(), &err)) toast(err, theme::kDanger);
                       else switchSection(Section::Files);
                     }});
    openMenu("Media", std::move(items));
    return;
  }
  if (section_ == Section::System) {
    openMenu("System", {{"Refresh", [this]() { refreshDisks(); }},
                        {"Export diagnostics", [this]() { exportDiagnostics(); }},
                        {"Self test", [this]() { runSelfTest(); }},
                        {"Licences and sources", [this]() { switchSection(Section::Settings); focusOrder_[1] = 12; }}});
    return;
  }
  if (section_ == Section::Network) {
    openMenu("Network", {{"Refresh", [this]() { refreshNetwork(); }},
                         {"Export network report", [this]() { exportDiagnostics(); }}});
    return;
  }
  if (section_ == Section::Updates) {
    openMenu("Updates", {{"Check now", [this]() {
                            if (updateBusy_) return;
                            updateBusy_ = true;
                            pumpProgress("Checking for updates", "api.github.com", 0, 0);
                            updateInfo_ = updates_.check();
                            updateBusy_ = false;
                          }},
                         {"Open release page", [this]() {
                            browserNavigate(updateInfo_.releasePageUrl.empty() ? std::string(kRepoUrl) + "/releases"
                                                                              : updateInfo_.releasePageUrl);
                          }}});
    return;
  }
  openMenu("Menu", {{"Settings", [this]() { switchSection(Section::Settings); }}});
}

// ------------------------------------------------------------------ data helpers

std::string App::mediaDir() const {
  const std::string& d = settings_.get().mediaDir;
  return d.empty() ? path::join(platform::dataDir(), "Media") : d;
}

void App::saveSettings() {
  if (!settings_.save()) logWarn("settings: cannot save %s", settings_.path().c_str());
}

void App::refreshDisks() {
  sys_ = platform::sysInfo();
  sys_.storageFree = freeSpace(platform::dataDir());
  sys_.storageValid = sys_.storageFree > 0;
  sys_.storagePath = platform::dataDir();
  sys_.appUptimeSec = (int)(platform::nowSeconds() - startTime_);
  if (sys_.memoryTotal == 0) sys_.memoryValid = false;
}

void App::refreshNetwork() { net_ = platform::netInfo(); }

void App::loadBackgroundMusic() {
  std::string path = path::join(path::join(platform::assetsDir(), "music"), "chilllofir-loop.ogg");
  if (!fileExists(path)) {
    bgmReady_ = false;
    bgmNotice_ = "No bundled background track found.";
    return;
  }
  std::string err;
  if (audio_.loadBackground(path, &err)) {
    bgmReady_ = true;
    bgmNotice_.clear();
  } else {
    bgmReady_ = false;
    bgmNotice_ = err;
  }
}

void App::toggleBackgroundMusic() {
  Settings& s = settings_.get();
  s.bgmEnabled = !s.bgmEnabled;
  audio_.setBackgroundEnabled(s.bgmEnabled);
  saveSettings();
  toast(s.bgmEnabled ? "Background music on" : "Background music off", theme::kTextDim);
}

void App::rescanMedia() {
  mediaList_.clear();
  std::string dir = mediaDir();
  ensureDir(dir);
  auto entries = listDir(dir);
  for (const DirEntry& e : entries) {
    if (e.isDir) continue;
    std::string full = path::join(dir, e.name);
    if (mediaKindFor(full) != MediaKind::None) mediaList_.push_back(full);
  }
  mediaSel_ = std::max(0, std::min(mediaSel_, (int)mediaList_.size() - 1));
  if (mediaList_.empty()) {
    mediaNotice_ = "Put music, JPEG/MJPEG video or images in " + dir + " then rescan.";
  } else {
    mediaNotice_.clear();
  }
}

void App::playMediaPath(const std::string& path) {
  MediaKind kind = mediaKindFor(path);
  if (kind == MediaKind::None) {
    toast("Unsupported file type", theme::kDanger);
    return;
  }
  video_.close();
  mediaIsVideo_ = false;
  mediaNotice_.clear();
  int index = -1;
  for (size_t i = 0; i < mediaList_.size(); i++) {
    if (mediaList_[i] == path) index = (int)i;
  }
  if (index < 0) {
    mediaList_.push_back(path);
    index = (int)mediaList_.size() - 1;
  }
  mediaSel_ = index;
  mediaPlayer_ = index;
  if (kind == MediaKind::Audio) {
    std::string err;
    if (!audio_.playMedia(path, &err)) {
      mediaNotice_ = err;
      mediaPlayer_ = -1;
      toast(err, theme::kDanger);
      return;
    }
  } else {
    std::string err;
    if (!video_.open(path, &err)) {
      mediaNotice_ = err;
      mediaPlayer_ = -1;
      toast(err, theme::kDanger);
      return;
    }
    mediaIsVideo_ = !video_.isStillImage();
  }
  settings_.get().lastMediaPath = path;
  saveSettings();
}

void App::openMediaIndex(int index) {
  if (index < 0 || index >= (int)mediaList_.size()) return;
  playMediaPath(mediaList_[(size_t)index]);
}

void App::nextMediaTrack(int dir) {
  if (mediaList_.empty()) return;
  int n = (int)mediaList_.size();
  int next = mediaSel_;
  if (mediaShuffle_ && n > 1) {
    uint32_t seed = (uint32_t)(nowUnix() ^ (frameCount_ * 2654435761u));
    next = (int)(seed % (uint32_t)n);
    if (next == mediaSel_) next = (mediaSel_ + 1) % n;
  } else {
    next = (mediaSel_ + dir + n) % n;
  }
  openMediaIndex(next);
}

void App::browserNavigate(const std::string& input) {
  std::string err;
  if (browser_.navigate(input, &err)) {
    browserAddress_ = browser_.url();
    history_.add(browser_.title(), browser_.url());
    history_.save();
    scroll_[Section::Browser] = 0;
    browserSel_ = 0;
  } else if (!err.empty()) {
    browserNotice_ = err;
    toast(err, theme::kDanger);
  }
}

void App::browserReload() {
  std::string err;
  browser_.reload(&err);
  browserAddress_ = browser_.url();
}

void App::browserBack() {
  browser_.back();
  browserAddress_ = browser_.url();
}

void App::browserForward() {
  browser_.forward();
  browserAddress_ = browser_.url();
}

std::string App::pageSubtitle() const {
  switch (section_) {
    case Section::Home: return "Your console, one place.";
    case Section::Browser: return "Read the web over HTTPS. JavaScript is off by design.";
    case Section::Media: return "Music, MJPEG video and images from your media folder.";
    case Section::Files: return "Browse, copy, move, rename and delete on your own storage.";
    case Section::Downloads: return "HTTPS downloads with resume-safe temporary files.";
    case Section::System: return "What this console is doing right now.";
    case Section::Network: return "Connection state straight from the system.";
    case Section::Updates: return "Verified updates, published on GitHub.";
    case Section::Settings: return "Tune the app. Everything is stored locally.";
    default: return "";
  }
}

const char* App::sectionName(Section s) const {
  switch (s) {
    case Section::Home: return "Home";
    case Section::Browser: return "Browser";
    case Section::Media: return "Media";
    case Section::Files: return "Files";
    case Section::Downloads: return "Downloads";
    case Section::System: return "System";
    case Section::Network: return "Network";
    case Section::Updates: return "Updates";
    case Section::Settings: return "Settings";
    default: return "";
  }
}

Icon App::sectionIcon(Section s) const {
  switch (s) {
    case Section::Home: return Icon::Home;
    case Section::Browser: return Icon::Globe;
    case Section::Media: return Icon::Play;
    case Section::Files: return Icon::Folder;
    case Section::Downloads: return Icon::Download;
    case Section::System: return Icon::Cpu;
    case Section::Network: return Icon::Wifi;
    case Section::Updates: return Icon::Refresh;
    case Section::Settings: return Icon::Settings;
    default: return Icon::Sparkle;
  }
}

// ------------------------------------------------------------------ render

void App::render() {
  groupCounts_[0] = groupCounts_[1] = 0;
  widgets_.clear();

  if (section_ == Section::Media && videoFullscreen_ && video_.isOpen()) {
    canvas_.clear(rgb(0x000000));
    const Bitmap& bmp = video_.frame();
    if (!bmp.empty()) {
      float scale = std::min(1920.f / (float)bmp.width, 1080.f / (float)bmp.height);
      float w = bmp.width * scale, h = bmp.height * scale;
      Rect dst((1920.f - w) * 0.5f, (1080.f - h) * 0.5f, w, h);
      drawBitmap(canvas_, bmp, dst, 0.f);
    }
    std::string sub = video_.subtitleAt(video_.position());
    if (!sub.empty()) {
      Painter fp(canvas_, text_);
      float sy = 980.f;
      for (const std::string& line : fp.text().wrap(FontFace::Medium, 28.f, sub, 1600.f)) {
        float tw = fp.width(FontFace::Medium, 28.f, line);
        Rect box(960.f - tw * 0.5f, sy, tw, 38.f);
        canvas_.fillRoundRect(box.inset(-14.f, -6.f), 8.f, rgba(0x000000, 0.65f));
        fp.text(box, FontFace::Medium, 28.f, line, theme::kText, TextAlign::Center);
        sy += 40.f;
      }
    }
    Painter fp(canvas_, text_);
    fp.hint(48.f, 1044.f, Button::Circle, "Exit fullscreen", theme::kTextDim);
    drawToasts(fp);
    return;
  }

  if (backdropSection_ != (int)section_) {
    Painter bp(backdrop_, text_);
    drawBackdrop(bp);
    backdropSection_ = (int)section_;
  }
  canvas_.copyFrom(backdrop_);

  Painter p(canvas_, text_);
  drawSidebar(p);
  drawHeader(p);
  drawFooter(p);

  Rect content = contentArea();
  canvas_.pushClip(content, 0);
  switch (section_) {
    case Section::Home: screenHome(p, content); break;
    case Section::Browser: screenBrowser(p, content); break;
    case Section::Media: screenMedia(p, content); break;
    case Section::Files: screenFiles(p, content); break;
    case Section::Downloads: screenDownloads(p, content); break;
    case Section::System: screenSystem(p, content); break;
    case Section::Network: screenNetwork(p, content); break;
    case Section::Updates: screenUpdates(p, content); break;
    case Section::Settings: screenSettings(p, content); break;
    default: break;
  }
  canvas_.popClip();

  drawModals(p);
  drawToasts(p);

  // Keep focus valid for the next frame.
  if (focusOrder_[0] >= groupCounts_[0]) focusOrder_[0] = std::max(0, groupCounts_[0] - 1);
  if (focusOrder_[1] >= groupCounts_[1]) focusOrder_[1] = std::max(0, groupCounts_[1] - 1);
  if (focusGroup_ == 0 && groupCounts_[0] == 0) focusGroup_ = 1;
  if (focusGroup_ == 1 && groupCounts_[1] == 0 && groupCounts_[0] > 0) focusGroup_ = 0;
}

void App::present() { platform::present(canvas_.pixels(), canvas_.width(), canvas_.height()); }

// ------------------------------------------------------------------ chrome

void App::drawBackdrop(Painter& p) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)section_);
  c.clear(theme::kBgDeep);
  c.fillRectV(c.bounds(), Gradient{rgb(0x0C1020), rgb(0x07090D)});
  c.circleShadow(1720.f, -80.f, 620.f, 320.f, rgba(accent.r << 16 | accent.g << 8 | accent.b, 0.16f));
  c.glow(Rect(1130.f, -260.f, 900.f, 820.f), 420.f, 0.f, rgba(accent.r << 16 | accent.g << 8 | accent.b, 0.10f));
  // Faint architectural grid.
  for (float x = 60.f; x < 1920.f; x += 96.f) {
    c.fillRect(Rect(x, 0, 1, 1080), rgba(0xFFFFFF, 0.016f));
  }
  for (float y = 40.f; y < 1080.f; y += 96.f) {
    c.fillRect(Rect(0, y, 1920, 1), rgba(0xFFFFFF, 0.013f));
  }
  c.grain(c.bounds(), 0.020f, 0xBEEF + (uint32_t)section_ * 7919u);
}

void App::drawSidebar(Painter& p) {
  Canvas& c = p.canvas();
  Rect panel(0, 0, theme::kSidebarW, 1080);
  c.fillRectV(panel, Gradient{rgb(0x0B0F19), rgb(0x080B12)});
  c.fillRect(Rect(theme::kSidebarW - 1, 0, 1, 1080), rgba(0xFFFFFF, 0.05f));

  Color accent = theme::sectionAccent((int)section_);

  // Brand mark.
  Rect mark(40, 46, 58, 58);
  c.shadow(mark, 16.f, 18.f, rgba(0x5B76FF, 0.45f), 8.f);
  c.fillRoundRect(mark, 16.f, accent);
  c.fillRoundRect(mark.inset(2.f), 14.f, mix(accent, theme::kBgDeep, 0.25f));
  p.text(mark, FontFace::DisplayBold, 36.f, "S", theme::kTextOnAccent, TextAlign::Center);
  p.text(Rect(116, 46, 168, 34), FontFace::DisplaySemiBold, 25.f, "STUFFENTIALS", theme::kText);
  p.text(Rect(116, 80, 168, 22), FontFace::Medium, 12.f, "PS4 MULTITOOL  \xC2\xB7  " + std::string(kAppVersion),
         theme::kTextFaint);

  // Section list.
  float y = kSidebarItemY;
  for (int i = 0; i < kSectionCount; i++) {
    Section sec = (Section)i;
    Rect row(24, y, theme::kSidebarW - 48, kSidebarItemH);
    int order = addWidget(row, [this, sec]() { switchSection(sec); }, 0);
    bool active = section_ == sec;
    bool f = focused(0, order);
    bool h = hovered(row);
    Color thisAccent = theme::sectionAccent(i);
    if (active) {
      c.fillRoundRect(row, 14.f, rgba(0xFFFFFF, 0.055f));
      c.fillRoundRect(Rect(row.x, row.y + 12.f, 4.f, row.h - 24.f), 2.f, thisAccent);
    } else if (f || h) {
      c.fillRoundRect(row, 14.f, rgba(0xFFFFFF, 0.035f));
    }
    if (f) c.strokeRoundRect(row, 14.f, withAlpha(thisAccent, 0.85f), 2.f);
    Color iconColor = active ? thisAccent : (f ? theme::kText : theme::kTextDim);
    p.icon(sectionIcon(sec), Rect(row.x + 22.f, row.y + 18.f, 26.f, 26.f), iconColor, 2.f);
    p.text(Rect(row.x + 62.f, row.y, row.w - 80.f, row.h), active ? FontFace::SemiBold : FontFace::Medium,
           18.f, sectionName(sec), active ? theme::kText : (f ? theme::kText : theme::kTextDim));
    if (active) {
      c.fillCircle(row.right() - 20.f, row.cy(), 3.5f, thisAccent);
    }
    y += kSidebarItemH + kSidebarItemGap;
  }

  // Storage card.
  Rect card(24, 908, theme::kSidebarW - 48, 132);
  p.panel(card, rgba(0xFFFFFF, 0.032f), rgba(0xFFFFFF, 0.06f), 16.f);
  p.text(Rect(card.x + 18.f, card.y + 14.f, card.w - 36.f, 22.f), FontFace::SemiBold, 13.f, "STORAGE",
         theme::kTextFaint);
  float frac = 0.f;
  std::string label = "Unavailable";
  uint64_t total = sys_.storageTotal > 0 ? sys_.storageTotal : 0;
  if (sys_.storageFree > 0) {
    frac = 0.18f;
    label = formatBytes(sys_.storageFree) + " free";
  }
  if (total > 0 && sys_.storageFree > 0) {
    frac = (float)(total - sys_.storageFree) / (float)total;
  }
  Rect bar(card.x + 18.f, card.y + 52.f, card.w - 36.f, 8.f);
  p.progress(bar, frac, rgba(0xFFFFFF, 0.08f), theme::sectionAccent(5), 4.f, false);
  p.text(Rect(card.x + 18.f, card.y + 70.f, card.w - 36.f, 22.f), FontFace::Medium, 16.f, label, theme::kText);
  bool netOk = net_.connected;
  c.fillCircle(card.x + 24.f, card.y + 110.f, 5.f, netOk ? theme::kSuccess : theme::kTextFaint);
  p.text(Rect(card.x + 38.f, card.y + 98.f, card.w - 56.f, 24.f), FontFace::Regular, 14.f,
         netOk ? (net_.connectionType.empty() ? "Connected" : net_.connectionType) : "No network",
         netOk ? theme::kTextDim : theme::kTextFaint);
  if (settings_.get().bgmEnabled && audio_.backgroundAvailable()) {
    p.icon(Icon::Music, Rect(card.right() - 40.f, card.y + 100.f, 20.f, 20.f), theme::kTextFaint, 2.f);
  }
}

void App::drawHeader(Painter& p) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)section_);
  Rect title(theme::kContentX, 36.f, 860.f, 66.f);
  p.text(title, FontFace::DisplayBold, 46.f, sectionName(section_), theme::kText);
  Rect sub(theme::kContentX, 104.f, 900.f, 30.f);
  p.text(sub, FontFace::Regular, 18.f, pageSubtitle(), theme::kTextDim);
  c.fillRoundRect(Rect(theme::kContentX, 146.f, 58.f, 4.f), 2.f, accent);

  // Clock.
  bool use24 = settings_.get().clock24h;
  std::string timeText = clock_.valid ? formatClock(clock_.hour, clock_.minute, use24) : "--:--";
  std::string dateText = clock_.valid ? formatDateLong(clock_.year, clock_.month, clock_.day) : "";
  p.text(Rect(1520.f, 30.f, 340.f, 62.f), FontFace::DisplaySemiBold, 44.f, timeText, theme::kText, TextAlign::Right);
  p.text(Rect(1520.f, 94.f, 340.f, 24.f), FontFace::Regular, 15.f, dateText, theme::kTextFaint, TextAlign::Right);

  // Network and music chips.
  Rect netChip(1236.f, 42.f, 250.f, 38.f);
  c.fillRoundRect(netChip, 19.f, rgba(0xFFFFFF, 0.04f));
  c.fillCircle(netChip.x + 18.f, netChip.cy(), 5.f, net_.connected ? theme::kSuccess : theme::kTextFaint);
  std::string netLabel = net_.connected ? (net_.connectionType.empty() ? "Online" : net_.connectionType)
                                        : "Offline";
  if (net_.connected && !net_.ip.empty()) netLabel += "  " + net_.ip;
  p.text(Rect(netChip.x + 34.f, netChip.y, netChip.w - 46.f, netChip.h), FontFace::Medium, 14.f, netLabel,
         net_.connected ? theme::kTextDim : theme::kTextFaint);
  Rect bgmChip(1020.f, 42.f, 196.f, 38.f);
  c.fillRoundRect(bgmChip, 19.f, rgba(0xFFFFFF, 0.04f));
  bool bgmOn = settings_.get().bgmEnabled && audio_.backgroundAvailable();
  p.icon(bgmOn ? Icon::Music : Icon::VolumeMute, Rect(bgmChip.x + 12.f, bgmChip.y + 9.f, 20.f, 20.f),
         bgmOn ? theme::kTextDim : theme::kTextFaint, 2.f);
  p.text(Rect(bgmChip.x + 40.f, bgmChip.y, bgmChip.w - 52.f, bgmChip.h), FontFace::Medium, 14.f,
         bgmOn ? "Lo-fi playing" : "Lo-fi off", bgmOn ? theme::kTextDim : theme::kTextFaint);
  if (settings_.get().showFps) {
    p.text(Rect(theme::kContentX, 36.f, 400.f, 16.f), FontFace::Regular, 12.f,
           std::to_string((int)std::lround(fpsSmoothed_)) + " fps", rgba(0xFFFFFF, 0.25f));
  }
}

void App::drawFooter(Painter& p) {
  Canvas& c = p.canvas();
  Rect bar(theme::kContentX, 996.f, theme::kContentW, 56.f);
  c.fillRect(Rect(bar.x, bar.y, bar.w, 1), rgba(0xFFFFFF, 0.055f));
  float x = bar.x;
  float baseline = bar.y + 36.f;
  auto hint = [&](Button b, const std::string& label) {
    p.hint(x, baseline, b, label, theme::kTextDim);
    x += p.hintWidth(b, label) + 34.f;
  };
  hint(Button::Cross, "Select");
  if (section_ == Section::Browser) {
    hint(Button::Circle, "Back");
    hint(Button::Square, "Reload");
    hint(Button::Triangle, "Browser menu");
  } else if (section_ == Section::Files) {
    hint(Button::Circle, "Back");
    hint(Button::Triangle, "File actions");
  } else if (section_ == Section::Media) {
    hint(Button::Circle, "Library");
    hint(Button::Square, "Pause");
    hint(Button::Triangle, "Media menu");
  } else if (section_ == Section::Downloads) {
    hint(Button::Circle, "Home");
    hint(Button::Triangle, "Download actions");
  } else if (section_ == Section::Updates) {
    hint(Button::Circle, "Home");
    hint(Button::Triangle, "Update actions");
  } else {
    hint(Button::Circle, "Back");
    hint(Button::Triangle, "Menu");
  }
  hint(Button::L1, "Prev section");
  hint(Button::R1, "Next section");
  hint(Button::Options, "Menu");

  std::string status = std::string(kAppName) + " " + kAppVersion;
  p.text(Rect(bar.right() - 360.f, bar.y + 18.f, 360.f, 26.f), FontFace::Regular, 13.f, status,
         theme::kTextFaint, TextAlign::Right);
  (void)c;
}

void App::drawModals(Painter& p) {
  Canvas& c = p.canvas();
  if (keyboard_.isOpen()) {
    c.fillRect(c.bounds(), theme::kOverlay);
    c.blurRegion(c.bounds(), 14);
    keyboard_.draw(p, modalArea(), (float)platform::nowSeconds());
    return;
  }
  if (menu_.active) {
    c.fillRect(c.bounds(), theme::kOverlay);
    c.blurRegion(c.bounds(), 10);
    float h = 128.f + (float)menu_.items.size() * 62.f;
    Rect panel(880.f, 270.f, 760.f, std::min(h, 760.f));
    c.shadow(panel, 24.f, 40.f, rgba(0x000000, 0.6f), 14.f);
    p.panel(panel, theme::kPanel, theme::kBorderHi, 22.f);
    p.text(Rect(panel.x + 30.f, panel.y + 22.f, panel.w - 60.f, 36.f), FontFace::SemiBold, 24.f, menu_.title,
           theme::kText);
    p.text(Rect(panel.x + 30.f, panel.y + 58.f, panel.w - 60.f, 22.f), FontFace::Regular, 13.f, "MENU",
           theme::kTextFaint);
    float y = panel.y + 96.f;
    for (size_t i = 0; i < menu_.items.size(); i++) {
      Rect row(panel.x + 22.f, y, panel.w - 44.f, 56.f);
      bool f = (int)i == menu_.focus;
      if (f) {
        c.fillRoundRect(row, 12.f, theme::kAccent);
        c.shadow(row, 12.f, 14.f, rgba(0x5B76FF, 0.35f), 4.f);
      }
      p.text(Rect(row.x + 20.f, row.y, row.w - 60.f, row.h), f ? FontFace::SemiBold : FontFace::Regular, 18.f,
             menu_.items[i].first, f ? theme::kTextOnAccent : theme::kText);
      p.icon(Icon::ChevronRight, Rect(row.right() - 36.f, row.y + 18.f, 18.f, 18.f),
             f ? theme::kTextOnAccent : theme::kTextFaint, 2.f);
      y += 62.f;
    }
    p.hint(panel.x + 30.f, panel.bottom() - 24.f, Button::Circle, "Close", theme::kTextDim);
    return;
  }
  if (info_.active) {
    c.fillRect(c.bounds(), theme::kOverlay);
    c.blurRegion(c.bounds(), 12);
    Rect panel(460.f, 210.f, 1000.f, 690.f);
    c.shadow(panel, 24.f, 44.f, rgba(0x000000, 0.6f), 16.f);
    p.panel(panel, theme::kPanel, theme::kBorderHi, 22.f);
    p.text(Rect(panel.x + 34.f, panel.y + 24.f, panel.w - 68.f, 44.f), FontFace::SemiBold, 26.f, info_.title,
           theme::kText);
    c.fillRect(Rect(panel.x + 34.f, panel.y + 80.f, panel.w - 68.f, 1), rgba(0xFFFFFF, 0.07f));
    Rect body(panel.x + 34.f, panel.y + 94.f, panel.w - 68.f, panel.h - 150.f);
    canvas_.pushClip(body);
    float y = body.y - info_.scroll;
    float maxY = y;
    for (const std::string& para : split(info_.body, '\n')) {
      if (para.empty()) {
        y += 12.f;
        continue;
      }
      for (const std::string& line : p.text().wrap(FontFace::Regular, 17.f, para, body.w - 10.f)) {
        p.draw(FontFace::Regular, 17.f, body.x, y + 15.f, line, theme::kTextDim);
        y += 25.f;
      }
      maxY = y;
    }
    canvas_.popClip();
    float frac = std::min(1.f, (info_.scroll + body.h) / std::max(body.h, maxY - body.y + info_.scroll + 1.f));
    if (frac < 1.f) {
      p.scrollbar(Rect(panel.right() - 18.f, body.y, 5.f, body.h),
                  body.h * (frac < 0.99f ? (info_.scroll / std::max(1.f, maxY - body.y + info_.scroll)) : 0.f),
                  frac, rgba(0xFFFFFF, 0.22f));
    }
    p.hint(panel.x + 34.f, panel.bottom() - 26.f, Button::Circle, "Close", theme::kTextDim);
    p.hint(panel.x + 170.f, panel.bottom() - 26.f, Button::Down, "Scroll", theme::kTextDim);
    return;
  }
  if (confirm_.active) {
    c.fillRect(c.bounds(), theme::kOverlay);
    c.blurRegion(c.bounds(), 12);
    Rect panel(560.f, 360.f, 800.f, 360.f);
    c.shadow(panel, 22.f, 40.f, rgba(0x000000, 0.6f), 16.f);
    p.panel(panel, theme::kPanel, theme::kBorderHi, 22.f);
    p.icon(confirm_.danger ? Icon::Alert : Icon::Info, Rect(panel.x + 34.f, panel.y + 30.f, 34.f, 34.f),
           confirm_.danger ? theme::kDanger : theme::kInfo, 2.f);
    p.text(Rect(panel.x + 84.f, panel.y + 28.f, panel.w - 120.f, 40.f), FontFace::SemiBold, 26.f, confirm_.title,
           theme::kText);
    float y = panel.y + 84.f;
    for (const std::string& line : p.text().wrap(FontFace::Regular, 17.f, confirm_.body, panel.w - 84.f)) {
      p.draw(FontFace::Regular, 17.f, panel.x + 42.f, y + 15.f, line, theme::kTextDim);
      y += 25.f;
    }
    Color accent = confirm_.danger ? theme::kDanger : theme::kAccent;
    Rect yes(panel.x + 42.f, panel.bottom() - 84.f, 220.f, 50.f);
    c.fillRoundRect(yes, 12.f, accent);
    p.text(yes, FontFace::SemiBold, 17.f, confirm_.confirmLabel, theme::kTextOnAccent, TextAlign::Center);
    p.hint(panel.x + 300.f, panel.bottom() - 60.f, Button::Cross, "Confirm", theme::kTextDim);
    p.hint(panel.x + 470.f, panel.bottom() - 60.f, Button::Circle, "Cancel", theme::kTextDim);
  }
}

void App::drawToasts(Painter& p) {
  Canvas& c = p.canvas();
  double now = platform::nowSeconds();
  int shown = 0;
  for (auto it = toasts_.begin(); it != toasts_.end();) {
    if (now > it->until) {
      it = toasts_.erase(it);
      continue;
    }
    ++it;
  }
  float y = 930.f;
  for (auto it = toasts_.rbegin(); it != toasts_.rend() && shown < 3; ++it, ++shown) {
    float alpha = (float)std::min(1.0, (it->until - now) / 0.4);
    Rect r(1180.f, y, 680.f, 58.f);
    c.shadow(r, 14.f, 18.f, rgba(0x000000, 0.4f), 8.f);
    c.fillRoundRect(r, 14.f, withAlpha(mix(theme::kPanel, it->color, 0.12f), alpha));
    c.strokeRoundRect(r, 14.f, withAlpha(it->color, 0.45f * alpha), 1.f);
    c.fillCircle(r.x + 24.f, r.cy(), 6.f, withAlpha(it->color, alpha));
    p.text(Rect(r.x + 44.f, r.y, r.w - 60.f, r.h), FontFace::Medium, 16.f, it->text,
           withAlpha(theme::kText, alpha));
    y -= 68.f;
  }
}

bool App::pumpProgress(const std::string& title, const std::string& subject, uint64_t got, uint64_t total,
                       const std::string& note) {
  double now = platform::nowSeconds();
  InputFrame in;
  if (!platform::poll(in)) {
    quit_ = true;
    return false;
  }
  if (in.pressedBtn(Button::Circle) || in.pressedBtn(Button::Options)) return false;
  if (now - progressLastDraw_ < 0.05 && total != 0) return true;
  progressLastDraw_ = now;

  if (progressStart_ == 0 || got < progressLastBytes_) {
    progressStart_ = now;
    progressLastBytes_ = 0;
  }
  double speed = 0;
  if (now - progressStart_ > 0.3 && got > 0) speed = (double)got / (now - progressStart_);
  progressLastBytes_ = got;

  canvas_.copyFrom(backdrop_);
  Painter p(canvas_, text_);
  Canvas& c = canvas_;
  c.fillRect(c.bounds(), theme::kOverlay);
  c.blurRegion(c.bounds(), 8);
  Rect panel(560.f, 380.f, 800.f, 320.f);
  c.shadow(panel, 24.f, 40.f, rgba(0x000000, 0.6f), 16.f);
  p.panel(panel, theme::kPanel, theme::kBorderHi, 22.f);
  p.icon(Icon::CloudDownload, Rect(panel.x + 34.f, panel.y + 32.f, 38.f, 38.f), theme::kAccent, 2.f);
  p.text(Rect(panel.x + 88.f, panel.y + 30.f, panel.w - 120.f, 40.f), FontFace::SemiBold, 24.f, title,
         theme::kText);
  if (!subject.empty()) {
    p.textEllipsized(Rect(panel.x + 34.f, panel.y + 92.f, panel.w - 68.f, 26.f), FontFace::Regular, 16.f,
                     subject, theme::kTextDim);
  }
  Rect bar(panel.x + 34.f, panel.y + 136.f, panel.w - 68.f, 12.f);
  float frac = total > 0 ? (float)((double)got / (double)total) : 0.f;
  frac = std::max(0.f, std::min(1.f, frac));
  if (total > 0) {
    p.progress(bar, frac, rgba(0xFFFFFF, 0.08f), theme::kAccent, 6.f);
    std::string line = formatBytes(got) + " / " + formatBytes(total) + "   " + std::to_string((int)(frac * 100)) + "%";
    if (speed > 0) line += "   " + formatSpeed(speed);
    p.text(Rect(panel.x + 34.f, panel.y + 158.f, panel.w - 68.f, 24.f), FontFace::Regular, 15.f, line,
           theme::kTextDim);
  } else {
    p.spinner(Rect(panel.cx() - 18.f, panel.y + 130.f, 36.f, 36.f), (float)now * 2.4f, theme::kAccent);
    p.text(Rect(panel.x + 34.f, panel.y + 180.f, panel.w - 68.f, 24.f), FontFace::Regular, 15.f,
           note.empty() ? "Contacting server..." : note, theme::kTextDim, TextAlign::Center);
  }
  p.hint(panel.x + 34.f, panel.bottom() - 30.f, Button::Circle, "Cancel", theme::kTextDim);
  platform::present(canvas_.pixels(), canvas_.width(), canvas_.height());
  return true;
}

}  // namespace stf

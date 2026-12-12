// PS4 Stuffentials - application shell, navigation and screens.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/settings.h"
#include "gfx/canvas.h"
#include "gfx/font.h"
#include "modules/browser.h"
#include "modules/downloads.h"
#include "modules/files.h"
#include "modules/media.h"
#include "modules/updates.h"
#include "platform/platform.h"
#include "ui/keyboard.h"
#include "ui/theme.h"
#include "ui/ui.h"

namespace stf {

enum class Section {
  Home = 0,
  Browser,
  Media,
  Files,
  Downloads,
  System,
  Network,
  Updates,
  Settings,
  Count
};

// Per-section scroll offset, indexed by Section.
struct ScrollMap {
  float v[(int)Section::Count] = {};
  float& operator[](Section s) { return v[(int)s]; }
  float operator[](Section s) const { return v[(int)s]; }
};

constexpr int kSectionCount = (int)Section::Count;

class App {
 public:
  App();
  ~App();

  int run();
  // Screenshot-verification mode (--shot): cycles sections, saves PNGs, exits.
  void enableShotMode() { shotMode_ = true; }

 private:
  using Action = std::function<void()>;

  struct Widget {
    Rect rect;
    int group = 1;
    int order = 0;
    Action action;
  };

  struct ConfirmState {
    bool active = false;
    std::string title;
    std::string body;
    std::string confirmLabel = "Confirm";
    Action onConfirm;
    bool danger = false;
  };

  struct InfoState {
    bool active = false;
    std::string title;
    std::string body;
    float scroll = 0;
  };

  struct MenuState {
    bool active = false;
    std::string title;
    std::vector<std::pair<std::string, Action>> items;
    int focus = 0;
  };

  struct Toast {
    std::string text;
    Color color;
    double until = 0;
  };

  bool init();
  void shutdown();
  void boot();
  void frame();
  void update(const InputFrame& in, double dt);
  void render();
  void present();

  // Chrome.
  void drawBackdrop(Painter& p);
  void drawSidebar(Painter& p);
  void drawHeader(Painter& p);
  void drawFooter(Painter& p);
  void drawModals(Painter& p);
  void drawToasts(Painter& p);

  // Screens.
  void screenHome(Painter& p, const Rect& r);
  void screenBrowser(Painter& p, const Rect& r);
  void screenMedia(Painter& p, const Rect& r);
  void screenFiles(Painter& p, const Rect& r);
  void screenDownloads(Painter& p, const Rect& r);
  void screenSystem(Painter& p, const Rect& r);
  void screenNetwork(Painter& p, const Rect& r);
  void screenUpdates(Painter& p, const Rect& r);
  void screenSettings(Painter& p, const Rect& r);

  // Navigation.
  Rect contentArea() const;
  Rect modalArea() const;
  int addWidget(const Rect& rect, Action action, int group = 1);
  bool focused(int group, int order) const;
  bool hovered(const Rect& rect) const;
  void moveFocus(int dx, int dy);
  void activateFocused();
  void ensureFocusedVisible();
  void switchSection(Section s);
  void cycleSection(int dir);

  // Modal helpers.
  void openMenu(const std::string& title, std::vector<std::pair<std::string, Action>> items);
  void askConfirm(const std::string& title, const std::string& body, const std::string& confirmLabel,
                  Action onConfirm, bool danger = false);
  void showInfo(const std::string& title, const std::string& body);
  void openKeyboard(const std::string& title, const std::string& initial, const std::string& hint,
                    std::function<void(const std::string&)> onSubmit);
  void toast(const std::string& text, Color color);
  void sectionContextMenu();
  void globalMenu();
  // Draws a cancellable progress screen. Returns false when the user cancels.
  bool pumpProgress(const std::string& title, const std::string& subject, uint64_t got, uint64_t total,
                    const std::string& note = "");

  // Data helpers.
  void refreshDisks();
  void refreshNetwork();
  void loadBackgroundMusic();
  void rescanMedia();
  void playMediaPath(const std::string& path);
  void openMediaIndex(int index);
  void nextMediaTrack(int dir = 1);
  void browserNavigate(const std::string& input);
  void browserReload();
  void browserBack();
  void browserForward();
  void toggleBackgroundMusic();
  void saveSettings();
  void runSelfTest();
  void exportDiagnostics();
  std::string mediaDir() const;
  std::string pageSubtitle() const;
  const char* sectionName(Section s) const;
  Icon sectionIcon(Section s) const;

  // State.
  Canvas canvas_;
  Canvas backdrop_;
  TextEngine text_;
  bool havePainter_ = false;

  SettingsStore settings_;
  HistoryStore history_;
  AudioEngine audio_;
  VideoPlayer video_;
  Browser browser_;
  FileBrowser files_;
  DownloadManager downloads_;
  UpdateService updates_;
  Keyboard keyboard_;

  Section section_ = Section::Home;
  bool quit_ = false;
  bool shotMode_ = false;  // --shot: cycle sections, save PNGs, exit
  bool exitFromMenu_ = false;

  std::vector<Widget> widgets_;
  int groupCounts_[2] = {0, 0};
  int focusGroup_ = 1;
  int focusOrder_[2] = {0, 0};
  ScrollMap scroll_;
  float lastMouseX_ = -1, lastMouseY_ = -1;

  ConfirmState confirm_;
  InfoState info_;
  MenuState menu_;
  std::function<void(const std::string&)> keyboardSubmit_;
  std::deque<Toast> toasts_;

  // Live information.
  platform::TimeInfo clock_;
  platform::SysInfo sys_;
  platform::NetInfo net_;
  double lastDiskRefresh_ = 0;
  double lastNetRefresh_ = 0;
  double lastClockRefresh_ = 0;

  // Media.
  std::vector<std::string> mediaList_;
  int mediaSel_ = 0;
  int mediaPlayer_ = -1;
  bool mediaIsVideo_ = false;
  bool mediaShuffle_ = false;
  int mediaRepeat_ = 0;  // 0=off, 1=all, 2=one
  bool videoFullscreen_ = false;
  bool mediaAutoAdvanced_ = false;
  std::string mediaNotice_;
  bool bgmReady_ = false;
  std::string bgmNotice_;

  // Browser.
  std::string browserAddress_;
  uint64_t browserSerial_ = 0;
  int browserSel_ = 0;
  std::string browserNotice_;

  // Files.
  int filesRoot_ = 0;
  std::string filesNotice_;

  // Downloads.
  int downloadsSel_ = 0;
  std::string downloadsNotice_;

  // Updates.
  UpdateInfo updateInfo_;
  UpdateResult updateResult_;
  std::string updateNotice_;
  bool updateBusy_ = false;

  // Progress screen bookkeeping.
  double progressStart_ = 0;
  double progressLastDraw_ = 0;
  uint64_t progressLastBytes_ = 0;

  // Loop timing.
  double startTime_ = 0;
  double lastFrameTime_ = 0;
  double fpsSmoothed_ = 60;
  int frameCount_ = 0;
  int backdropSection_ = -1;
  bool bootUpdateChecked_ = false;
};

}  // namespace stf

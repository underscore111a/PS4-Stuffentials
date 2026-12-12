// PS4 Stuffentials - the nine sections.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "app.h"
#include "core/appinfo.h"
#include "core/http.h"
#include "core/log.h"
#include "core/util.h"

namespace stf {
namespace {

std::string titleCase(const std::string& in) {
  std::string out = in;
  bool cap = true;
  for (char& c : out) {
    if (c == '_' || c == '-' || c == ' ') {
      c = ' ';
      cap = true;
    } else if (cap) {
      if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
      cap = false;
    }
  }
  return out;
}

std::string greetingFor(int hour) {
  if (hour < 5) return "Good night";
  if (hour < 12) return "Good morning";
  if (hour < 18) return "Good afternoon";
  return "Good evening";
}

float htmlSizeFor(HtmlBlock::Kind kind) {
  switch (kind) {
    case HtmlBlock::Kind::Heading1: return 44.f;
    case HtmlBlock::Kind::Heading2: return 33.f;
    case HtmlBlock::Kind::Heading3: return 26.f;
    case HtmlBlock::Kind::Code: return 16.f;
    case HtmlBlock::Kind::Quote: return 20.f;
    default: return 19.f;
  }
}

FontFace fontForBlock(HtmlBlock::Kind kind) {
  switch (kind) {
    case HtmlBlock::Kind::Heading1:
    case HtmlBlock::Kind::Heading2:
    case HtmlBlock::Kind::Heading3: return FontFace::SemiBold;
    case HtmlBlock::Kind::Code: return FontFace::Regular;
    default: return FontFace::Regular;
  }
}

Color colorForBlock(HtmlBlock::Kind kind) {
  switch (kind) {
    case HtmlBlock::Kind::Heading1:
    case HtmlBlock::Kind::Heading2:
    case HtmlBlock::Kind::Heading3: return theme::kText;
    case HtmlBlock::Kind::Quote: return theme::kTextDim;
    case HtmlBlock::Kind::Code: return Color(0xBFD0E8);
    default: return Color(0xC6CEE0);
  }
}

Rect fitInside(const Bitmap& bmp, const Rect& box) {
  if (bmp.empty()) return box;
  float scale = std::min(box.w / (float)bmp.width, box.h / (float)bmp.height);
  float w = bmp.width * scale, h = bmp.height * scale;
  return Rect(box.cx() - w * 0.5f, box.cy() - h * 0.5f, w, h);
}

void actionButton(Painter& p, Canvas& c, const Rect& r, Icon icon, const std::string& label, bool focus,
                  bool primary, Color accent) {
  Color fill = primary ? (focus ? lighten(accent, 0.10f) : accent) : (focus ? rgba(0xFFFFFF, 0.10f) : rgba(0xFFFFFF, 0.045f));
  c.fillRoundRect(r, 12.f, fill);
  float luma = 0.299f * fill.r + 0.587f * fill.g + 0.114f * fill.b;
  Color onPrimary = luma > 165.f ? rgb(0x0B0F18) : theme::kTextOnAccent;
  if (focus) c.strokeRoundRect(r, 12.f, withAlpha(primary ? onPrimary : accent, 0.85f), 2.f);
  Color fg = primary ? onPrimary : (focus ? theme::kText : theme::kTextDim);
  float iconW = label.empty() ? 0.f : 28.f;
  if (icon != Icon::None) {
    p.icon(icon, Rect(r.x + (label.empty() ? (r.w - 24.f) * 0.5f : 18.f), r.y + (r.h - 22.f) * 0.5f, 22.f, 22.f),
           fg, 2.f);
  }
  if (!label.empty()) {
    p.text(Rect(r.x + 18.f + iconW, r.y, r.w - 36.f - iconW, r.h), FontFace::Medium, 15.f, label, fg);
  }
}

}  // namespace

// ------------------------------------------------------------------ Home

void App::screenHome(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Home);
  float y = r.y - scroll_[Section::Home];
  int hour = clock_.valid ? clock_.hour : 12;

  // Hero.
  Rect hero(r.x, y, r.w, 250.f);
  c.shadow(hero, 22.f, 28.f, rgba(0x000000, 0.35f), 12.f);
  c.fillRoundRectV(hero, 22.f, Gradient{mix(theme::kPanel, theme::kAccentDeep, 0.30f), theme::kPanel});
  c.glow(Rect(hero.right() - 520.f, hero.y - 160.f, 620.f, 520.f), 260.f, 0.f, rgba(0x5B76FF, 0.18f));
  c.strokeRoundRect(hero, 22.f, rgba(0xFFFFFF, 0.08f), 1.f);

  p.text(Rect(hero.x + 44.f, hero.y + 26.f, 620.f, 24.f), FontFace::SemiBold, 14.f,
         toUpper(greetingFor(hour)) + (sys_.consoleName.empty() ? "" : "  \xC2\xB7  " + sys_.consoleName),
         rgba(0xFFFFFF, 0.55f));
  std::string tagline = kAppTagline;
  std::vector<std::string> tagLines = p.text().wrap(FontFace::DisplayBold, 42.f, tagline, 1020.f);
  float ty = hero.y + 56.f;
  for (size_t i = 0; i < tagLines.size() && i < 2; i++) {
    p.draw(FontFace::DisplayBold, 42.f, hero.x + 44.f, ty + 38.f, tagLines[i], theme::kText);
    ty += 46.f;
  }
  p.text(Rect(hero.x + 44.f, ty + 6.f, 920.f, 26.f), FontFace::Regular, 16.f,
         "Media, files, downloads, the web and system information. One homebrew app.", theme::kTextDim);

  // Hero actions.
  float by = hero.bottom() - 64.f;
  Rect primary(hero.x + 44.f, by, 256.f, 48.f);
  int o = addWidget(primary, [this]() {
    const std::string& last = settings_.get().lastMediaPath;
    if (!last.empty() && fileExists(last)) {
      switchSection(Section::Media);
      playMediaPath(last);
    } else {
      switchSection(Section::Files);
      std::string err;
      files_.navigate(mediaDir(), &err);
    }
  });
  actionButton(p, c, primary, Icon::Play, settings_.get().lastMediaPath.empty() ? "Open media" : "Resume media",
               focused(1, o), true, accent);
  Rect secondary(primary.right() + 16.f, by, 220.f, 48.f);
  o = addWidget(secondary, [this]() { switchSection(Section::Browser); });
  actionButton(p, c, secondary, Icon::Globe, "Open browser", focused(1, o), false, accent);

  // Right-hand dial: today's clock, large.
  Rect dial(hero.right() - 242.f, hero.y + 44.f, 198.f, 160.f);
  c.fillRoundRect(dial, 26.f, rgba(0x000000, 0.22f));
  c.strokeRoundRect(dial, 26.f, rgba(0xFFFFFF, 0.06f), 1.f);
  std::string hm = clock_.valid ? formatClock(clock_.hour, clock_.minute, settings_.get().clock24h) : "--:--";
  p.text(Rect(dial.x, dial.y + 38.f, dial.w, 60.f), FontFace::DisplayBold, 52.f, hm, theme::kText,
         TextAlign::Center);
  p.text(Rect(dial.x, dial.y + 104.f, dial.w, 26.f), FontFace::Regular, 14.f,
         clock_.valid ? formatDateShort(clock_.year, clock_.month, clock_.day) : "", theme::kTextFaint,
         TextAlign::Center);

  y += 250.f + 20.f;

  // Quick actions.
  struct Quick {
    Icon icon;
    const char* title;
    const char* subtitle;
    Section target;
  };
  static const Quick quick[] = {
      {Icon::Globe, "Browser", "HTTPS reader & tabs", Section::Browser},
      {Icon::Play, "Media", "Audio, MJPEG & stills", Section::Media},
      {Icon::Folder, "Files", "Storage & USB", Section::Files},
      {Icon::Download, "Downloads", "Queue and history", Section::Downloads},
  };
  float cardW = (r.w - 3.f * 20.f) / 4.f;
  for (int i = 0; i < 4; i++) {
    Rect card(r.x + i * (cardW + 20.f), y, cardW, 138.f);
    int order = addWidget(card, [this, i]() { switchSection(quick[i].target); });
    bool f = focused(1, order);
    bool h = hovered(card);
    c.fillRoundRect(card, 18.f, f ? rgba(0xFFFFFF, 0.075f) : (h ? rgba(0xFFFFFF, 0.05f) : rgba(0xFFFFFF, 0.032f)));
    c.strokeRoundRect(card, 18.f, f ? withAlpha(accent, 0.8f) : rgba(0xFFFFFF, 0.06f), f ? 2.f : 1.f);
    Color qa = theme::sectionAccent((int)quick[i].target);
    c.fillCircle(card.x + 54.f, card.y + 50.f, 25.f, rgba(0xFFFFFF, 0.05f));
    p.icon(quick[i].icon, Rect(card.x + 41.f, card.y + 37.f, 26.f, 26.f), qa, 2.f);
    p.text(Rect(card.x + 24.f, card.y + 86.f, card.w - 40.f, 24.f), FontFace::SemiBold, 18.f, quick[i].title,
           theme::kText);
    p.text(Rect(card.x + 24.f, card.y + 110.f, card.w - 40.f, 20.f), FontFace::Regular, 13.f, quick[i].subtitle,
           theme::kTextFaint);
  }
  y += 138.f + 22.f;

  // Status cards.
  float statusW = (r.w - 2.f * 20.f) / 3.f;
  // Network.
  Rect netCard(r.x, y, statusW, 232.f);
  p.panel(netCard, rgba(0xFFFFFF, 0.032f), rgba(0xFFFFFF, 0.06f), 18.f);
  p.text(Rect(netCard.x + 24.f, netCard.y + 18.f, netCard.w - 48.f, 22.f), FontFace::SemiBold, 12.f, "NETWORK",
         theme::kTextFaint);
  c.fillCircle(netCard.x + 30.f, netCard.y + 74.f, 8.f, net_.connected ? theme::kSuccess : theme::kTextFaint);
  p.text(Rect(netCard.x + 48.f, netCard.y + 58.f, netCard.w - 70.f, 34.f), FontFace::SemiBold, 22.f,
         net_.connected ? (net_.connectionType.empty() ? "Online" : net_.connectionType) : "Offline",
         net_.connected ? theme::kText : theme::kTextDim);
  p.text(Rect(netCard.x + 24.f, netCard.y + 102.f, netCard.w - 48.f, 24.f), FontFace::Regular, 15.f,
         net_.ip.empty() ? "No address" : net_.ip, theme::kTextDim);
  if (!net_.ssid.empty()) {
    p.text(Rect(netCard.x + 24.f, netCard.y + 130.f, netCard.w - 48.f, 22.f), FontFace::Regular, 14.f,
           "Wi-Fi: " + net_.ssid, theme::kTextFaint);
  }
  if (net_.signalPercent >= 0) {
    p.text(Rect(netCard.x + 24.f, netCard.y + 158.f, netCard.w - 48.f, 22.f), FontFace::Regular, 14.f,
           "Signal " + std::to_string(net_.signalPercent) + "%", theme::kTextFaint);
  }
  Rect netBtn(netCard.x + 24.f, netCard.bottom() - 56.f, netCard.w - 48.f, 38.f);
  int no = addWidget(netBtn, [this]() { switchSection(Section::Network); });
  actionButton(p, c, netBtn, Icon::ArrowRight, "Network details", focused(1, no), false, theme::kInfo);

  // Storage.
  Rect storeCard(r.x + statusW + 20.f, y, statusW, 232.f);
  p.panel(storeCard, rgba(0xFFFFFF, 0.032f), rgba(0xFFFFFF, 0.06f), 18.f);
  p.text(Rect(storeCard.x + 24.f, storeCard.y + 18.f, storeCard.w - 48.f, 22.f), FontFace::SemiBold, 12.f,
         "STORAGE", theme::kTextFaint);
  std::string freeText = sys_.storageFree > 0 ? formatBytes(sys_.storageFree) : "Unknown";
  p.text(Rect(storeCard.x + 24.f, storeCard.y + 56.f, storeCard.w - 48.f, 38.f), FontFace::SemiBold, 24.f,
         freeText + " free", theme::kText);
  float frac = 0.f;
  if (sys_.storageTotal > 0 && sys_.storageFree > 0)
    frac = (float)(sys_.storageTotal - sys_.storageFree) / (float)sys_.storageTotal;
  p.progress(Rect(storeCard.x + 24.f, storeCard.y + 108.f, storeCard.w - 48.f, 10.f), frac,
             rgba(0xFFFFFF, 0.08f), theme::sectionAccent(3), 5.f, false);
  p.text(Rect(storeCard.x + 24.f, storeCard.y + 130.f, storeCard.w - 48.f, 22.f), FontFace::Regular, 14.f,
         sys_.storageTotal > 0 ? formatBytes(sys_.storageTotal) + " total" : "Capacity unavailable",
         theme::kTextFaint);
  p.textEllipsized(Rect(storeCard.x + 24.f, storeCard.y + 158.f, storeCard.w - 48.f, 22.f), FontFace::Regular,
                   13.f, sys_.storagePath, theme::kTextFaint);
  Rect fileBtn(storeCard.x + 24.f, storeCard.bottom() - 56.f, storeCard.w - 48.f, 38.f);
  int fo = addWidget(fileBtn, [this]() { switchSection(Section::Files); });
  actionButton(p, c, fileBtn, Icon::Folder, "Manage files", focused(1, fo), false, theme::sectionAccent(3));

  // Updates / music.
  Rect upCard(r.x + 2.f * (statusW + 20.f), y, statusW, 232.f);
  p.panel(upCard, rgba(0xFFFFFF, 0.032f), rgba(0xFFFFFF, 0.06f), 18.f);
  p.text(Rect(upCard.x + 24.f, upCard.y + 18.f, upCard.w - 48.f, 22.f), FontFace::SemiBold, 12.f, "UPDATES",
         theme::kTextFaint);
  p.icon(updateInfo_.available ? Icon::CloudDownload : Icon::Shield,
         Rect(upCard.x + 24.f, upCard.y + 56.f, 30.f, 30.f),
         updateInfo_.available ? theme::kInfo : theme::kSuccess, 2.f);
  std::string upTitle = updateInfo_.available ? ("Version " + updateInfo_.latestVersion + " ready")
                                              : "Up to date";
  if (!updateInfo_.checked) upTitle = "Not checked yet";
  p.text(Rect(upCard.x + 66.f, upCard.y + 54.f, upCard.w - 90.f, 32.f), FontFace::SemiBold, 20.f, upTitle,
         theme::kText);
  p.text(Rect(upCard.x + 24.f, upCard.y + 100.f, upCard.w - 48.f, 22.f), FontFace::Regular, 14.f,
         std::string("Installed ") + kAppVersion, theme::kTextFaint);
  std::string bgmLine = !audio_.backgroundAvailable()
                            ? "Background track unavailable"
                            : (settings_.get().bgmEnabled ? "Lo-fi background music on" : "Lo-fi background music off");
  p.textEllipsized(Rect(upCard.x + 24.f, upCard.y + 128.f, upCard.w - 48.f, 22.f), FontFace::Regular, 13.f,
                   bgmLine, theme::kTextFaint);
  Rect upBtn(upCard.x + 24.f, upCard.bottom() - 56.f, (upCard.w - 60.f) * 0.5f, 38.f);
  int uo = addWidget(upBtn, [this]() { switchSection(Section::Updates); });
  actionButton(p, c, upBtn, Icon::Refresh, "Updates", focused(1, uo), false, theme::kInfo);
  Rect bgmBtn(upBtn.right() + 12.f, upBtn.y, upBtn.w, 38.f);
  int bo = addWidget(bgmBtn, [this]() { toggleBackgroundMusic(); });
  actionButton(p, c, bgmBtn, settings_.get().bgmEnabled ? Icon::VolumeMute : Icon::Music,
               settings_.get().bgmEnabled ? "Music off" : "Music on", focused(1, bo), false,
               theme::sectionAccent(2));
  (void)r;
}

// ------------------------------------------------------------------ Browser

void App::screenBrowser(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Browser);
  // Tabs bar.
  float tabY = r.y;
  float tx = r.x;
  auto tabs = browser_.tabSummaries();
  for (size_t i = 0; i < tabs.size(); i++) {
    float tw = std::min(210.f, (r.w - 100.f) / (float)std::max<size_t>(1, tabs.size()));
    Rect tb(tx, tabY, tw, 34.f);
    int to = addWidget(tb, [this, i]() {
      browser_.switchTab((int)i);
      browserAddress_ = browser_.url();
      scroll_[Section::Browser] = 0;
    });
    bool f = focused(1, to);
    c.fillRoundRect(tb, 9.f, tabs[i].active ? withAlpha(accent, 0.18f) : (f ? rgba(0xFFFFFF, 0.08f) : rgba(0xFFFFFF, 0.035f)));
    if (f) c.strokeRoundRect(tb, 9.f, withAlpha(accent, 0.8f), 1.5f);
    p.textEllipsized(tb.inset(10.f, 0.f), tabs[i].active ? FontFace::SemiBold : FontFace::Regular, 13.f,
                     tabs[i].title, tabs[i].active ? theme::kText : theme::kTextDim);
    tx += tw + 8.f;
  }
  Rect addTab(tx, tabY, 38.f, 34.f);
  int ato = addWidget(addTab, [this]() {
    browser_.newTab();
    browserAddress_ = browser_.url();
    scroll_[Section::Browser] = 0;
  });
  c.fillRoundRect(addTab, 9.f, focused(1, ato) ? rgba(0xFFFFFF, 0.12f) : rgba(0xFFFFFF, 0.045f));
  if (focused(1, ato)) c.strokeRoundRect(addTab, 9.f, withAlpha(accent, 0.8f), 1.5f);
  p.icon(Icon::Plus, Rect(addTab.cx() - 8.f, addTab.cy() - 8.f, 16.f, 16.f), theme::kTextDim, 2.f);

  float top = r.y + 44.f;

  // Toolbar.
  float x = r.x;
  auto toolButton = [&](Icon icon, const std::string& tip, bool enabled, Action action) {
    Rect b(x, top, 52.f, 52.f);
    int o = addWidget(b, action);
    bool f = focused(1, o);
    c.fillRoundRect(b, 12.f, f ? rgba(0xFFFFFF, 0.12f) : rgba(0xFFFFFF, 0.045f));
    if (f) c.strokeRoundRect(b, 12.f, withAlpha(accent, 0.8f), 2.f);
    p.icon(icon, Rect(b.x + 14.f, b.y + 14.f, 24.f, 24.f), enabled ? (f ? theme::kText : theme::kTextDim) : theme::kTextFaint, 2.f);
    x += 60.f;
    (void)tip;
    return b;
  };
  toolButton(Icon::ChevronLeft, "Back", browser_.canGoBack(), [this]() { browserBack(); });
  toolButton(Icon::ChevronRight, "Forward", browser_.canGoForward(), [this]() { browserForward(); });
  toolButton(Icon::Refresh, "Reload", true, [this]() { browserReload(); });

  float rightW = 196.f;
  Rect address(x, top, r.right() - x - rightW - 12.f, 52.f);
  int ao = addWidget(address, [this]() {
    openKeyboard("Address or search", browserAddress_, "example.com",
                 [this](const std::string& v) { browserNavigate(v); });
  });
  bool af = focused(1, ao);
  c.fillRoundRect(address, 12.f, theme::kPanel);
  c.strokeRoundRect(address, 12.f, af ? withAlpha(accent, 0.9f) : theme::kBorder, af ? 2.f : 1.f);
  p.icon(Icon::Lock, Rect(address.x + 14.f, address.y + 15.f, 20.f, 20.f), theme::kTextFaint, 2.f);
  std::string shownUrl = browserAddress_;
  p.textEllipsized(Rect(address.x + 44.f, address.y, address.w - 60.f, address.h), FontFace::Regular, 17.f,
                   shownUrl.empty() ? "Enter an address" : shownUrl, theme::kText);

  Rect go(address.right() + 12.f, top, 84.f, 52.f);
  int goO = addWidget(go, [this]() {
    openKeyboard("Address or search", browserAddress_, "example.com",
                 [this](const std::string& v) { browserNavigate(v); });
  });
  actionButton(p, c, go, Icon::Globe, "Go", focused(1, goO), true, accent);

  Rect star(go.right() + 10.f, top, 52.f, 52.f);
  int so = addWidget(star, [this]() {
    if (browser_.url().empty()) return;
    Bookmark b;
    b.title = browser_.title().empty() ? browser_.url() : browser_.title();
    b.url = browser_.url();
    auto& list = settings_.get().bookmarks;
    for (const Bookmark& e : list) {
      if (e.url == b.url) {
        toast("Already bookmarked", theme::kTextDim);
        return;
      }
    }
    list.push_back(b);
    saveSettings();
    toast("Bookmark added", theme::kSuccess);
  });
  c.fillRoundRect(star, 12.f, focused(1, so) ? rgba(0xFFFFFF, 0.12f) : rgba(0xFFFFFF, 0.045f));
  p.icon(Icon::Star, Rect(star.x + 14.f, star.y + 14.f, 24.f, 24.f),
         focused(1, so) ? theme::kWarning : theme::kTextDim, 2.f);

  Rect ext(star.right() + 10.f, top, 52.f, 52.f);
  int eo = addWidget(ext, [this]() {
    std::string err;
    if (platform::launchApp(kOrbisWebTitleId, &err)) toast("Launching OrbisWeb", theme::kInfo);
    else showInfo("OrbisWeb not available", err);
  });
  c.fillRoundRect(ext, 12.f, focused(1, eo) ? rgba(0xFFFFFF, 0.12f) : rgba(0xFFFFFF, 0.045f));
  p.icon(Icon::External, Rect(ext.x + 14.f, ext.y + 14.f, 24.f, 24.f),
         focused(1, eo) ? theme::kText : theme::kTextDim, 2.f);

  // Status line.
  std::string subLeft = browser_.title().empty() ? "Stuffentials reader" : browser_.title();
  if (!browser_.findQuery().empty()) subLeft += "  \xC2\xB7  Find: \"" + browser_.findQuery() + "\"";
  p.text(Rect(r.x, top + 60.f, 760.f, 22.f), FontFace::Regular, 14.f, subLeft, theme::kTextDim);
  std::string status = browser_.statusText();
  if (browser_.statusCode() > 0) status += "  \xC2\xB7  " + urlHostOf(browser_.url());
  status += "  \xC2\xB7  " + std::to_string((int)std::lround(browser_.zoom() * 100.f)) + "%";
  p.text(Rect(r.right() - 520.f, top + 60.f, 520.f, 22.f), FontFace::Regular, 13.f, status, theme::kTextFaint,
         TextAlign::Right);

  // Page panel.
  Rect panel(r.x, top + 90.f, r.w, r.bottom() - (top + 90.f));
  p.panel(panel, rgba(0xFFFFFF, 0.025f), rgba(0xFFFFFF, 0.06f), 18.f);
  Rect body = panel.inset(30.f, 26.f);
  c.pushClip(body, 8.f);

  float width = body.w;
  if (browser_.layoutWidth() != width || browserSerial_ != browser_.serial()) {
    browser_.layout(p.text(), width);
    browserSerial_ = browser_.serial();
  }
  float maxScroll = std::max(0.f, browser_.contentHeight() - body.h + 20.f);
  if (scroll_[Section::Browser] > maxScroll) scroll_[Section::Browser] = maxScroll;
  float offset = scroll_[Section::Browser];

  const auto& lines = browser_.lines();
  const auto& blocks = browser_.blocks();
  for (const LayoutLine& line : lines) {
    float ly = body.y + line.y - offset;
    if (ly + line.height < body.y - 20.f || ly > body.bottom() + 20.f) {
      // Still register link widgets so keyboard focus can scroll to them.
      for (const PlacedRun& run : line.runs) {
        if (run.url.empty()) continue;
        addWidget(Rect(body.x + run.x, ly, run.w, line.height), [this, url = run.url]() {
          browserNavigate(url);
        });
      }
      continue;
    }
    HtmlBlock::Kind kind = HtmlBlock::Kind::Paragraph;
    if (line.blockIndex >= 0 && line.blockIndex < (int)blocks.size()) kind = blocks[(size_t)line.blockIndex].kind;
    if (kind == HtmlBlock::Kind::Code) {
      c.fillRoundRect(Rect(body.x - 8.f, ly, body.w + 16.f, line.height), 6.f, rgba(0xFFFFFF, 0.03f));
    }
    if (kind == HtmlBlock::Kind::Quote) {
      c.fillRoundRect(Rect(body.x - 14.f, ly, 3.f, line.height), 2.f, withAlpha(accent, 0.5f));
    }
    for (const PlacedRun& run : line.runs) {
      float rx = body.x + run.x;
      float sz = htmlSizeFor(kind) * browser_.zoom();
      Rect runRect(rx, ly, run.w, line.height);
      bool isLink = !run.url.empty();
      bool isMatch = !browser_.findQuery().empty() && containsNoCase(run.text, browser_.findQuery());
      if (isMatch) {
        c.fillRoundRect(runRect.inset(-2.f, 0.f), 4.f, rgba(0xFFB84D, 0.25f));
      }
      if (isLink) {
        int o = addWidget(runRect, [this, url = run.url]() { browserNavigate(url); });
        bool f = focused(1, o);
        bool h = hovered(runRect);
        if (f || h) {
          c.fillRoundRect(runRect.inset(-4.f, -2.f), 5.f, rgba(0x5B76FF, f ? 0.22f : 0.12f));
          if (f) c.strokeRoundRect(runRect.inset(-4.f, -2.f), 5.f, withAlpha(accent, 0.8f), 1.5f);
        }
        p.draw(fontForBlock(kind), sz, rx, ly + line.height * 0.72f, run.text,
               f ? lighten(accent, 0.25f) : theme::kInfo);
        float uw = p.width(fontForBlock(kind), sz, run.text);
        c.fillRect(Rect(rx, ly + line.height * 0.82f, uw, 1.f), withAlpha(theme::kInfo, 0.5f));
      } else {
        p.draw(fontForBlock(kind), sz, rx, ly + line.height * 0.72f, run.text,
               isMatch ? theme::kWarning : colorForBlock(kind));
      }
    }
    if (kind == HtmlBlock::Kind::Rule) {
      c.fillRect(Rect(body.x, ly + line.height * 0.5f, body.w, 1.f), rgba(0xFFFFFF, 0.12f));
    }
  }

  if (browser_.blocks().empty() && !browser_.error().empty()) {
    p.icon(Icon::Alert, Rect(body.x + 20.f, body.y + 40.f, 36.f, 36.f), theme::kDanger, 2.f);
    p.text(Rect(body.x + 70.f, body.y + 40.f, body.w - 100.f, 36.f), FontFace::SemiBold, 22.f,
           "Cannot load page", theme::kText);
    p.text(Rect(body.x + 70.f, body.y + 86.f, body.w - 100.f, 60.f), FontFace::Regular, 16.f,
           browser_.error(), theme::kTextDim);
  }

  c.popClip();
  p.scrollbar(Rect(panel.right() - 14.f, body.y, 5.f, body.h), offset,
              body.h / std::max(body.h, browser_.contentHeight()), rgba(0xFFFFFF, 0.2f));
  if (!browserNotice_.empty()) {
    p.text(Rect(r.x, panel.bottom() - 26.f, r.w - 20.f, 20.f), FontFace::Regular, 13.f, browserNotice_,
           theme::kDanger, TextAlign::Right);
  }
}

// ------------------------------------------------------------------ Media

void App::screenMedia(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Media);

  if (mediaPlayer_ >= 0 && mediaPlayer_ < (int)mediaList_.size() + 1) {
    // Player view.
    std::string path = (mediaPlayer_ < (int)mediaList_.size()) ? mediaList_[(size_t)mediaPlayer_] : std::string();
    bool videoMode = video_.isOpen();
    Rect back(r.x, r.y, 52.f, 44.f);
    int bo = addWidget(back, [this]() { mediaPlayer_ = -1; });
    c.fillRoundRect(back, 12.f, focused(1, bo) ? rgba(0xFFFFFF, 0.12f) : rgba(0xFFFFFF, 0.045f));
    p.icon(Icon::ChevronLeft, Rect(back.x + 14.f, back.y + 11.f, 22.f, 22.f),
           focused(1, bo) ? theme::kText : theme::kTextDim, 2.f);
    p.textEllipsized(Rect(back.right() + 16.f, r.y, r.w - 90.f, 44.f), FontFace::SemiBold, 21.f,
                     path::fileName(path), theme::kText);

    Rect stage(r.x, r.y + 58.f, r.w, r.h - 58.f - 112.f);
    if (videoMode) {
      c.fillRoundRect(stage, 18.f, rgb(0x05070A));
      Rect fitted = fitInside(video_.frame(), stage.inset(12.f));
      drawBitmap(c, video_.frame(), fitted, 8.f);
      std::string sub = video_.subtitleAt(video_.position());
      if (!sub.empty()) {
        for (const std::string& line : p.text().wrap(FontFace::Medium, 22.f, sub, fitted.w * 0.92f)) {
          float tw = p.width(FontFace::Medium, 22.f, line);
          Rect box(fitted.cx() - tw * 0.5f, fitted.bottom() - 56.f, tw, 32.f);
          c.fillRoundRect(box.inset(-10.f, -4.f), 6.f, rgba(0x000000, 0.6f));
          p.text(box, FontFace::Medium, 22.f, line, theme::kText, TextAlign::Center);
        }
      }
      p.text(Rect(stage.x + 20.f, stage.y + 12.f, 320.f, 22.f), FontFace::Regular, 12.f,
             std::to_string(video_.width()) + "x" + std::to_string(video_.height()) + "  MJPEG",
             rgba(0xFFFFFF, 0.35f));
    } else {
      // Music visualiser driven by the mixer's real peak level.
      c.fillRoundRect(stage, 18.f, theme::kPanelSoft);
      c.glow(Rect(stage.cx() - 340.f, stage.y - 130.f, 680.f, 520.f), 260.f, 0.f, rgba(0xB07CFF, 0.14f));
      float level = audio_.level();
      int bars = 56;
      float bw = (stage.w - 160.f) / (float)bars;
      float phase = (float)platform::nowSeconds();
      for (int i = 0; i < bars; i++) {
        float env = 0.35f + 0.65f * std::fabs(std::sin(i * 0.31f + phase * 1.7f));
        float h = 12.f + level * 150.f * env;
        Rect bar(stage.x + 80.f + i * bw, stage.cy() + 40.f - h, bw * 0.62f, h);
        c.fillRoundRect(bar, 3.f, withAlpha(mix(theme::kAccent2, theme::kAccent, (float)i / bars), 0.85f));
      }
      c.fillCircle(stage.cx(), stage.cy() - 40.f, 64.f, rgba(0xFFFFFF, 0.04f));
      c.strokeCircle(stage.cx(), stage.cy() - 40.f, 64.f, rgba(0xFFFFFF, 0.10f), 1.f);
      p.icon(Icon::Music, Rect(stage.cx() - 32.f, stage.cy() - 72.f, 64.f, 64.f), theme::kTextDim, 2.f);
      p.textEllipsized(Rect(stage.x + 60.f, stage.bottom() - 76.f, stage.w - 120.f, 30.f), FontFace::SemiBold,
                       20.f, path::fileName(path), theme::kText, TextAlign::Center);
      p.text(Rect(stage.x + 60.f, stage.bottom() - 44.f, stage.w - 120.f, 22.f), FontFace::Regular, 13.f,
             audio_.paused() ? "Paused" : (audio_.mediaEnded() ? "Finished" : "Playing"), theme::kTextFaint,
             TextAlign::Center);
    }

    // Controls.
    float cy = stage.bottom() + 18.f;
    double dur = videoMode ? video_.duration() : audio_.mediaDuration();
    double pos = videoMode ? video_.position() : audio_.mediaPosition();
    Rect seek(r.x, cy, r.w, 12.f);
    float frac = dur > 0 ? (float)(pos / dur) : 0.f;
    p.progress(seek, frac, rgba(0xFFFFFF, 0.08f), accent, 6.f, false);
    p.text(Rect(r.x, cy + 18.f, 300.f, 22.f), FontFace::Regular, 14.f, formatDuration(pos), theme::kTextDim);
    p.text(Rect(r.right() - 300.f, cy + 18.f, 300.f, 22.f), FontFace::Regular, 14.f, formatDuration(dur),
           theme::kTextFaint, TextAlign::Right);

    float buttonsY = cy + 50.f;
    float bw2 = 54.f, gap = 12.f;
    float totalW = bw2 * 8 + gap * 7;
    float bx = r.cx() - totalW * 0.5f;
    auto ctrl = [&](Icon icon, const std::string& tip, Action action, bool activeState = false) {
      Rect b(bx, buttonsY, bw2, 48.f);
      int o = addWidget(b, action);
      bool f = focused(1, o);
      c.fillRoundRect(b, 12.f, f ? accent : (activeState ? withAlpha(accent, 0.25f) : rgba(0xFFFFFF, 0.05f)));
      if (activeState && !f) c.strokeRoundRect(b, 12.f, withAlpha(accent, 0.65f), 1.5f);
      p.icon(icon, Rect(b.x + 15.f, b.y + 12.f, 24.f, 24.f),
             f ? theme::kTextOnAccent : (activeState ? accent : theme::kTextDim), 2.f);
      bx += bw2 + gap;
      (void)tip;
    };
    ctrl(Icon::ChevronLeft, "Previous track", [this]() { nextMediaTrack(-1); });
    ctrl(Icon::SkipBack, "Back 10s", [this, videoMode]() {
      if (videoMode) video_.seek(video_.position() - 10.0);
      else audio_.seekMedia(audio_.mediaPosition() - 10.0);
    });
    bool playing = videoMode ? !video_.paused() : audio_.mediaPlaying();
    ctrl(playing ? Icon::Pause : Icon::Play, "Play/pause", [this, videoMode]() {
      if (videoMode) video_.setPaused(!video_.paused());
      else audio_.togglePause();
    });
    ctrl(Icon::SkipNext, "Forward 10s", [this, videoMode]() {
      if (videoMode) video_.seek(video_.position() + 10.0);
      else audio_.seekMedia(audio_.mediaPosition() + 10.0);
    });
    ctrl(Icon::ChevronRight, "Next track", [this]() { nextMediaTrack(1); });
    ctrl(Icon::Stop, "Stop", [this]() {
      audio_.stopMedia();
      video_.close();
      videoFullscreen_ = false;
      mediaPlayer_ = -1;
    });
    ctrl(videoMode ? Icon::Fullscreen : Icon::Sparkle, videoMode ? "Fullscreen" : "Shuffle", [this, videoMode]() {
      if (videoMode) {
        videoFullscreen_ = !videoFullscreen_;
      } else {
        mediaShuffle_ = !mediaShuffle_;
        settings_.get().mediaShuffle = mediaShuffle_;
        saveSettings();
        toast(mediaShuffle_ ? "Shuffle on" : "Shuffle off", theme::kInfo);
      }
    }, videoMode ? videoFullscreen_ : mediaShuffle_);
    ctrl(Icon::Refresh, "Repeat", [this]() {
      mediaRepeat_ = (mediaRepeat_ + 1) % 3;
      settings_.get().mediaRepeat = mediaRepeat_;
      saveSettings();
      toast(mediaRepeat_ == 0 ? "Repeat off" : (mediaRepeat_ == 1 ? "Repeat all" : "Repeat one"), theme::kInfo);
    }, mediaRepeat_ > 0);

    if (!mediaNotice_.empty()) {
      p.text(Rect(r.x, buttonsY + 62.f, r.w, 24.f), FontFace::Regular, 14.f, mediaNotice_, theme::kDanger,
             TextAlign::Center);
    }
    return;
  }

  // Library.
  Rect toolbar(r.x, r.y, r.w, 52.f);
  float bx = toolbar.x;
  auto tool = [&](Icon icon, const std::string& label, Action action, bool primary) {
    Rect b(bx, toolbar.y, 168.f, 52.f);
    int o = addWidget(b, action);
    actionButton(p, c, b, icon, label, focused(1, o), primary, accent);
    bx += 180.f;
  };
  tool(Icon::Refresh, "Rescan", [this]() { rescanMedia(); toast("Media rescanned", theme::kSuccess); }, false);
  tool(Icon::Folder, "Open folder", [this]() {
    std::string err;
    if (!files_.navigate(mediaDir(), &err)) toast(err, theme::kDanger);
    else switchSection(Section::Files);
  }, false);
  tool(Icon::Music, settings_.get().bgmEnabled ? "Music off" : "Music on", [this]() { toggleBackgroundMusic(); },
       false);
  p.text(Rect(toolbar.right() - 700.f, toolbar.y, 700.f, 52.f), FontFace::Regular, 14.f, mediaDir(), theme::kTextFaint,
         TextAlign::Right);

  Rect list(r.x, r.y + 74.f, r.w, r.h - 74.f - 30.f);
  if (mediaList_.empty()) {
    p.panel(list, rgba(0xFFFFFF, 0.02f), rgba(0xFFFFFF, 0.05f), 18.f);
    p.icon(Icon::Music, Rect(list.cx() - 28.f, list.cy() - 112.f, 56.f, 56.f), theme::kTextFaint, 2.f);
    p.text(Rect(list.x + 80.f, list.cy() - 40.f, list.w - 160.f, 34.f), FontFace::SemiBold, 22.f,
           "Your media folder is empty", theme::kText, TextAlign::Center);
    std::string hint = mediaNotice_.empty() ? "Copy audio, MJPEG video or images here." : mediaNotice_;
    float hy = list.cy() + 4.f;
    for (const std::string& line : p.text().wrap(FontFace::Regular, 15.f, hint, list.w - 220.f)) {
      p.text(Rect(list.x + 110.f, hy, list.w - 220.f, 24.f), FontFace::Regular, 15.f, line, theme::kTextDim,
             TextAlign::Center);
      hy += 22.f;
    }
    p.text(Rect(list.x + 80.f, hy + 16.f, list.w - 160.f, 24.f), FontFace::Regular, 14.f,
           "Supported: MP3, OGG, WAV, FLAC, JPEG/PNG stills, MJPEG video, SRT subtitles.", theme::kTextFaint,
           TextAlign::Center);
    return;
  }

  float rowH = 62.f;
  for (size_t i = 0; i < mediaList_.size(); i++) {
    Rect row(list.x, list.y + (float)i * rowH - scroll_[Section::Media], list.w, rowH - 6.f);
    int o = addWidget(row, [this, i]() { openMediaIndex((int)i); });
    if (row.bottom() < list.y || row.y > list.bottom()) continue;
    bool f = focused(1, o);
    if (f) mediaSel_ = (int)i;
    if (f) c.fillRoundRect(row, 12.f, rgba(0xFFFFFF, 0.07f));
    else if (hovered(row)) c.fillRoundRect(row, 12.f, rgba(0xFFFFFF, 0.04f));
    MediaKind kind = mediaKindFor(mediaList_[i]);
    Icon icon = kind == MediaKind::Audio ? Icon::FileAudio
                : (kind == MediaKind::Image ? Icon::FileImage : Icon::FileVideo);
    p.icon(icon, Rect(row.x + 18.f, row.y + 12.f, 26.f, 26.f), theme::sectionAccent((int)Section::Media), 2.f);
    p.textEllipsized(Rect(row.x + 60.f, row.y + 4.f, row.w - 340.f, 26.f), FontFace::Medium, 17.f,
                     path::fileName(mediaList_[i]), theme::kText);
    p.textEllipsized(Rect(row.x + 60.f, row.y + 30.f, row.w - 340.f, 20.f), FontFace::Regular, 12.f,
                     path::fileName(path::parent(mediaList_[i])), theme::kTextFaint);
    p.text(Rect(row.right() - 270.f, row.y, 250.f, row.h), FontFace::Regular, 12.f, formatBytes(fileSize(mediaList_[i])),
           theme::kTextFaint, TextAlign::Right);
    if (f) c.strokeRoundRect(row, 12.f, withAlpha(accent, 0.7f), 1.5f);
  }
  if (!mediaNotice_.empty()) {
    p.text(Rect(r.x, r.bottom() - 24.f, r.w, 20.f), FontFace::Regular, 13.f, mediaNotice_, theme::kDanger,
           TextAlign::Right);
  }
}

// ------------------------------------------------------------------ Files

void App::screenFiles(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Files);
  Rect toolbar(r.x, r.y, r.w, 48.f);
  float bx = toolbar.x;
  auto tool = [&](Icon icon, const std::string& label, bool enabled, Action action) {
    Rect b(bx, toolbar.y, label.empty() ? 46.f : 132.f, 46.f);
    int o = addWidget(b, action);
    bool f = focused(1, o);
    c.fillRoundRect(b, 11.f, f ? rgba(0xFFFFFF, 0.12f) : rgba(0xFFFFFF, 0.045f));
    if (f) c.strokeRoundRect(b, 11.f, withAlpha(accent, 0.8f), 2.f);
    p.icon(icon, Rect(b.x + 12.f, b.y + 11.f, 22.f, 22.f),
           enabled ? (f ? theme::kText : theme::kTextDim) : theme::kTextFaint, 2.f);
    if (!label.empty()) {
      p.text(Rect(b.x + 42.f, b.y, b.w - 50.f, b.h), FontFace::Medium, 14.f, label,
             enabled ? (f ? theme::kText : theme::kTextDim) : theme::kTextFaint);
    }
    bx += b.w + 10.f;
    (void)enabled;
  };
  tool(Icon::ChevronLeft, "", files_.canGoBack(), [this]() { files_.goBack(); });
  tool(Icon::ArrowUp, "", true, [this]() { files_.goUp(); });
  tool(Icon::Refresh, "Refresh", true, [this]() { files_.refresh(); });
  tool(Icon::Plus, "New folder", true, [this]() {
    openKeyboard("New folder", "", "Folder name", [this](const std::string& name) {
      std::string err;
      if (!files_.makeFolder(name, &err)) toast(err, theme::kDanger);
      else toast("Folder created", theme::kSuccess);
    });
  });
  tool(Icon::Settings, std::string("Sort: ") + files_.sortLabel(), true, [this]() {
    files_.cycleSortMode();
    toast("Sorted by " + std::string(files_.sortLabel()), theme::kInfo);
  });
  tool(Icon::Search, files_.filter().empty() ? "Filter" : "Filtered", true, [this]() {
    openKeyboard("Filter files", files_.filter(), "leave blank to clear", [this](const std::string& q) {
      files_.setFilter(q);
    });
  });

  Rect pathBox(r.x, toolbar.bottom() + 12.f, r.w, 36.f);
  p.textEllipsized(pathBox, FontFace::Regular, 15.f, files_.path(), theme::kTextDim);

  // Roots.
  float rootY = pathBox.bottom() + 8.f;
  float rx = r.x;
  static const char* rootNames[] = {"App data", "Downloads", "Media", "Bundled assets"};
  for (size_t i = 0; i < files_.roots().size(); i++) {
    std::string label = i < 4 ? rootNames[i] : path::fileName(files_.roots()[i]);
    float w = 30.f + p.width(FontFace::Medium, 13.f, label);
    Rect chip(rx, rootY, w, 30.f);
    int o = addWidget(chip, [this, i]() {
      std::string err;
      if (!files_.navigate(files_.roots()[i], &err)) toast(err, theme::kDanger);
      filesRoot_ = (int)i;
    });
    bool f = focused(1, o);
    bool active = files_.path() == files_.roots()[i];
    c.fillRoundRect(chip, 9.f, active ? withAlpha(accent, 0.22f) : (f ? rgba(0xFFFFFF, 0.10f) : rgba(0xFFFFFF, 0.04f)));
    if (f) c.strokeRoundRect(chip, 9.f, withAlpha(accent, 0.7f), 1.5f);
    p.text(chip, FontFace::Medium, 13.f, label, active ? accent : (f ? theme::kText : theme::kTextDim),
           TextAlign::Center);
    rx += chip.w + 8.f;
  }

  Rect list(r.x, rootY + 42.f, r.w, r.h - (rootY + 42.f - r.y) - 30.f);
  p.panel(list, rgba(0xFFFFFF, 0.022f), rgba(0xFFFFFF, 0.055f), 16.f);
  float headerH = 30.f;
  p.text(Rect(list.x + 20.f, list.y + 4.f, 700.f, headerH), FontFace::SemiBold, 11.f, "NAME", theme::kTextFaint);
  p.text(Rect(list.x + list.w - 340.f, list.y + 4.f, 150.f, headerH), FontFace::SemiBold, 11.f, "SIZE",
         theme::kTextFaint, TextAlign::Right);
  p.text(Rect(list.x + list.w - 180.f, list.y + 4.f, 150.f, headerH), FontFace::SemiBold, 11.f, "MODIFIED",
         theme::kTextFaint, TextAlign::Right);

  float rowH = 50.f;
  float listTop = list.y + headerH;
  float viewH = list.h - headerH;
  (void)viewH;
  const auto& entries = files_.entries();
  for (size_t i = 0; i < entries.size(); i++) {
    const DirEntry& e = entries[i];
    Rect row(list.x + 8.f, listTop + (float)i * rowH - scroll_[Section::Files], list.w - 16.f, rowH - 4.f);
    int o = addWidget(row, [this, i]() {
      files_.cursor = (int)i;
      const DirEntry* sel = files_.selected();
      if (!sel) return;
      if (sel->isDir) {
        std::string err;
        if (!files_.navigate(path::join(files_.path(), sel->name), &err)) toast(err, theme::kDanger);
      } else {
        std::string full = path::join(files_.path(), sel->name);
        if (mediaKindFor(full) != MediaKind::None) {
          playMediaPath(full);
      } else {
          toast("No viewer for this file type", theme::kTextDim);
        }
      }
    });
    if (row.bottom() < listTop || row.y > list.bottom()) continue;
    bool f = focused(1, o);
    if (f) files_.cursor = (int)i;
    if (f) c.fillRoundRect(row, 10.f, rgba(0xFFFFFF, 0.07f));
    else if (hovered(row)) c.fillRoundRect(row, 10.f, rgba(0xFFFFFF, 0.035f));
    Icon icon = e.isDir ? Icon::Folder : fileIconFor(path::extension(e.name));
    p.icon(icon, Rect(row.x + 14.f, row.y + 11.f, 24.f, 24.f),
           e.isDir ? accent : theme::kTextDim, 2.f);
    p.textEllipsized(Rect(row.x + 52.f, row.y, row.w - 380.f, row.h), FontFace::Regular, 16.f, e.name,
                     theme::kText);
    p.text(Rect(row.right() - 320.f, row.y, 130.f, row.h), FontFace::Regular, 13.f,
           e.isDir ? "\xE2\x80\x94" : formatBytes(e.size), theme::kTextFaint, TextAlign::Right);
    std::string date = e.mtime > 0 ? formatRelativeTime(e.mtime) : "";
    p.text(Rect(row.right() - 180.f, row.y, 160.f, row.h), FontFace::Regular, 13.f, date, theme::kTextFaint,
           TextAlign::Right);
    if (f) c.strokeRoundRect(row, 10.f, withAlpha(accent, 0.7f), 1.5f);
  }
  if (entries.empty()) {
    p.text(Rect(list.x, list.cy() - 20.f, list.w, 40.f), FontFace::Regular, 16.f,
           dirExists(files_.path()) ? "This folder is empty" : "Folder unavailable", theme::kTextFaint,
           TextAlign::Center);
  }

  // Clamp scrolling to the list extent.
  float contentH = (float)entries.size() * rowH + headerH + 12.f;
  float maxScroll = std::max(0.f, contentH - list.h);
  if (scroll_[Section::Files] > maxScroll) scroll_[Section::Files] = maxScroll;

  p.text(Rect(r.x, r.bottom() - 22.f, r.w, 20.f), FontFace::Regular, 13.f, files_.statusLine(), theme::kTextFaint);
  if (!filesNotice_.empty()) {
    p.text(Rect(r.x, r.bottom() - 22.f, r.w, 20.f), FontFace::Regular, 13.f, filesNotice_, theme::kDanger,
           TextAlign::Right);
  }
}

// ------------------------------------------------------------------ Downloads

void App::screenDownloads(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Downloads);
  Rect toolbar(r.x, r.y, r.w, 50.f);
  float bx = toolbar.x;
  auto tool = [&](Icon icon, const std::string& label, Action action, bool primary) {
    Rect b(bx, toolbar.y, 176.f, 50.f);
    int o = addWidget(b, action);
    actionButton(p, c, b, icon, label, focused(1, o), primary, accent);
    bx += 188.f;
  };
  tool(Icon::Plus, "Add URL", [this]() {
    openKeyboard("Download from URL", "https://", "https://example.com/file.zip", [this](const std::string& url) {
      std::string err;
      if (!downloads_.add(trim(url), &err)) toast(err, theme::kDanger);
      else toast("Added to queue", theme::kSuccess);
    });
  }, true);
  tool(Icon::Download, "Start queue", [this]() {
    if (!downloads_.hasQueued()) {
      toast("Nothing queued", theme::kTextDim);
      return;
    }
    while (downloads_.hasQueued()) {
      std::string current;
      for (const DownloadJob& j : downloads_.jobs()) {
        if (j.state == JobState::Queued) {
          current = j.fileName;
          break;
        }
      }
      std::string err;
      bool ran = downloads_.runNext(
          [this, current](uint64_t got, uint64_t total) {
            return pumpProgress("Downloading", current, got, total);
          },
          &err);
      if (!ran) break;
    }
    bool anyFailed = false;
    for (const DownloadJob& j : downloads_.jobs()) {
      if (j.state == JobState::Failed) anyFailed = true;
    }
    toast(anyFailed ? "Queue finished with errors" : "Queue finished",
          anyFailed ? theme::kWarning : theme::kSuccess);
  }, false);
  tool(Icon::CheckCircle, "Clear finished", [this]() { downloads_.clearFinished(); }, false);
  tool(Icon::Folder, "Open folder", [this]() {
    std::string err;
    if (!files_.navigate(downloads_.directory(), &err)) toast(err, theme::kDanger);
    else switchSection(Section::Files);
  }, false);
  p.textEllipsized(Rect(toolbar.right() - 620.f, toolbar.y, 620.f, 50.f), FontFace::Regular, 13.f,
                   downloads_.directory(), theme::kTextFaint, TextAlign::Right);

  Rect list(r.x, r.y + 70.f, r.w, r.h - 70.f - 26.f);
  if (downloads_.jobs().empty()) {
    p.panel(list, rgba(0xFFFFFF, 0.02f), rgba(0xFFFFFF, 0.05f), 18.f);
    p.icon(Icon::CloudDownload, Rect(list.cx() - 28.f, list.cy() - 90.f, 56.f, 56.f), theme::kTextFaint, 2.f);
    p.text(Rect(list.x + 80.f, list.cy() - 20.f, list.w - 160.f, 34.f), FontFace::SemiBold, 22.f,
           "No downloads yet", theme::kText, TextAlign::Center);
    p.text(Rect(list.x + 80.f, list.cy() + 18.f, list.w - 160.f, 26.f), FontFace::Regular, 15.f,
           "Add an https:// URL. Files are written to the download folder with a .part suffix until complete.",
           theme::kTextDim, TextAlign::Center);
    return;
  }

  float rowH = 78.f;
  auto& jobs = downloads_.jobs();
  for (size_t i = 0; i < jobs.size(); i++) {
    DownloadJob& job = jobs[i];
    Rect row(list.x, list.y + (float)i * rowH - scroll_[Section::Downloads], list.w, rowH - 8.f);
    int o = addWidget(row, [this, i]() {
      downloadsSel_ = (int)i;
      const DownloadJob& sel = downloads_.jobs()[i];
      std::vector<std::pair<std::string, Action>> items;
      if (sel.state == JobState::Done) {
        if (mediaKindFor(sel.destPath) != MediaKind::None) {
          items.push_back({"Open in Media", [this, p = sel.destPath]() {
                             switchSection(Section::Media);
                             playMediaPath(p);
                           }});
        }
        items.push_back({"Show in Files", [this]() {
                           std::string err;
                           if (files_.navigate(downloads_.directory(), &err)) switchSection(Section::Files);
                           else toast(err, theme::kDanger);
                         }});
      } else {
        items.push_back({"Retry", [this, i]() {
                           downloads_.retryFailed((int)i);
                           toast("Requeued", theme::kInfo);
                         }});
      }
      items.push_back({"Remove from list", [this, i]() { downloads_.removeAt((int)i); }});
      openMenu("Download", std::move(items));
    });
    if (row.bottom() < list.y || row.y > list.bottom()) continue;
    bool f = focused(1, o);
    if (f) downloadsSel_ = (int)i;
    if (f) c.fillRoundRect(row, 12.f, rgba(0xFFFFFF, 0.06f));
    else if (hovered(row)) c.fillRoundRect(row, 12.f, rgba(0xFFFFFF, 0.03f));
    Icon icon = job.state == JobState::Done ? Icon::CheckCircle
                : job.state == JobState::Failed ? Icon::XCircle
                : job.state == JobState::Running ? Icon::Download
                : job.state == JobState::Cancelled ? Icon::Close : Icon::Clock;
    Color stateColor = job.state == JobState::Done ? theme::kSuccess
                       : job.state == JobState::Failed ? theme::kDanger
                       : job.state == JobState::Running ? accent
                       : theme::kTextFaint;
    p.icon(icon, Rect(row.x + 16.f, row.y + 16.f, 26.f, 26.f), stateColor, 2.f);
    p.textEllipsized(Rect(row.x + 56.f, row.y + 6.f, row.w - 380.f, 26.f), FontFace::Medium, 16.f, job.fileName,
                     theme::kText);
    std::string sub;
    if (job.state == JobState::Running)
      sub = formatBytes(job.received) + (job.total > 0 ? " / " + formatBytes(job.total) : "") +
            (job.speed > 0 ? "  \xC2\xB7  " + formatSpeed(job.speed) : "");
    else if (job.state == JobState::Done) sub = formatBytes(job.received) + " saved";
    else if (job.state == JobState::Failed) sub = job.error;
    else if (job.state == JobState::Cancelled) sub = "Cancelled";
    else sub = job.url;
    p.textEllipsized(Rect(row.x + 56.f, row.y + 34.f, row.w - 380.f, 22.f), FontFace::Regular, 12.f, sub,
                     job.state == JobState::Failed ? theme::kDanger : theme::kTextFaint);
    if (job.state == JobState::Running) {
      float frac = job.total > 0 ? (float)((double)job.received / (double)job.total) : 0.f;
      p.progress(Rect(row.x + 56.f, row.bottom() - 16.f, row.w - 420.f, 6.f), frac, rgba(0xFFFFFF, 0.08f),
                 accent, 3.f, false);
    }
    std::string stateText = job.state == JobState::Queued ? "QUEUED"
                            : job.state == JobState::Running ? "RUNNING"
                            : job.state == JobState::Done ? "DONE"
                            : job.state == JobState::Failed ? "FAILED" : "CANCELLED";
    p.text(Rect(row.right() - 160.f, row.y, 140.f, row.h), FontFace::SemiBold, 12.f, stateText, stateColor,
           TextAlign::Right);
    if (f) c.strokeRoundRect(row, 12.f, withAlpha(accent, 0.7f), 1.5f);
  }
  float contentH = (float)jobs.size() * rowH + 8.f;
  if (scroll_[Section::Downloads] > std::max(0.f, contentH - list.h))
    scroll_[Section::Downloads] = std::max(0.f, contentH - list.h);
  if (!downloadsNotice_.empty()) {
    p.text(Rect(r.x, r.bottom() - 20.f, r.w, 18.f), FontFace::Regular, 12.f, downloadsNotice_, theme::kTextFaint,
           TextAlign::Right);
  }
}

// ------------------------------------------------------------------ System

void App::screenSystem(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::System);
  float colW = (r.w - 24.f) * 0.5f;
  auto card = [&](float x, float y, float w, float h, const std::string& title, Icon icon) {
    Rect box(x, y, w, h);
    p.panel(box, rgba(0xFFFFFF, 0.028f), rgba(0xFFFFFF, 0.06f), 18.f);
    p.icon(icon, Rect(box.x + 20.f, box.y + 18.f, 22.f, 22.f), accent, 2.f);
    p.text(Rect(box.x + 52.f, box.y + 16.f, box.w - 72.f, 26.f), FontFace::SemiBold, 13.f, toUpper(title),
           theme::kTextFaint);
    return box;
  };
  auto row = [&](const Rect& box, float& y, const std::string& label, const std::string& value) {
    p.text(Rect(box.x + 24.f, y, 210.f, 24.f), FontFace::Regular, 14.f, label, theme::kTextFaint);
    p.textEllipsized(Rect(box.x + 230.f, y, box.w - 260.f, 24.f), FontFace::Medium, 14.f,
                     value.empty() ? "\xE2\x80\x94" : value, theme::kText);
    y += 30.f;
  };

  float y0 = r.y;
  Rect sysCard = card(r.x, y0, colW, 250.f, "Console", Icon::Cpu);
  float yy = sysCard.y + 56.f;
  row(sysCard, yy, "Name", sys_.consoleName);
  row(sysCard, yy, "Firmware", sys_.firmware);
  row(sysCard, yy, "CPU mode", sys_.cpuMode);
  row(sysCard, yy, "Uptime", formatDuration(sys_.appUptimeSec));
  row(sysCard, yy, "Build", std::string(buildStamp()) + "  " + buildConfigName());

  Rect videoCard = card(r.x + colW + 24.f, y0, colW, 250.f, "Video output", Icon::Fullscreen);
  yy = videoCard.y + 56.f;
  std::string videoText = platform::videoInfo();
  for (const std::string& line : p.text().wrap(FontFace::Regular, 14.f, videoText, videoCard.w - 56.f)) {
    p.draw(FontFace::Regular, 14.f, videoCard.x + 24.f, yy + 14.f, line, theme::kText);
    yy += 22.f;
  }

  Rect storeCard = card(r.x, y0 + 274.f, colW, 250.f, "Storage", Icon::Disk);
  yy = storeCard.y + 58.f;
  std::string freeText = sys_.storageFree > 0 ? formatBytes(sys_.storageFree) : "Unknown";
  p.text(Rect(storeCard.x + 24.f, yy, storeCard.w - 48.f, 36.f), FontFace::SemiBold, 26.f, freeText + " free",
         theme::kText);
  yy += 46.f;
  float frac = 0.f;
  if (sys_.storageTotal > 0 && sys_.storageFree > 0)
    frac = (float)(sys_.storageTotal - sys_.storageFree) / (float)sys_.storageTotal;
  p.progress(Rect(storeCard.x + 24.f, yy, storeCard.w - 48.f, 10.f), frac, rgba(0xFFFFFF, 0.08f), accent, 5.f,
             false);
  yy += 24.f;
  row(storeCard, yy, "Total", sys_.storageTotal > 0 ? formatBytes(sys_.storageTotal) : "Unavailable");
  row(storeCard, yy, "Data root", sys_.storagePath);
  row(storeCard, yy, "Log file", log::logPath());

  Rect appCard = card(r.x + colW + 24.f, y0 + 274.f, colW, 250.f, "Memory and app", Icon::Activity);
  yy = appCard.y + 56.f;
  row(appCard, yy, "Memory", sys_.memoryValid ? formatBytes(sys_.memoryTotal) : "Unavailable");
  row(appCard, yy, "Version", std::string(kAppVersion) + "  " + buildConfigName());
  row(appCard, yy, "Title ID", kTitleId);
  row(appCard, yy, "OrbisWeb", platform::appInstalled(kOrbisWebTitleId) ? "Installed" : "Not installed");
  row(appCard, yy, "Media folder", mediaDir());

  float by = y0 + 546.f;
  float bw = (r.w - 3.f * 16.f) / 4.f;
  struct Btn { Icon icon; const char* label; Action action; };
  std::vector<Btn> buttons;
  buttons.push_back({Icon::Refresh, "Refresh", [this]() { refreshDisks(); toast("System info refreshed", theme::kSuccess); }});
  buttons.push_back({Icon::Wrench, "Export diagnostics", [this]() { exportDiagnostics(); }});
  buttons.push_back({Icon::Shield, "Self test", [this]() { runSelfTest(); }});
  buttons.push_back({Icon::Info, "Licences", [this]() {
                       showInfo("Licences and sources",
                                "Stuffentials is GPL-2.0-or-later.\n\n"
                                "Inter fonts: SIL Open Font License 1.1.\n"
                                "miniaudio: public domain or MIT-0.\n"
                                "stb_truetype, stb_image, stb_image_write: public domain or MIT.\n"
                                "SDL2: zlib licence.\n\n"
                                "The browser is original code. It can hand off to an installed OrbisWeb "
                                "(GPL-2.0-or-later); no OrbisWeb code is bundled. Full records live in "
                                "docs/SOURCES_AND_LICENSES.md and licenses/ in the repository.\n\n"
                                "Repository:\n" + std::string(kRepoUrl));
                     }});
  for (size_t i = 0; i < buttons.size(); i++) {
    Rect b(r.x + (float)i * (bw + 16.f), by, bw, 52.f);
    int o = addWidget(b, buttons[i].action);
    actionButton(p, c, b, buttons[i].icon, buttons[i].label, focused(1, o), i == 1, accent);
  }

  // Log tail.
  Rect logBox(r.x, by + 66.f, r.w, r.bottom() - (by + 66.f) - 4.f);
  p.panel(logBox, rgba(0x000000, 0.18f), rgba(0xFFFFFF, 0.05f), 14.f);
  p.text(Rect(logBox.x + 18.f, logBox.y + 8.f, 300.f, 20.f), FontFace::SemiBold, 11.f, "RECENT LOG",
         theme::kTextFaint);
  auto lines = log::recent(40);
  float ly = logBox.y + 32.f;
  for (size_t i = lines.size() > 0 ? lines.size() - std::min<size_t>(lines.size(), 9) : 0; i < lines.size(); i++) {
    p.textEllipsized(Rect(logBox.x + 18.f, ly, logBox.w - 36.f, 18.f), FontFace::Regular, 12.f, lines[i],
                     theme::kTextFaint);
    ly += 18.f;
  }
}

// ------------------------------------------------------------------ Network

void App::screenNetwork(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Network);
  Rect hero(r.x, r.y, r.w, 190.f);
  c.fillRoundRectV(hero, 20.f, Gradient{mix(theme::kPanel, theme::kSuccess, 0.10f), theme::kPanel});
  c.strokeRoundRect(hero, 20.f, rgba(0xFFFFFF, 0.07f), 1.f);
  c.fillCircle(hero.x + 74.f, hero.y + 78.f, 34.f, rgba(0xFFFFFF, 0.05f));
  c.fillCircle(hero.x + 74.f, hero.y + 78.f, 10.f, net_.connected ? theme::kSuccess : theme::kTextFaint);
  if (net_.connected) c.strokeCircle(hero.x + 74.f, hero.y + 78.f, 22.f, withAlpha(theme::kSuccess, 0.35f), 2.f);
  p.text(Rect(hero.x + 130.f, hero.y + 38.f, 560.f, 44.f), FontFace::DisplaySemiBold, 34.f,
         net_.connected ? (net_.connectionType.empty() ? "Connected" : net_.connectionType) : "Not connected",
         theme::kText);
  p.text(Rect(hero.x + 130.f, hero.y + 92.f, 660.f, 28.f), FontFace::Regular, 16.f,
         net_.connected ? (net_.ip.empty() ? "No IPv4 address reported" : net_.ip) : "The system reports no active connection",
         theme::kTextDim);
  if (net_.available) {
    p.text(Rect(hero.x + 130.f, hero.y + 124.f, 620.f, 22.f), FontFace::Regular, 13.f,
           "Network API reachable" + (net_.ssid.empty() ? std::string() : "  \xC2\xB7  Wi-Fi " + net_.ssid),
           theme::kTextFaint);
  } else {
    p.text(Rect(hero.x + 130.f, hero.y + 124.f, 620.f, 22.f), FontFace::Regular, 13.f,
           "Network API unavailable on this platform", theme::kTextFaint);
  }
  if (net_.signalPercent >= 0) {
    Rect sig(hero.right() - 260.f, hero.y + 56.f, 200.f, 12.f);
    p.progress(sig, net_.signalPercent / 100.f, rgba(0xFFFFFF, 0.08f), theme::kSuccess, 6.f, false);
    p.text(Rect(sig.x, sig.y + 18.f, sig.w, 20.f), FontFace::Regular, 13.f,
           "Signal " + std::to_string(net_.signalPercent) + "%", theme::kTextFaint, TextAlign::Right);
  }

  float y = hero.bottom() + 24.f;
  float colW = (r.w - 24.f) * 0.5f;
  auto card = [&](float x, float w, const std::string& title) {
    Rect box(x, y, w, 330.f);
    p.panel(box, rgba(0xFFFFFF, 0.028f), rgba(0xFFFFFF, 0.06f), 18.f);
    p.text(Rect(box.x + 24.f, box.y + 18.f, box.w - 48.f, 22.f), FontFace::SemiBold, 12.f, toUpper(title),
           theme::kTextFaint);
    return box;
  };
  auto field = [&](const Rect& box, float& yy, const std::string& label, const std::string& value) {
    p.text(Rect(box.x + 24.f, yy, 200.f, 24.f), FontFace::Regular, 14.f, label, theme::kTextFaint);
    p.textEllipsized(Rect(box.x + 220.f, yy, box.w - 250.f, 24.f), FontFace::Medium, 14.f,
                     value.empty() ? "\xE2\x80\x94" : value, theme::kText);
    yy += 34.f;
  };
  Rect left = card(r.x, colW, "Addressing");
  float yy = left.y + 56.f;
  field(left, yy, "IPv4 address", net_.ip);
  field(left, yy, "Subnet mask", net_.netmask);
  field(left, yy, "Default gateway", net_.gateway);
  field(left, yy, "MTU", net_.mtu > 0 ? std::to_string(net_.mtu) : "");
  field(left, yy, "MAC address", net_.mac);
  field(left, yy, "SSID", net_.ssid);
  field(left, yy, "Connection", net_.connectionType);

  Rect right = card(r.x + colW + 24.f, colW, "DNS");
  yy = right.y + 56.f;
  field(right, yy, "Primary DNS", net_.dns1);
  field(right, yy, "Secondary DNS", net_.dns2);
  p.text(Rect(right.x + 24.f, yy + 16.f, right.w - 48.f, 60.f), FontFace::Regular, 13.f,
         "All requests use HTTPS with certificate verification. Plain HTTP is upgraded or refused.", theme::kTextFaint);

  float by = y + 354.f;
  struct Btn { Icon icon; const char* label; Action action; bool primary; };
  std::vector<Btn> buttons;
  buttons.push_back({Icon::Refresh, "Refresh", [this]() { refreshNetwork(); toast("Network refreshed", theme::kSuccess); }, false});
  buttons.push_back({Icon::Globe, "Test HTTPS", [this]() {
                       if (!pumpProgress("Testing HTTPS", "api.github.com", 0, 0)) return;
                       HttpResponse resp;
                       bool ok = httpGet("https://api.github.com/rate_limit", {"User-Agent: Stuffentials"}, resp);
                       if (ok && resp.status == 200) toast("HTTPS reachable (HTTP 200)", theme::kSuccess);
                       else toast(resp.error.empty() ? "HTTP " + std::to_string(resp.status) : resp.error,
                                  theme::kDanger);
                     }, true});
  buttons.push_back({Icon::Activity, "Test DNS", [this]() {
                       std::string ip, err;
                       if (platform::resolveHost("api.github.com", ip, &err))
                         toast("DNS OK: api.github.com -> " + ip, theme::kSuccess);
                       else
                         toast(err.empty() ? "DNS lookup failed" : err, theme::kDanger);
                     }, false});
  buttons.push_back({Icon::Download, "Test download", [this]() {
                       if (!pumpProgress("Testing download", "api.github.com/zen", 0, 0)) return;
                       HttpResponse resp;
                       double t0 = platform::nowSeconds();
                       bool ok = httpGet("https://api.github.com/zen", {"User-Agent: Stuffentials"}, resp);
                       double dt = std::max(0.001, platform::nowSeconds() - t0);
                       if (ok && resp.status == 200)
                         toast("Download OK (" + std::to_string(resp.body.size()) + " B in " +
                                   toString(dt * 1000.0, 0) + " ms)",
                               theme::kSuccess);
                       else
                         toast(resp.error.empty() ? "HTTP " + std::to_string(resp.status) : resp.error, theme::kDanger);
                     }, false});
  buttons.push_back({Icon::File, "Export report", [this]() { exportDiagnostics(); }, false});
  float bw = (r.w - (float)(buttons.size() - 1) * 14.f) / (float)buttons.size();
  for (size_t i = 0; i < buttons.size(); i++) {
    Rect b(r.x + (float)i * (bw + 14.f), by, bw, 50.f);
    int o = addWidget(b, buttons[i].action);
    actionButton(p, c, b, buttons[i].icon, buttons[i].label, focused(1, o), buttons[i].primary, accent);
  }
}

// ------------------------------------------------------------------ Updates

void App::screenUpdates(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Updates);
  Rect hero(r.x, r.y, r.w, 196.f);
  c.fillRoundRectV(hero, 20.f, Gradient{mix(theme::kPanel, theme::kInfo, 0.10f), theme::kPanel});
  c.strokeRoundRect(hero, 20.f, rgba(0xFFFFFF, 0.07f), 1.f);
  p.icon(Icon::Shield, Rect(hero.x + 34.f, hero.y + 34.f, 40.f, 40.f), accent, 2.f);
  p.text(Rect(hero.x + 90.f, hero.y + 28.f, 700.f, 46.f), FontFace::DisplaySemiBold, 34.f,
         std::string("Stuffentials ") + kAppVersion, theme::kText);
  p.text(Rect(hero.x + 90.f, hero.y + 78.f, 760.f, 26.f), FontFace::Regular, 15.f,
         "Installed build. Updates are fetched from GitHub and verified by size and SHA-256.", theme::kTextDim);
  std::string status;
  Color statusColor = theme::kTextDim;
  if (updateInfo_.error.size()) {
    status = updateInfo_.error;
    statusColor = theme::kDanger;
  } else if (!updateInfo_.checked) {
    status = "Not checked yet";
  } else if (updateInfo_.available) {
    status = "Version " + updateInfo_.latestVersion + " is available";
    statusColor = theme::kInfo;
  } else {
    status = "You are up to date";
    statusColor = theme::kSuccess;
  }
  p.textEllipsized(Rect(hero.x + 90.f, hero.y + 112.f, hero.w - 420.f, 28.f), FontFace::SemiBold, 17.f, status,
                   statusColor);
  if (!updateInfo_.publishedAt.empty()) {
    p.text(Rect(hero.x + 90.f, hero.y + 144.f, 600.f, 22.f), FontFace::Regular, 12.f,
           "Published " + updateInfo_.publishedAt.substr(0, 10), theme::kTextFaint);
  }
  Rect check(hero.right() - 224.f, hero.y + 44.f, 190.f, 50.f);
  int co = addWidget(check, [this]() {
    if (updateBusy_) return;
    updateBusy_ = true;
    pumpProgress("Checking for updates", "api.github.com", 0, 0);
    updateInfo_ = updates_.check();
    updateBusy_ = false;
    toast(updateInfo_.available ? "Update available" : (updateInfo_.error.empty() ? "Up to date" : updateInfo_.error),
          updateInfo_.available ? theme::kInfo : (updateInfo_.error.empty() ? theme::kSuccess : theme::kDanger));
  });
  actionButton(p, c, check, Icon::Refresh, "Check now", focused(1, co), true, accent);

  float y = hero.bottom() + 24.f;
  float colW = (r.w - 24.f) * 0.5f;
  Rect notes(r.x, y, colW, 300.f);
  p.panel(notes, rgba(0xFFFFFF, 0.025f), rgba(0xFFFFFF, 0.06f), 18.f);
  p.text(Rect(notes.x + 24.f, notes.y + 18.f, notes.w - 48.f, 24.f), FontFace::SemiBold, 12.f, "RELEASE NOTES",
         theme::kTextFaint);
  std::string noteText = updateInfo_.notes.empty() ? "Notes appear after a successful check." : updateInfo_.notes;
  canvas_.pushClip(Rect(notes.x + 24.f, notes.y + 54.f, notes.w - 48.f, notes.h - 74.f));
  float ny = notes.y + 58.f;
  for (const std::string& para : split(noteText, '\n')) {
    if (para.empty()) {
      ny += 8.f;
      continue;
    }
    for (const std::string& line : p.text().wrap(FontFace::Regular, 14.f, para, notes.w - 48.f)) {
      p.draw(FontFace::Regular, 14.f, notes.x + 24.f, ny + 13.f, line, theme::kTextDim);
      ny += 21.f;
    }
    if (ny > notes.bottom() - 30.f) break;
  }
  canvas_.popClip();

  Rect asset(r.x + colW + 24.f, y, colW, 300.f);
  p.panel(asset, rgba(0xFFFFFF, 0.025f), rgba(0xFFFFFF, 0.06f), 18.f);
  p.text(Rect(asset.x + 24.f, asset.y + 18.f, asset.w - 48.f, 24.f), FontFace::SemiBold, 12.f, "PACKAGE",
         theme::kTextFaint);
  float ay = asset.y + 58.f;
  auto info = [&](const std::string& label, const std::string& value) {
    p.text(Rect(asset.x + 24.f, ay, 180.f, 24.f), FontFace::Regular, 14.f, label, theme::kTextFaint);
    p.textEllipsized(Rect(asset.x + 190.f, ay, asset.w - 214.f, 24.f), FontFace::Medium, 14.f,
                     value.empty() ? "\xE2\x80\x94" : value, theme::kText);
    ay += 30.f;
  };
  info("Latest", updateInfo_.latestVersion);
  info("Tag", updateInfo_.tag);
  info("Asset", updateInfo_.assetName);
  info("Size", updateInfo_.assetSize > 0 ? formatBytes(updateInfo_.assetSize) : "");
  info("SHA-256", updateInfo_.sha256.empty() ? "" : updateInfo_.sha256.substr(0, 24) + "...");
  info("Manifest", updateInfo_.manifestName);

  float by = y + 324.f;
  float bw = (r.w - 3.f * 16.f) / 4.f;
  struct Btn { Icon icon; const char* label; Action action; bool primary; };
  std::vector<Btn> buttons;
  buttons.push_back({Icon::CloudDownload, "Download & verify",
                     [this]() {
                       if (!updateInfo_.available) {
                         toast("No update available", theme::kTextDim);
                         return;
                       }
                       updateResult_ = updates_.download(
                           updateInfo_,
                           [this](uint64_t got, uint64_t total) {
                             return pumpProgress("Downloading update", updateInfo_.assetName, got, total);
                           });
                       if (updateResult_.ok) {
                         toast("Package verified", theme::kSuccess);
                         showInfo("Update verified", updateInstallNote(updateInfo_, updateResult_));
                       } else {
                         toast(updateResult_.error, theme::kDanger);
                       }
                     },
                     true});
  buttons.push_back({Icon::External, "Release page",
                     [this]() {
                       browserNavigate(updateInfo_.releasePageUrl.empty() ? std::string(kRepoUrl) + "/releases"
                                                                          : updateInfo_.releasePageUrl);
                     },
                     false});
  buttons.push_back({Icon::Info, "Install notes",
                     [this]() {
                       if (!updateResult_.ok) {
                         showInfo("Install notes",
                                  "Updates are downloaded to " + updates_.updateDirectory() +
                                      " and never installed silently.\n\nRun a check, download the package, then "
                                      "install it with your usual package installer. Settings and user data stay "
                                      "in /data/Stuffentials.");
                       } else {
                         showInfo("Install notes", updateInstallNote(updateInfo_, updateResult_));
                       }
                     },
                     false});
  buttons.push_back({Icon::Shield, "Licence", [this]() {
                       showInfo("Update security",
                                "Checks performed before a package is accepted:\n"
                                "\xE2\x80\xA2 response comes from the GitHub API over verified HTTPS\n"
                                "\xE2\x80\xA2 manifest app id is stuffentials\n"
                                "\xE2\x80\xA2 manifest repo matches underscore111a/PS4-Stuffentials\n"
                                "\xE2\x80\xA2 version and tag agree and are newer than the installed build\n"
                                "\xE2\x80\xA2 asset is a plain .pkg name present in the release\n"
                                "\xE2\x80\xA2 declared size matches GitHub\n"
                                "\xE2\x80\xA2 downloaded size and SHA-256 match the manifest\n\n"
                                "No token is embedded and nothing is installed automatically.");
                     },
                     false});
  for (size_t i = 0; i < buttons.size(); i++) {
    Rect b(r.x + (float)i * (bw + 16.f), by, bw, 52.f);
    int o = addWidget(b, buttons[i].action);
    actionButton(p, c, b, buttons[i].icon, buttons[i].label, focused(1, o), buttons[i].primary, accent);
  }
  p.text(Rect(r.x, r.bottom() - 24.f, r.w, 20.f), FontFace::Regular, 13.f,
         "Update directory: " + updates_.updateDirectory(), theme::kTextFaint);
}

// ------------------------------------------------------------------ Settings

void App::screenSettings(Painter& p, const Rect& r) {
  Canvas& c = p.canvas();
  Color accent = theme::sectionAccent((int)Section::Settings);
  Settings& s = settings_.get();

  struct RowSpec {
    const char* label;
    const char* hint;
    int kind;  // 0 toggle, 1 slider, 2 choice, 3 action
  };
  static const RowSpec rows[] = {
      {"24-hour clock", "Show time as 13:45 instead of 1:45 PM", 0},
      {"Reduce motion", "Less animation and glow", 0},
      {"Show FPS", "Frame counter in the header", 0},
      {"Background music", "Lo-fi loop while you use the app", 0},
      {"Background volume", "Volume for the background loop", 1},
      {"Duck during playback", "Lower the loop while media is playing", 0},
      {"Media volume", "Volume for music and video audio", 1},
      {"Check updates on start", "Query GitHub once after launch", 0},
      {"Start section", "Where the app opens", 2},
      {"Search engine", "Default search provider for the browser", 2},
      {"Reset settings", "Restore every setting to its default", 3},
      {"Self test", "Check files, fonts, audio and network", 3},
      {"Licences and sources", "Bundled libraries and their licences", 3},
      {"About Stuffentials", "Version, title ID and project links", 3},
  };
  constexpr int kRowCount = (int)(sizeof(rows) / sizeof(rows[0]));

  Rect list(r.x, r.y, r.w, r.h - 8.f);
  p.panel(list, rgba(0xFFFFFF, 0.02f), rgba(0xFFFFFF, 0.055f), 18.f);
  float rowH = 60.f;
  for (int i = 0; i < kRowCount; i++) {
    const RowSpec& spec = rows[i];
    Rect row(list.x + 10.f, list.y + 10.f + (float)i * rowH - scroll_[Section::Settings], list.w - 20.f, rowH - 6.f);
    int o = addWidget(row, [this, i, &s]() {
      switch (i) {
        case 0:
          s.clock24h = !s.clock24h;
          saveSettings();
          break;
        case 1:
          s.reduceMotion = !s.reduceMotion;
          saveSettings();
          break;
        case 2:
          s.showFps = !s.showFps;
          saveSettings();
          break;
        case 3:
          s.bgmEnabled = !s.bgmEnabled;
          audio_.setBackgroundEnabled(s.bgmEnabled);
          saveSettings();
          break;
        case 5:
          s.duckWhilePlaying = !s.duckWhilePlaying;
          audio_.setDuckWhilePlaying(s.duckWhilePlaying);
          saveSettings();
          break;
        case 7:
          s.updateCheckOnStart = !s.updateCheckOnStart;
          saveSettings();
          break;
        case 10:
          askConfirm("Reset settings", "Restore every setting to its default? Bookmarks, history and downloaded "
                                       "files are not removed.",
                     "Reset", [this]() {
                       settings_.resetToDefaults();
                       Settings& ns = settings_.get();
                       ns.downloadDir = platform::downloadsDir();
                       ns.mediaDir = path::join(platform::dataDir(), "Media");
                       downloads_.setDirectory(ns.downloadDir);
                       audio_.setBackgroundVolume(ns.bgmVolume);
                       audio_.setMediaVolume(ns.mediaVolume);
                       audio_.setDuckWhilePlaying(ns.duckWhilePlaying);
                       audio_.setBackgroundEnabled(ns.bgmEnabled);
                       browser_.setSearchEngine(ns.searchEngine);
                       saveSettings();
                       toast("Settings reset", theme::kSuccess);
                     });
          break;
        case 11: runSelfTest(); break;
        case 12: case 13:
          showInfo(i == 12 ? "Licences and sources" : "About Stuffentials",
                   i == 12
                       ? "Stuffentials: GPL-2.0-or-later.\n\nInter fonts: SIL OFL 1.1.\nminiaudio: public domain "
                         "or MIT-0.\nstb libraries: public domain or MIT.\nSDL2: zlib licence.\n\nOrbisWeb is "
                         "an optional, separately installed browser. No OrbisWeb code is included. Full records: "
                         "docs/SOURCES_AND_LICENSES.md and licenses/ in the repository."
                       : std::string(kAppName) + " " + kAppVersion + "\n" + buildStamp() + "  " + buildConfigName() +
                             "\nTitle ID " + kTitleId + "\n\n" + kRepoUrl);
          break;
        default: break;
      }
    });
    if (row.bottom() < list.y || row.y > list.bottom()) continue;
    bool f = focused(1, o);
    if (f) c.fillRoundRect(row, 12.f, rgba(0xFFFFFF, 0.06f));
    else if (hovered(row)) c.fillRoundRect(row, 12.f, rgba(0xFFFFFF, 0.03f));
    if (f) c.fillRoundRect(Rect(row.x, row.y + 12.f, 3.f, row.h - 24.f), 1.5f, accent);
    p.text(Rect(row.x + 24.f, row.y + 4.f, row.w - 400.f, 28.f), FontFace::Medium, 17.f, spec.label, theme::kText);
    p.textEllipsized(Rect(row.x + 24.f, row.y + 30.f, row.w - 400.f, 20.f), FontFace::Regular, 12.f, spec.hint,
                     theme::kTextFaint);

    if (spec.kind == 0) {
      bool value = &spec == &rows[0] ? s.clock24h
                   : &spec == &rows[1] ? s.reduceMotion
                   : &spec == &rows[2] ? s.showFps
                   : &spec == &rows[3] ? s.bgmEnabled
                   : &spec == &rows[5] ? s.duckWhilePlaying
                                       : s.updateCheckOnStart;
      p.toggle(Rect(row.right() - 96.f, row.cy() - 15.f, 58.f, 30.f), value, accent);
    } else if (spec.kind == 1) {
      float value = &spec == &rows[4] ? s.bgmVolume : s.mediaVolume;
      p.slider(Rect(row.right() - 300.f, row.cy() - 4.f, 220.f, 8.f), value, accent, f);
      p.text(Rect(row.right() - 70.f, row.y, 60.f, row.h), FontFace::Regular, 14.f,
             std::to_string((int)std::lround(value * 100.f)) + "%", theme::kTextDim, TextAlign::Right);
    } else if (spec.kind == 2) {
      std::string choiceLabel = (i == 8)
                                    ? titleCase(s.startSection.empty() ? "home" : s.startSection)
                                    : titleCase(s.searchEngine.empty() ? "duckduckgo" : s.searchEngine);
      p.text(Rect(row.right() - 260.f, row.y, 210.f, row.h), FontFace::Medium, 15.f,
             choiceLabel, f ? accent : theme::kTextDim,
             TextAlign::Right);
      p.icon(Icon::ChevronLeft, Rect(row.right() - 292.f, row.cy() - 9.f, 18.f, 18.f), theme::kTextFaint, 2.f);
      p.icon(Icon::ChevronRight, Rect(row.right() - 34.f, row.cy() - 9.f, 18.f, 18.f), theme::kTextFaint, 2.f);
    } else {
      p.icon(Icon::ChevronRight, Rect(row.right() - 40.f, row.cy() - 10.f, 20.f, 20.f), theme::kTextFaint, 2.f);
    }
  }
  float contentH = (float)kRowCount * rowH + 20.f;
  if (scroll_[Section::Settings] > std::max(0.f, contentH - list.h))
    scroll_[Section::Settings] = std::max(0.f, contentH - list.h);
  if (focusOrder_[1] >= kRowCount) focusOrder_[1] = kRowCount - 1;
  p.text(Rect(r.x, r.bottom() - 20.f, r.w, 18.f), FontFace::Regular, 12.f,
         "Settings are stored in " + settings_.path(), theme::kTextFaint);
}

// ------------------------------------------------------------------ self test / diagnostics

void App::runSelfTest() {
  std::string report;
  auto add = [&](bool ok, const std::string& label, const std::string& detail) {
    report += std::string(ok ? "[ OK ]  " : "[FAIL]  ") + label + (detail.empty() ? "" : "  \xE2\x80\x94  " + detail) + "\n";
  };
  std::string root = platform::dataDir();
  std::string probe = path::join(root, ".write-test");
  bool wrote = writeFile(probe, "stuffentials");
  bool readBack = false;
  std::string data;
  if (wrote) readBack = readFile(probe, data) && data == "stuffentials";
  removeFile(probe);
  add(wrote && readBack, "Data folder is writable", root);

  std::string dprobe = path::join(platform::downloadsDir(), ".write-test");
  bool dwrote = writeFile(dprobe, "x");
  removeFile(dprobe);
  add(dwrote, "Download folder is writable", platform::downloadsDir());

  add(text_.ready(), "Fonts loaded", path::join(platform::assetsDir(), "fonts"));
  add(fileExists(path::join(path::join(platform::assetsDir(), "music"), "chilllofir-loop.ogg")) ||
          audio_.backgroundAvailable(),
      "Background track available", audio_.backgroundPath());

  add(sys_.storageFree > 0, "Storage free space readable",
      sys_.storageFree > 0 ? formatBytes(sys_.storageFree) : "unavailable");
  add(net_.available, "Network API reachable", net_.connected ? net_.ip : "not connected");
  add(settings_.save(), "Settings can be saved", settings_.path());
  add(fileExists(path::join(platform::updatesDir(), ".")) || dirExists(platform::updatesDir()),
      "Update folder exists", platform::updatesDir());
  bool orbis = platform::appInstalled(kOrbisWebTitleId);
  report += std::string("[INFO]  OrbisWeb handoff: ") + (orbis ? "installed" : "not installed") + "\n";
  report += "[INFO]  Media folder: " + mediaDir() + "\n";
  report += "[INFO]  Update folder: " + updates_.updateDirectory() + "\n";
  report += "[INFO]  Log file: " + log::logPath() + "\n";
  showInfo("Self test", report);
}

void App::exportDiagnostics() {
  std::string body;
  body += std::string(kAppName) + " " + kAppVersion + " diagnostics\n";
  body += "Build: " + std::string(buildStamp()) + " " + buildConfigName() + "\n";
  body += "Title ID: " + std::string(kTitleId) + "\n\n";
  body += "Console: " + (sys_.consoleName.empty() ? "unknown" : sys_.consoleName) + "\n";
  body += "Firmware: " + (sys_.firmware.empty() ? "unknown" : sys_.firmware) + "\n";
  body += "CPU mode: " + (sys_.cpuMode.empty() ? "unknown" : sys_.cpuMode) + "\n";
  body += "Uptime: " + formatDuration(sys_.appUptimeSec) + "\n";
  body += "Storage free: " + (sys_.storageFree ? formatBytes(sys_.storageFree) : "unavailable") + "\n";
  body += "Video: " + platform::videoInfo() + "\n\n";
  body += "Network: " + std::string(net_.connected ? "connected" : "not connected") + "\n";
  body += "Type: " + net_.connectionType + "\nIP: " + net_.ip + "\nMask: " + net_.netmask +
          "\nGateway: " + net_.gateway + "\nDNS1: " + net_.dns1 + "\nDNS2: " + net_.dns2 + "\nSSID: " +
          net_.ssid + "\nMAC: " + net_.mac + "\nMTU: " + std::to_string(net_.mtu) + "\n\n";
  body += "Settings path: " + settings_.path() + "\n";
  body += "Downloads: " + downloads_.directory() + "\n";
  body += "Media: " + mediaDir() + "\n";
  body += "Updates: " + updates_.updateDirectory() + "\n\n";
  body += "Recent log:\n";
  for (const std::string& line : log::recent(120)) body += line + "\n";
  std::string name = "diagnostics-" + std::to_string(nowUnix()) + ".txt";
  std::string path = path::join(platform::dataDir(), name);
  if (writeFile(path, body)) toast("Saved " + name, theme::kSuccess);
  else toast("Cannot write diagnostics", theme::kDanger);
}

}  // namespace stf

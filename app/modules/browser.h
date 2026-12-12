// PS4 Stuffentials - built-in lightweight web reader.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <vector>

#include "core/settings.h"
#include "gfx/font.h"

namespace stf {

struct HtmlRun {
  std::string text;
  std::string url;  // non-empty when the run is a link
};

struct HtmlBlock {
  enum class Kind { Heading1, Heading2, Heading3, Paragraph, ListItem, Quote, Code, Rule, Spacer };
  Kind kind = Kind::Paragraph;
  std::vector<HtmlRun> runs;
  int indent = 0;
};

struct PlacedRun {
  std::string text;
  std::string url;
  float x = 0;
  float w = 0;
};

struct LayoutLine {
  std::vector<PlacedRun> runs;
  float x = 0;
  float y = 0;
  float height = 0;
  int blockIndex = 0;
  bool isLinkLine = false;
};

// Strips scripts/styles, decodes entities and produces readable blocks.
std::vector<HtmlBlock> parseHtml(const std::string& html, std::string* title);
std::string htmlToPlainText(const std::string& html);
std::string htmlDecodeEntities(const std::string& text);
std::string sanitizeUtf8(const std::string& text);

class Browser {
 public:
  struct TabSummary {
    std::string title;
    std::string url;
    bool active = false;
  };

  Browser();
  void setContext(std::vector<Bookmark> bookmarks, const std::vector<HistoryEntry>* history,
                  const std::string& homeUrl);
  void setSearchEngine(const std::string& engine) { searchEngine_ = engine; }
  const std::string& searchEngine() const { return searchEngine_; }

  // Multi-tab management (capped at 6 tabs to keep PS4 memory lean).
  int newTab(const std::string& url = "");
  bool switchTab(int index);
  bool closeTab(int index);
  int tabCount() const { return (int)tabs_.size(); }
  int activeTabIndex() const { return activeTab_; }
  std::vector<TabSummary> tabSummaries() const;

  void setZoom(float z);
  float zoom() const { return zoom_; }
  void setFindQuery(const std::string& q) { findQuery_ = q; }
  const std::string& findQuery() const { return findQuery_; }

  // Accepts full URLs, bare domains, or search terms.
  bool navigate(const std::string& input, std::string* error);
  bool reload(std::string* error);
  bool back();
  bool forward();
  bool canGoBack() const { return historyIndex_ > 0; }
  bool canGoForward() const { return historyIndex_ + 1 < (int)history_.size(); }

  void layout(const TextEngine& text, float width);
  const std::vector<LayoutLine>& lines() const { return lines_; }
  const std::vector<HtmlBlock>& blocks() const { return blocks_; }
  float contentHeight() const { return contentHeight_; }
  std::vector<const PlacedRun*> linkRuns() const;

  const std::string& url() const { return url_; }
  const std::string& title() const { return title_; }
  const std::string& error() const { return error_; }
  bool loading() const { return loading_; }
  int statusCode() const { return status_; }
  const std::string& statusText() const { return statusText_; }
  float layoutWidth() const { return layoutWidth_; }
  uint64_t serial() const { return serial_; }

 private:
  struct TabData {
    std::string url;
    std::string title;
    std::string error;
    std::string statusText;
    int status = 0;
    std::vector<std::string> history;
    int historyIndex = -1;
    std::vector<HtmlBlock> blocks;
    std::vector<LayoutLine> lines;
    float contentHeight = 0;
    float layoutWidth = -1;
    uint64_t serial = 0;
  };

  void saveActiveTab();
  void restoreActiveTab();
  bool loadResolved(const std::string& url, std::string* error);
  bool loadUrl(const std::string& url, std::string* error, bool addToHistory);
  bool loadInternal(const std::string& url);
  void commitHistory(const std::string& url, const std::string& title);

  std::vector<Bookmark> bookmarks_;
  const std::vector<HistoryEntry>* historyRef_ = nullptr;
  std::string homeUrl_ = "stuffentials://start";
  std::string searchEngine_ = "duckduckgo";
  float zoom_ = 1.0f;
  std::string findQuery_;

  std::vector<TabData> tabs_;
  int activeTab_ = 0;

  std::string url_;
  std::string title_;
  std::string error_;
  std::string statusText_;
  int status_ = 0;
  bool loading_ = false;

  std::vector<std::string> history_;
  int historyIndex_ = -1;

  std::vector<HtmlBlock> blocks_;
  std::vector<LayoutLine> lines_;
  float contentHeight_ = 0;
  float layoutWidth_ = -1;
  uint64_t serial_ = 0;
};

}  // namespace stf

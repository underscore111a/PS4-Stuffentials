// PS4 Stuffentials - built-in lightweight web reader.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "modules/browser.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#include "core/http.h"
#include "core/log.h"
#include "core/util.h"

namespace stf {

// ------------------------------------------------------------- HTML helpers

std::string sanitizeUtf8(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  size_t i = 0;
  while (i < text.size()) {
    unsigned char c = (unsigned char)text[i];
    size_t extra = 0;
    if (c < 0x80) extra = 0;
    else if ((c & 0xE0) == 0xC0) extra = 1;
    else if ((c & 0xF0) == 0xE0) extra = 2;
    else if ((c & 0xF8) == 0xF0) extra = 3;
    else { i++; continue; }
    if (i + extra >= text.size()) break;
    bool ok = true;
    for (size_t k = 1; k <= extra; k++) {
      if (((unsigned char)text[i + k] & 0xC0) != 0x80) ok = false;
    }
    if (!ok) { i++; continue; }
    out.append(text, i, extra + 1);
    i += extra + 1;
  }
  return out;
}

std::string htmlDecodeEntities(const std::string& text) {
  static const std::map<std::string, std::string> named = {
      {"amp", "&"},     {"lt", "<"},      {"gt", ">"},      {"quot", "\""},   {"apos", "'"},
      {"nbsp", " "},    {"mdash", "\xE2\x80\x94"}, {"ndash", "\xE2\x80\x93"}, {"hellip", "\xE2\x80\xA6"},
      {"copy", "\xC2\xA9"}, {"reg", "\xC2\xAE"}, {"trade", "\xE2\x84\xA2"}, {"laquo", "\xC2\xAB"},
      {"raquo", "\xC2\xBB"}, {"middot", "\xC2\xB7"}, {"bull", "\xE2\x80\xA2"}, {"deg", "\xC2\xB0"},
      {"times", "\xC3\x97"}, {"divide", "\xC3\xB7"}, {"euro", "\xE2\x82\xAC"}, {"pound", "\xC2\xA3"},
      {"yen", "\xC2\xA5"}, {"cent", "\xC2\xA2"}, {"sect", "\xC2\xA7"}, {"para", "\xC2\xB6"},
      {"ldquo", "\xE2\x80\x9C"}, {"rdquo", "\xE2\x80\x9D"}, {"lsquo", "\xE2\x80\x98"},
      {"rsquo", "\xE2\x80\x99"}, {"minus", "\xE2\x88\x92"}, {"plusmn", "\xC2\xB1"}};
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] != '&') {
      out.push_back(text[i]);
      continue;
    }
    size_t semi = text.find(';', i + 1);
    if (semi == std::string::npos || semi - i > 12) {
      out.push_back('&');
      continue;
    }
    std::string ent = text.substr(i + 1, semi - i - 1);
    bool handled = false;
    if (!ent.empty() && ent[0] == '#') {
      unsigned cp = 0;
      bool hex = ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X');
      const char* digits = ent.c_str() + (hex ? 2 : 1);
      char* end = nullptr;
      cp = (unsigned)std::strtoul(digits, &end, hex ? 16 : 10);
      if (end && *end == 0 && cp > 0 && cp < 0x110000) {
        std::string tmp;
        if (cp < 0x80) tmp.push_back((char)cp);
        else if (cp < 0x800) {
          tmp.push_back((char)(0xC0 | (cp >> 6)));
          tmp.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
          tmp.push_back((char)(0xE0 | (cp >> 12)));
          tmp.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
          tmp.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
          tmp.push_back((char)(0xF0 | (cp >> 18)));
          tmp.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
          tmp.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
          tmp.push_back((char)(0x80 | (cp & 0x3F)));
        }
        out += tmp;
        handled = true;
      }
    } else {
      auto it = named.find(toLower(ent));
      if (it != named.end()) {
        out += it->second;
        handled = true;
      }
    }
    if (handled) {
      i = semi;
    } else {
      out.push_back('&');
    }
  }
  return out;
}

namespace {

struct Attr {
  std::string name;
  std::string value;
};

std::vector<Attr> parseAttrs(const std::string& tag) {
  std::vector<Attr> out;
  size_t i = 0;
  // Skip tag name.
  while (i < tag.size() && !std::isspace((unsigned char)tag[i])) i++;
  while (i < tag.size()) {
    while (i < tag.size() && std::isspace((unsigned char)tag[i])) i++;
    if (i >= tag.size()) break;
    size_t nameStart = i;
    while (i < tag.size() && tag[i] != '=' && !std::isspace((unsigned char)tag[i]) && tag[i] != '/') i++;
    Attr a;
    a.name = toLower(tag.substr(nameStart, i - nameStart));
    while (i < tag.size() && std::isspace((unsigned char)tag[i])) i++;
    if (i < tag.size() && tag[i] == '=') {
      i++;
      while (i < tag.size() && std::isspace((unsigned char)tag[i])) i++;
      if (i < tag.size() && (tag[i] == '"' || tag[i] == '\'')) {
        char q = tag[i++];
        size_t start = i;
        while (i < tag.size() && tag[i] != q) i++;
        a.value = tag.substr(start, i - start);
        if (i < tag.size()) i++;
      } else {
        size_t start = i;
        while (i < tag.size() && !std::isspace((unsigned char)tag[i]) && tag[i] != '>') i++;
        a.value = tag.substr(start, i - start);
      }
    }
    if (!a.name.empty()) out.push_back(a);
  }
  return out;
}

std::string attrValue(const std::vector<Attr>& attrs, const std::string& name) {
  for (const Attr& a : attrs) {
    if (a.name == name) return htmlDecodeEntities(a.value);
  }
  return "";
}

}  // namespace

std::vector<HtmlBlock> parseHtml(const std::string& rawHtml, std::string* titleOut) {
  std::string html = sanitizeUtf8(rawHtml);
  std::vector<HtmlBlock> blocks;
  HtmlBlock current;
  bool hasContent = false;
  std::string currentLink;
  std::string title;
  bool inTitle = false;
  bool inScript = false;
  bool inStyle = false;
  bool inPre = false;
  bool pendingSpace = false;

  auto pushText = [&](const std::string& text) {
    if (text.empty()) return;
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) {
      if (!current.runs.empty()) pendingSpace = true;
      return;
    }
    std::string t = text;
    if (pendingSpace) {
      t = " " + t;
      pendingSpace = false;
    }
    if (!current.runs.empty() && current.runs.back().url == currentLink) {
      current.runs.back().text += t;
    } else {
      HtmlRun run;
      run.text = t;
      run.url = currentLink;
      current.runs.push_back(run);
    }
    hasContent = true;
  };

  auto flushBlock = [&]() {
    if (hasContent) {
      for (HtmlRun& r : current.runs) {
        r.text = trim(r.text);
        if (r.text.empty()) {
          r.text = " ";
          continue;
        }
        bool prevSpace = true;
        std::string cleaned;
        for (char c : r.text) {
          bool isSpace = c == ' ' || c == '\t' || c == '\r' || c == '\n';
          if (isSpace) {
            if (!prevSpace) cleaned.push_back(' ');
            prevSpace = true;
          } else {
            cleaned.push_back(c);
            prevSpace = false;
          }
        }
        r.text = trim(cleaned);
        if (r.text.empty()) r.text = " ";
      }
      while (!current.runs.empty() && trim(current.runs.back().text).empty()) current.runs.pop_back();
      if (!current.runs.empty()) blocks.push_back(current);
    }
    current = HtmlBlock();
    hasContent = false;
    pendingSpace = false;
  };

  auto startBlock = [&](HtmlBlock::Kind kind, int indent) {
    flushBlock();
    current.kind = kind;
    current.indent = indent;
  };

  size_t i = 0;
  while (i < html.size()) {
    if (html[i] == '<') {
      if (i + 3 < html.size() && html.compare(i, 4, "<!--") == 0) {
        size_t end = html.find("-->", i + 4);
        i = end == std::string::npos ? html.size() : end + 3;
        continue;
      }
      size_t close = html.find('>', i);
      if (close == std::string::npos) break;
      std::string tag = html.substr(i + 1, close - i - 1);
      i = close + 1;
      if (tag.empty()) continue;
      bool closing = tag[0] == '/';
      if (closing) tag = tag.substr(1);
      std::string name;
      for (char c : tag) {
        if (std::isspace((unsigned char)c) || c == '/') break;
        name.push_back((char)std::tolower((unsigned char)c));
      }
      std::vector<Attr> attrs = parseAttrs(tag);

      if (name == "script") { inScript = !closing; continue; }
      if (name == "style") { inStyle = !closing; continue; }
      if (inScript || inStyle) continue;

      if (name == "title") {
        inTitle = !closing;
        continue;
      }
      if (inTitle) continue;

      if (name == "a") {
        if (closing) {
          currentLink.clear();
        } else {
          currentLink = attrValue(attrs, "href");
        }
        continue;
      }
      if (name == "br") {
        if (hasContent) pushText(" ");
        continue;
      }
      if (name == "hr") {
        flushBlock();
        HtmlBlock rule;
        rule.kind = HtmlBlock::Kind::Rule;
        blocks.push_back(rule);
        continue;
      }
      if (name == "img") {
        std::string alt = attrValue(attrs, "alt");
        std::string src = attrValue(attrs, "src");
        if (!alt.empty()) pushText(" [" + alt + "] ");
        else if (!src.empty()) pushText(" [image] ");
        continue;
      }
      if (name == "li") {
        startBlock(HtmlBlock::Kind::ListItem, 1);
        pushText("\xE2\x80\xA2  ");
        continue;
      }
      if (name == "pre") {
        inPre = !closing;
        if (!closing) startBlock(HtmlBlock::Kind::Code, 0);
        else flushBlock();
        continue;
      }
      if (name == "blockquote") {
        if (!closing) startBlock(HtmlBlock::Kind::Quote, 1);
        else flushBlock();
        continue;
      }
      if (name == "h1" || name == "h2" || name == "h3" || name == "h4" || name == "h5" || name == "h6") {
        if (!closing) {
          HtmlBlock::Kind kind = HtmlBlock::Kind::Heading3;
          if (name == "h1") kind = HtmlBlock::Kind::Heading1;
          else if (name == "h2") kind = HtmlBlock::Kind::Heading2;
          startBlock(kind, 0);
        } else {
          flushBlock();
          HtmlBlock gap;
          gap.kind = HtmlBlock::Kind::Spacer;
          blocks.push_back(gap);
        }
        continue;
      }
      if (name == "p" || name == "div" || name == "section" || name == "article" || name == "header" ||
          name == "footer" || name == "main" || name == "tr" || name == "ul" || name == "ol" ||
          name == "table" || name == "figure" || name == "form") {
        if (closing || name == "tr") {
          flushBlock();
        } else {
          startBlock(HtmlBlock::Kind::Paragraph, 0);
        }
        if (name == "tr") {
          current.kind = HtmlBlock::Kind::Paragraph;
        }
        continue;
      }
      if (name == "td" || name == "th") {
        if (!closing) pushText("  \xC2\xB7  ");
        continue;
      }
      if (name == "dd" || name == "dt") {
        if (!closing) startBlock(HtmlBlock::Kind::Paragraph, 1);
        continue;
      }
      continue;
    }

    // Text content.
    size_t next = html.find('<', i);
    std::string text = html.substr(i, next == std::string::npos ? std::string::npos : next - i);
    i = next == std::string::npos ? html.size() : next;
    text = htmlDecodeEntities(text);
    if (inTitle) {
      title += text;
      continue;
    }
    if (inScript || inStyle) continue;
    if (inPre) {
      pushText(text);
      continue;
    }
    // Collapse whitespace.
    std::string collapsed;
    bool space = false;
    for (char c : text) {
      bool isSpace = c == ' ' || c == '\t' || c == '\r' || c == '\n';
      if (isSpace) {
        space = true;
      } else {
        if (space && !collapsed.empty()) collapsed.push_back(' ');
        space = false;
        collapsed.push_back(c);
      }
    }
    if (space && !collapsed.empty()) collapsed.push_back(' ');
    pushText(collapsed);
  }
  flushBlock();

  if (titleOut) {
    *titleOut = trim(htmlDecodeEntities(title));
    if (titleOut->size() > 300) *titleOut = titleOut->substr(0, 300);
  }
  return blocks;
}

std::string htmlToPlainText(const std::string& html) {
  std::string title;
  std::vector<HtmlBlock> blocks = parseHtml(html, &title);
  std::string out;
  for (const HtmlBlock& b : blocks) {
    for (const HtmlRun& r : b.runs) out += r.text;
    out += "\n";
  }
  return out;
}

// ------------------------------------------------------------------ Browser

Browser::Browser() {
  tabs_.emplace_back();
  activeTab_ = 0;
}

void Browser::saveActiveTab() {
  if (activeTab_ < 0 || activeTab_ >= (int)tabs_.size()) return;
  TabData& t = tabs_[(size_t)activeTab_];
  t.url = url_;
  t.title = title_;
  t.error = error_;
  t.statusText = statusText_;
  t.status = status_;
  t.history = history_;
  t.historyIndex = historyIndex_;
  t.blocks = blocks_;
  t.lines = lines_;
  t.contentHeight = contentHeight_;
  t.layoutWidth = layoutWidth_;
  t.serial = serial_;
}

void Browser::restoreActiveTab() {
  if (activeTab_ < 0 || activeTab_ >= (int)tabs_.size()) return;
  const TabData& t = tabs_[(size_t)activeTab_];
  url_ = t.url;
  title_ = t.title;
  error_ = t.error;
  statusText_ = t.statusText;
  status_ = t.status;
  history_ = t.history;
  historyIndex_ = t.historyIndex;
  blocks_ = t.blocks;
  lines_ = t.lines;
  contentHeight_ = t.contentHeight;
  layoutWidth_ = t.layoutWidth;
  serial_ = t.serial + 1;
}

int Browser::newTab(const std::string& url) {
  saveActiveTab();
  if ((int)tabs_.size() >= 6) {
    // Replace oldest inactive tab to cap memory use on PS4.
    int victim = (activeTab_ == 0) ? 1 : 0;
    tabs_.erase(tabs_.begin() + victim);
    if (activeTab_ > victim) activeTab_--;
  }
  tabs_.emplace_back();
  activeTab_ = (int)tabs_.size() - 1;
  restoreActiveTab();
  std::string err;
  navigate(url.empty() ? homeUrl_ : url, &err);
  saveActiveTab();
  return activeTab_;
}

bool Browser::switchTab(int index) {
  if (index < 0 || index >= (int)tabs_.size() || index == activeTab_) return false;
  saveActiveTab();
  activeTab_ = index;
  restoreActiveTab();
  return true;
}

bool Browser::closeTab(int index) {
  if (tabs_.size() <= 1 || index < 0 || index >= (int)tabs_.size()) return false;
  saveActiveTab();
  tabs_.erase(tabs_.begin() + index);
  if (activeTab_ >= (int)tabs_.size()) activeTab_ = (int)tabs_.size() - 1;
  else if (index < activeTab_) activeTab_--;
  restoreActiveTab();
  return true;
}

std::vector<Browser::TabSummary> Browser::tabSummaries() const {
  std::vector<TabSummary> out;
  for (size_t i = 0; i < tabs_.size(); i++) {
    TabSummary s;
    bool act = ((int)i == activeTab_);
    s.active = act;
    s.url = act ? url_ : tabs_[i].url;
    s.title = act ? title_ : tabs_[i].title;
    if (s.title.empty()) s.title = s.url.empty() ? "New tab" : urlHostOf(s.url);
    out.push_back(s);
  }
  return out;
}

void Browser::setZoom(float z) {
  if (z < 0.75f) z = 0.75f;
  if (z > 1.50f) z = 1.50f;
  if (std::fabs(zoom_ - z) > 0.001f) {
    zoom_ = z;
    layoutWidth_ = -1;
    serial_++;
  }
}

void Browser::setContext(std::vector<Bookmark> bookmarks, const std::vector<HistoryEntry>* history,
                         const std::string& homeUrl) {
  bookmarks_ = std::move(bookmarks);
  historyRef_ = history;
  if (!homeUrl.empty()) homeUrl_ = homeUrl;
}

namespace {
const char* kUserAgent = "Stuffentials/1.0 (PS4; +https://github.com/underscore111a/PS4-Stuffentials)";

std::string errorPage(const std::string& title, const std::string& detail) {
  std::string esc;
  for (char c : detail) {
    if (c == '<') esc += "&lt;";
    else if (c == '>') esc += "&gt;";
    else if (c == '&') esc += "&amp;";
    else esc.push_back(c);
  }
  return "<html><head><title>" + title + "</title></head><body>" +
         std::string("<h1>") + title + "</h1><p>" + esc + "</p></body></html>";
}

void wrapBlock(const TextEngine& text, const HtmlBlock& block, float x, float width, float& y,
               std::vector<LayoutLine>& lines, float size, float lineGap) {
  if (block.runs.empty()) return;
  if (block.kind == HtmlBlock::Kind::Rule) {
    LayoutLine line;
    line.x = x;
    line.y = y;
    line.height = 1;
    line.isLinkLine = false;
    lines.push_back(line);
    y += lineGap + 10;
    return;
  }
  if (block.kind == HtmlBlock::Kind::Spacer) {
    y += lineGap * 0.35f;
    return;
  }
  float left = x + block.indent * 26.f;
  float avail = std::max(80.f, width - block.indent * 26.f);
  float lh = text.lineHeight(FontFace::Regular, size) + (lineGap > 0 ? lineGap * 0.5f : 0);
  if (block.kind == HtmlBlock::Kind::Code) lh = text.lineHeight(FontFace::Regular, size) + 2;

  LayoutLine cur;
  cur.x = left;
  cur.y = y;
  float cursor = left;
  float maxRight = left;
  bool any = false;

  auto emitLine = [&]() {
    if (!any) return;
    cur.height = lh;
    cur.isLinkLine = false;
    for (const PlacedRun& r : cur.runs) {
      if (!r.url.empty()) cur.isLinkLine = true;
    }
    lines.push_back(cur);
    y += lh;
    cur = LayoutLine();
    cur.x = left;
    cur.y = y;
    cursor = left;
    any = false;
  };

  for (const HtmlRun& run : block.runs) {
    // Split into words; keep explicit spaces between runs.
    std::string r = run.text;
    size_t pos = 0;
    while (pos < r.size()) {
      size_t sp = r.find(' ', pos);
      std::string word = r.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos);
      pos = sp == std::string::npos ? r.size() : sp + 1;
      if (word.empty()) continue;
      std::string piece = (any && cursor > left ? " " : "") + word;
      float w = text.measure(FontFace::Regular, size, piece);
      if (any && cursor + w > left + avail) {
        emitLine();
        piece = word;
        w = text.measure(FontFace::Regular, size, piece);
      }
      if (!any && w > avail) {
        // Hard break long words.
        std::string rest = word;
        while (!rest.empty()) {
          size_t take = rest.size();
          while (take > 1 && text.measure(FontFace::Regular, size, rest.substr(0, take)) > avail) take--;
          PlacedRun pr;
          pr.text = rest.substr(0, take);
          pr.url = run.url;
          pr.x = cursor;
          pr.w = text.measure(FontFace::Regular, size, pr.text);
          cur.runs.push_back(pr);
          maxRight = std::max(maxRight, pr.x + pr.w);
          rest = rest.substr(take);
          any = true;
          emitLine();
        }
        continue;
      }
      PlacedRun pr;
      pr.text = piece;
      pr.url = run.url;
      pr.x = cursor;
      pr.w = w;
      cur.runs.push_back(pr);
      cursor += w;
      maxRight = std::max(maxRight, cursor);
      any = true;
    }
  }
  emitLine();
  (void)maxRight;
}

}  // namespace

void Browser::layout(const TextEngine& text, float width) {
  layoutWidth_ = width;
  lines_.clear();
  contentHeight_ = 0;
  float y = 0;
  for (size_t i = 0; i < blocks_.size(); i++) {
    const HtmlBlock& b = blocks_[i];
    float size = 19;
    float gap = 12;
    switch (b.kind) {
      case HtmlBlock::Kind::Heading1: size = 44; gap = 18; break;
      case HtmlBlock::Kind::Heading2: size = 33; gap = 15; break;
      case HtmlBlock::Kind::Heading3: size = 26; gap = 12; break;
      case HtmlBlock::Kind::Paragraph: size = 19; gap = 10; break;
      case HtmlBlock::Kind::ListItem: size = 19; gap = 7; break;
      case HtmlBlock::Kind::Quote: size = 20; gap = 10; break;
      case HtmlBlock::Kind::Code: size = 16; gap = 6; break;
      default: size = 18; gap = 8; break;
    }
    size *= zoom_;
    gap *= zoom_;
    if (b.kind == HtmlBlock::Kind::Heading1) y += 12;
    size_t before = lines_.size();
    wrapBlock(text, b, 0, width, y, lines_, size, gap);
    for (size_t k = before; k < lines_.size(); k++) lines_[k].blockIndex = (int)i;
    y += gap;
  }
  contentHeight_ = y;
}

std::vector<const PlacedRun*> Browser::linkRuns() const {
  std::vector<const PlacedRun*> out;
  for (const LayoutLine& line : lines_) {
    for (const PlacedRun& run : line.runs) {
      if (!run.url.empty()) out.push_back(&run);
    }
  }
  return out;
}

void Browser::commitHistory(const std::string& url, const std::string& title) {
  if (historyIndex_ >= 0 && historyIndex_ < (int)history_.size() && history_[historyIndex_] == url) return;
  if (historyIndex_ + 1 < (int)history_.size()) history_.resize(historyIndex_ + 1);
  history_.push_back(url);
  historyIndex_ = (int)history_.size() - 1;
  if (history_.size() > 60) {
    history_.erase(history_.begin());
    historyIndex_--;
  }
  (void)title;
}

bool Browser::loadInternal(const std::string& url) {
  url_ = url;
  error_.clear();
  status_ = 200;
  statusText_ = "Built-in page";
  blocks_.clear();

  if (url == "stuffentials://start") {
    title_ = "Start";
    HtmlBlock h;
    h.kind = HtmlBlock::Kind::Heading1;
    h.runs.push_back({"Stuffentials Browser", ""});
    blocks_.push_back(h);
    HtmlBlock p;
    p.runs.push_back({"A reader, not a full browser engine. Pages are fetched over HTTPS and rendered as "
                      "clean, readable text. JavaScript does not run, and images are not downloaded.",
                      ""});
    blocks_.push_back(p);
    HtmlBlock gap;
    gap.kind = HtmlBlock::Kind::Spacer;
    blocks_.push_back(gap);
    HtmlBlock h2;
    h2.kind = HtmlBlock::Kind::Heading3;
    h2.runs.push_back({"Bookmarks", ""});
    blocks_.push_back(h2);
    if (bookmarks_.empty()) {
      HtmlBlock e;
      e.runs.push_back({"No bookmarks yet. Press Triangle on a page to add the current page.", ""});
      blocks_.push_back(e);
    } else {
      for (const Bookmark& b : bookmarks_) {
        HtmlBlock li;
        li.kind = HtmlBlock::Kind::ListItem;
        li.runs.push_back({b.title.empty() ? b.url : b.title, b.url});
        blocks_.push_back(li);
      }
    }
    HtmlBlock h3;
    h3.kind = HtmlBlock::Kind::Heading3;
    h3.runs.push_back({"Quick links", ""});
    blocks_.push_back(h3);
    struct Quick { const char* title; const char* url; };
    static const Quick quick[] = {
        {"GitHub - PS4 homebrew index", "https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain"},
        {"DuckDuckGo", "https://duckduckgo.com/"},
        {"PS4 Stuffentials releases", "https://github.com/underscore111a/PS4-Stuffentials/releases"},
        {"Wikipedia", "https://en.wikipedia.org/wiki/PlayStation_4"},
    };
    for (const Quick& q : quick) {
      HtmlBlock li;
      li.kind = HtmlBlock::Kind::ListItem;
      li.runs.push_back({q.title, q.url});
      blocks_.push_back(li);
    }
    HtmlBlock help;
    help.kind = HtmlBlock::Kind::Paragraph;
    help.runs.push_back({"Type an address or search terms with Cross/Options, then press Cross on a link to "
                         "follow it. L1 and R1 move back and forward.",
                         ""});
    blocks_.push_back(help);
    return true;
  }

  if (url == "stuffentials://help") {
    title_ = "Browser help";
    HtmlBlock h;
    h.kind = HtmlBlock::Kind::Heading1;
    h.runs.push_back({"Browser help", ""});
    blocks_.push_back(h);
    const char* lines[] = {
        "Address bar: press Cross on the address field, then Options to confirm.",
        "Links: Cross follows the focused link. Up/Down cycles links, R2 scrolls.",
        "Back and forward: L1 and R1. Reload: Triangle, then choose Reload.",
        "Bookmarks: Triangle, then Add bookmark. Saved in settings.",
        "Only https:// addresses are fetched. Plain http:// is upgraded to https://.",
        "JavaScript, cookies and images are not supported. Pages render as text.",
        "For a full desktop web experience install OrbisWeb and use Open in OrbisWeb.",
    };
    for (const char* l : lines) {
      HtmlBlock li;
      li.kind = HtmlBlock::Kind::ListItem;
      li.runs.push_back({l, ""});
      blocks_.push_back(li);
    }
    return true;
  }

  if (url == "stuffentials://history") {
    title_ = "History";
    HtmlBlock h;
    h.kind = HtmlBlock::Kind::Heading1;
    h.runs.push_back({"History", ""});
    blocks_.push_back(h);
    if (!historyRef_ || historyRef_->empty()) {
      HtmlBlock e;
      e.runs.push_back({"No pages visited yet.", ""});
      blocks_.push_back(e);
    } else {
      for (const HistoryEntry& e : *historyRef_) {
        HtmlBlock li;
        li.kind = HtmlBlock::Kind::ListItem;
        li.runs.push_back({e.title.empty() ? e.url : e.title, e.url});
        blocks_.push_back(li);
      }
    }
    return true;
  }

  url_ = url;
  title_ = "Unknown page";
  error_ = "Unknown internal page: " + url;
  blocks_ = parseHtml(errorPage("Unknown page", error_), nullptr);
  return false;
}

bool Browser::navigate(const std::string& input, std::string* error) {
  std::string text = trim(input);
  if (text.empty()) {
    if (error) *error = "Enter an address or search terms";
    return false;
  }
  std::string resolved;
  std::string lower = toLower(text);
  if (startsWith(lower, "stuffentials://")) {
    resolved = text;
  } else if (startsWith(lower, "https://")) {
    resolved = text;
  } else if (startsWith(lower, "http://")) {
    resolved = "https://" + text.substr(7);
  } else if (text.find(' ') == std::string::npos && text.find('.') != std::string::npos &&
             text.find('/') == std::string::npos) {
    resolved = "https://" + text;
  } else if (startsWith(lower, "www.")) {
    resolved = "https://" + text;
  } else {
    std::string eng = toLower(searchEngine_);
    if (eng == "wikipedia") resolved = "https://en.wikipedia.org/wiki/Special:Search?search=" + urlEncode(text);
    else if (eng == "startpage") resolved = "https://www.startpage.com/sp/search?query=" + urlEncode(text);
    else resolved = "https://html.duckduckgo.com/html/?q=" + urlEncode(text);
  }
  return loadResolved(resolved, error);
}

bool Browser::loadResolved(const std::string& url, std::string* error) {
  return loadUrl(url, error, true);
}

bool Browser::loadUrl(const std::string& url, std::string* error, bool addToHistory) {
  if (startsWith(url, "stuffentials://")) {
    bool ok = loadInternal(url);
    layoutWidth_ = -1;
    serial_++;
    if (addToHistory) commitHistory(url, title_);
    if (!ok && error) *error = error_;
    return ok;
  }
  error_.clear();
  loading_ = true;
  status_ = 0;
  statusText_ = "Loading";
  std::vector<std::string> headers;
  headers.push_back(std::string("User-Agent: ") + kUserAgent);
  headers.push_back("Accept: text/html,application/xhtml+xml,text/plain;q=0.9,*/*;q=0.5");
  headers.push_back("Accept-Language: en");
  HttpResponse resp;
  bool ok = httpGet(url, headers, resp);
  loading_ = false;
  status_ = resp.status;
  url_ = url;
  if (!ok) {
    error_ = resp.error.empty() ? "request failed" : resp.error;
    statusText_ = "Failed";
    blocks_ = parseHtml(errorPage("Cannot load page", url + "\n\n" + error_), nullptr);
    title_ = "Cannot load page";
    if (addToHistory) commitHistory(url, title_);
    if (error) *error = error_;
    return false;
  }
  if (resp.status < 200 || resp.status >= 300) {
    error_ = "HTTP " + std::to_string(resp.status);
    statusText_ = "HTTP " + std::to_string(resp.status);
    blocks_ = parseHtml(errorPage("HTTP " + std::to_string(resp.status), url), nullptr);
    title_ = "HTTP " + std::to_string(resp.status);
    if (addToHistory) commitHistory(url, title_);
    if (error) *error = error_;
    return false;
  }
  std::string title;
  blocks_ = parseHtml(resp.body, &title);
  title_ = trim(title);
  if (title_.empty()) title_ = urlHostOf(url);
  if (blocks_.empty()) {
    blocks_ = parseHtml("<p>" + htmlDecodeEntities(resp.body) + "</p>", nullptr);
  }
  statusText_ = "HTTP " + std::to_string(resp.status);
  layoutWidth_ = -1;
  serial_++;
  if (addToHistory) commitHistory(url, title_);
  logInfo("browser: loaded %s (%d bytes, %zu blocks)", url.c_str(), (int)resp.body.size(), blocks_.size());
  return true;
}

bool Browser::reload(std::string* error) {
  if (url_.empty()) return navigate(homeUrl_, error);
  return loadResolved(url_, error);
}

bool Browser::back() {
  if (!canGoBack()) return false;
  historyIndex_--;
  std::string target = history_[historyIndex_];
  std::string err;
  bool ok = loadUrl(target, &err, false);
  return ok || !blocks_.empty();
}

bool Browser::forward() {
  if (!canGoForward()) return false;
  historyIndex_++;
  std::string target = history_[historyIndex_];
  std::string err;
  bool ok = loadUrl(target, &err, false);
  return ok || !blocks_.empty();
}

}  // namespace stf

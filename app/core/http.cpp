// PS4 Stuffentials - HTTPS client shared helpers.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/http.h"

#include <algorithm>
#include <cctype>

#include "core/log.h"
#include "core/util.h"

namespace stf {

std::string HttpResponse::header(const std::string& name) const {
  for (const HttpHeader& h : headers) {
    if (toLower(h.name) == toLower(name)) return h.value;
  }
  return "";
}

bool isValidHttpsUrl(const std::string& url, std::string* error) {
  std::string lower = toLower(url);
  if (!startsWith(lower, "https://")) {
    if (error) *error = "URL must start with https://";
    return false;
  }
  std::string rest = url.substr(8);
  if (rest.empty()) {
    if (error) *error = "URL has no host";
    return false;
  }
  size_t hostEnd = rest.find_first_of("/?#");
  std::string authority = rest.substr(0, hostEnd == std::string::npos ? rest.size() : hostEnd);
  if (authority.empty()) {
    if (error) *error = "URL has no host";
    return false;
  }
  if (authority.find('@') != std::string::npos) {
    if (error) *error = "URL must not embed credentials";
    return false;
  }
  for (char c : url) {
    if ((unsigned char)c <= 0x20 || c == 0x7F) {
      if (error) *error = "URL contains whitespace or control characters";
      return false;
    }
  }
  return true;
}

namespace {

bool isScheme(const std::string& s, size_t pos) {
  size_t colon = s.find(':', pos);
  if (colon == std::string::npos || colon == pos) return false;
  for (size_t i = pos; i < colon; i++) {
    char c = s[i];
    bool ok = std::isalnum((unsigned char)c) || c == '+' || c == '-' || c == '.';
    if (!ok) return false;
  }
  return colon + 1 < s.size() && s[colon + 1] == '/';
}

std::string normalizePath(const std::string& path) {
  std::vector<std::string> out;
  for (const std::string& part : split(path, '/')) {
    if (part.empty() || part == ".") continue;
    if (part == "..") {
      if (!out.empty()) out.pop_back();
      continue;
    }
    out.push_back(part);
  }
  std::string joined = join(out, "/");
  if (!path.empty() && path[0] == '/') joined = "/" + joined;
  return joined;
}

}  // namespace

std::string urlResolve(const std::string& base, const std::string& ref) {
  std::string r = trim(ref);
  if (r.empty()) return base;
  if (isScheme(r, 0)) return r;
  if (startsWith(r, "//")) {
    size_t colon = base.find(':');
    return (colon == std::string::npos ? "https:" : base.substr(0, colon + 1)) + r;
  }

  std::string origin;
  std::string basePath;
  size_t schemeEnd = base.find("://");
  if (schemeEnd != std::string::npos) {
    size_t hostStart = schemeEnd + 3;
    size_t pathStart = base.find('/', hostStart);
    if (pathStart == std::string::npos) {
      origin = base;
      basePath = "/";
    } else {
      origin = base.substr(0, pathStart);
      size_t cut = base.find_first_of("?#", pathStart);
      basePath = base.substr(pathStart, cut == std::string::npos ? std::string::npos : cut - pathStart);
    }
  }

  if (r[0] == '?') {
    size_t q = base.find('?');
    std::string noQuery = q == std::string::npos ? base : base.substr(0, q);
    return noQuery + r;
  }
  if (r[0] == '#') {
    size_t h = base.find('#');
    std::string noHash = h == std::string::npos ? base : base.substr(0, h);
    return noHash + r;
  }
  if (r[0] == '/') return origin + normalizePath(r);
  std::string dir = basePath;
  size_t slash = dir.find_last_of('/');
  dir = slash == std::string::npos ? "/" : dir.substr(0, slash + 1);
  return origin + normalizePath(dir + r);
}

std::string urlEncode(const std::string& text) {
  static const char* hex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : text) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out.push_back((char)c);
    } else {
      out.push_back('%');
      out.push_back(hex[c >> 4]);
      out.push_back(hex[c & 15]);
    }
  }
  return out;
}

std::string urlDecode(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] == '%' && i + 2 < text.size()) {
      auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
      };
      int hi = hexVal(text[i + 1]), lo = hexVal(text[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back((char)((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    if (text[i] == '+') {
      out.push_back(' ');
    } else {
      out.push_back(text[i]);
    }
  }
  return out;
}

std::string urlHostOf(const std::string& url) {
  size_t s = url.find("://");
  size_t start = s == std::string::npos ? 0 : s + 3;
  size_t end = url.find_first_of("/?#", start);
  std::string host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
  size_t at = host.find('@');
  if (at != std::string::npos) host = host.substr(at + 1);
  size_t colon = host.find(':');
  if (colon != std::string::npos) host = host.substr(0, colon);
  return host;
}

std::string urlPathOf(const std::string& url) {
  size_t s = url.find("://");
  size_t start = s == std::string::npos ? 0 : s + 3;
  size_t slash = url.find('/', start);
  if (slash == std::string::npos) return "/";
  size_t end = url.find_first_of("?#", slash);
  return url.substr(slash, end == std::string::npos ? std::string::npos : end - slash);
}

bool httpGet(const std::string& url, const std::vector<std::string>& headers, HttpResponse& out) {
  out = HttpResponse();
  std::string err;
  if (url.empty()) {
    out.error = "empty URL";
    return false;
  }
  if (!isValidHttpsUrl(url, &err)) {
    out.error = err;
    return false;
  }
  if (!httpdetail::backendGet(url, headers, out)) {
    if (out.error.empty()) out.error = "request failed";
    logWarn("http: GET %s failed: %s", url.c_str(), out.error.c_str());
    return false;
  }
  return out.ok;
}

bool httpDownload(const std::string& url, const std::string& destPath, const ProgressFn& progress,
                  std::string* error) {
  std::string err;
  if (!isValidHttpsUrl(url, &err)) {
    if (error) *error = err;
    return false;
  }
  std::string parent = path::parent(destPath);
  if (!parent.empty() && !ensureDir(parent)) {
    if (error) *error = "cannot create " + parent;
    return false;
  }
  return httpdetail::backendDownload(url, destPath, progress, error);
}

}  // namespace stf

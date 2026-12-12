// PS4 Stuffentials - small self-contained JSON DOM.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "core/util.h"

namespace stf {
namespace {

struct Parser {
  const char* p;
  const char* end;
  std::string err;

  void skipWs() {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
  }

  bool fail(const char* msg) {
    if (err.empty()) err = msg;
    return false;
  }

  static void appendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
      out.push_back((char)cp);
    } else if (cp < 0x800) {
      out.push_back((char)(0xC0 | (cp >> 6)));
      out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
      out.push_back((char)(0xE0 | (cp >> 12)));
      out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
      out.push_back((char)(0xF0 | (cp >> 18)));
      out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back((char)(0x80 | (cp & 0x3F)));
    }
  }

  bool parseString(std::string& out) {
    if (p >= end || *p != '"') return fail("expected string");
    p++;
    while (p < end) {
      char c = *p++;
      if (c == '"') return true;
      if (c == '\\') {
        if (p >= end) return fail("unterminated escape");
        char e = *p++;
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            if (end - p < 4) return fail("bad \\u escape");
            unsigned cp = 0;
            for (int i = 0; i < 4; i++) {
              char h = *p++;
              cp <<= 4;
              if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
              else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
              else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
              else return fail("bad hex digit");
            }
            if (cp >= 0xD800 && cp <= 0xDBFF && end - p >= 6) {
              if (p[0] == '\\' && p[1] == 'u') {
                unsigned lo = 0;
                bool ok = true;
                for (int i = 0; i < 4; i++) {
                  char h = p[2 + i];
                  lo <<= 4;
                  if (h >= '0' && h <= '9') lo |= (unsigned)(h - '0');
                  else if (h >= 'a' && h <= 'f') lo |= (unsigned)(h - 'a' + 10);
                  else if (h >= 'A' && h <= 'F') lo |= (unsigned)(h - 'A' + 10);
                  else { ok = false; break; }
                }
                if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                  cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                  p += 6;
                }
              }
            }
            appendUtf8(out, cp);
            break;
          }
          default: return fail("bad escape");
        }
      } else if ((unsigned char)c < 0x20) {
        return fail("control character in string");
      } else {
        out.push_back(c);
      }
    }
    return fail("unterminated string");
  }

  bool parseValue(Json& out) {
    skipWs();
    if (p >= end) return fail("unexpected end");
    char c = *p;
    if (c == '{') {
      p++;
      out = Json::object();
      skipWs();
      if (p < end && *p == '}') { p++; return true; }
      for (;;) {
        skipWs();
        std::string key;
        if (!parseString(key)) return false;
        skipWs();
        if (p >= end || *p != ':') return fail("expected ':'");
        p++;
        Json v;
        if (!parseValue(v)) return false;
        out[key] = std::move(v);
        skipWs();
        if (p < end && *p == ',') { p++; continue; }
        if (p < end && *p == '}') { p++; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      p++;
      out = Json::array();
      skipWs();
      if (p < end && *p == ']') { p++; return true; }
      for (;;) {
        Json v;
        if (!parseValue(v)) return false;
        out.push(std::move(v));
        skipWs();
        if (p < end && *p == ',') { p++; continue; }
        if (p < end && *p == ']') { p++; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') {
      std::string s;
      if (!parseString(s)) return false;
      out = Json(s);
      return true;
    }
    if (!strncmp(p, "true", 4) && end - p >= 4) { p += 4; out = Json(true); return true; }
    if (!strncmp(p, "false", 5) && end - p >= 5) { p += 5; out = Json(false); return true; }
    if (!strncmp(p, "null", 4) && end - p >= 4) { p += 4; out = Json(); return true; }
    if (c == '-' || (c >= '0' && c <= '9')) {
      char* endp = nullptr;
      std::string tmp(p, (size_t)(end - p));
      double v = std::strtod(tmp.c_str(), &endp);
      if (!endp || endp == tmp.c_str()) return fail("bad number");
      p += (endp - tmp.c_str());
      out = Json(v);
      return true;
    }
    return fail("unexpected character");
  }
};

}  // namespace

std::string jsonEscape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof buf, "\\u%04x", c);
          out += buf;
        } else {
          out.push_back((char)c);
        }
    }
  }
  return out;
}

const Json& Json::nullValue() {
  static const Json n;
  return n;
}

const Json& Json::at(size_t i) const {
  if (type_ != Type::Array || i >= arr_.size()) return nullValue();
  return arr_[i];
}

Json& Json::operator[](const std::string& key) {
  if (type_ != Type::Object) { type_ = Type::Object; obj_.clear(); }
  return obj_[key];
}

const Json& Json::operator[](const std::string& key) const {
  if (type_ != Type::Object) return nullValue();
  auto it = obj_.find(key);
  return it == obj_.end() ? nullValue() : it->second;
}

std::string Json::str(const std::string& key, const std::string& def) const {
  const Json& v = (*this)[key];
  return v.isString() ? v.asString() : def;
}

double Json::num(const std::string& key, double def) const {
  const Json& v = (*this)[key];
  return v.isNumber() ? v.asNumber() : def;
}

long long Json::integer(const std::string& key, long long def) const {
  const Json& v = (*this)[key];
  return v.isNumber() ? v.asInt() : def;
}

bool Json::boolean(const std::string& key, bool def) const {
  const Json& v = (*this)[key];
  if (v.isBool()) return v.asBool();
  if (v.isNumber()) return v.asNumber() != 0;
  return def;
}

const Json& Json::child(const std::string& key) const {
  return (*this)[key];
}

Json Json::parse(const std::string& text, std::string* error) {
  Parser ps{text.c_str(), text.c_str() + text.size(), {}};
  Json out;
  if (!ps.parseValue(out)) {
    if (error) *error = ps.err.empty() ? "invalid JSON" : ps.err;
    return Json();
  }
  ps.skipWs();
  if (ps.p != ps.end) {
    if (error) *error = "trailing characters";
    return Json();
  }
  if (error) error->clear();
  return out;
}

bool Json::loadFile(const std::string& path, Json& out, std::string* error) {
  std::string text;
  if (!readFile(path, text)) {
    if (error) *error = "cannot read " + path;
    return false;
  }
  std::string err;
  out = parse(text, &err);
  if (!err.empty()) {
    if (error) *error = err;
    return false;
  }
  return true;
}

bool Json::saveFile(const std::string& path, int indent) const {
  return writeFileAtomic(path, dump(indent));
}

void Json::dumpTo(std::string& out, int indent, int depth) const {
  auto newlineIndent = [&](int d) {
    if (indent < 0) return;
    out.push_back('\n');
    out.append((size_t)(d * indent), ' ');
  };
  switch (type_) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += bool_ ? "true" : "false"; break;
    case Type::Number: {
      if (std::isfinite(num_) && num_ == std::floor(num_) && std::fabs(num_) < 1e15) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%lld", (long long)num_);
        out += buf;
      } else {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.10g", num_);
        out += buf;
      }
      break;
    }
    case Type::String:
      out.push_back('"');
      out += jsonEscape(str_);
      out.push_back('"');
      break;
    case Type::Array: {
      if (arr_.empty()) { out += "[]"; break; }
      out.push_back('[');
      for (size_t i = 0; i < arr_.size(); i++) {
        if (i) out.push_back(',');
        newlineIndent(depth + 1);
        arr_[i].dumpTo(out, indent, depth + 1);
      }
      newlineIndent(depth);
      out.push_back(']');
      break;
    }
    case Type::Object: {
      if (obj_.empty()) { out += "{}"; break; }
      out.push_back('{');
      bool first = true;
      for (const auto& kv : obj_) {
        if (!first) out.push_back(',');
        first = false;
        newlineIndent(depth + 1);
        out.push_back('"');
        out += jsonEscape(kv.first);
        out += indent >= 0 ? "\": " : "\":";
        kv.second.dumpTo(out, indent, depth + 1);
      }
      newlineIndent(depth);
      out.push_back('}');
      break;
    }
  }
}

std::string Json::dump(int indent) const {
  std::string out;
  dumpTo(out, indent, 0);
  return out;
}

}  // namespace stf

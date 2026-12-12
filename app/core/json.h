// PS4 Stuffentials - small self-contained JSON DOM.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace stf {

class Json {
 public:
  enum class Type { Null, Bool, Number, String, Array, Object };

  Json() : type_(Type::Null) {}
  Json(bool v) : type_(Type::Bool), bool_(v) {}
  Json(double v) : type_(Type::Number), num_(v) {}
  Json(int v) : type_(Type::Number), num_((double)v) {}
  Json(long long v) : type_(Type::Number), num_((double)v) {}
  Json(const char* v) : type_(Type::String), str_(v ? v : "") {}
  Json(const std::string& v) : type_(Type::String), str_(v) {}

  static Json array() { Json j; j.type_ = Type::Array; return j; }
  static Json object() { Json j; j.type_ = Type::Object; return j; }

  Type type() const { return type_; }
  bool isNull() const { return type_ == Type::Null; }
  bool isObject() const { return type_ == Type::Object; }
  bool isArray() const { return type_ == Type::Array; }
  bool isString() const { return type_ == Type::String; }
  bool isNumber() const { return type_ == Type::Number; }
  bool isBool() const { return type_ == Type::Bool; }

  bool asBool(bool def = false) const { return type_ == Type::Bool ? bool_ : def; }
  double asNumber(double def = 0) const { return type_ == Type::Number ? num_ : def; }
  long long asInt(long long def = 0) const { return type_ == Type::Number ? (long long)num_ : def; }
  std::string asString(const std::string& def = "") const { return type_ == Type::String ? str_ : def; }

  size_t size() const {
    if (type_ == Type::Array) return arr_.size();
    if (type_ == Type::Object) return obj_.size();
    return 0;
  }

  // Array access.
  void push(Json v) { if (type_ != Type::Array) { type_ = Type::Array; arr_.clear(); } arr_.push_back(std::move(v)); }
  const Json& at(size_t i) const;
  const std::vector<Json>& items() const { return arr_; }

  // Object access.
  Json& operator[](const std::string& key);
  bool has(const std::string& key) const { return type_ == Type::Object && obj_.count(key) > 0; }
  const Json& operator[](const std::string& key) const;
  const std::map<std::string, Json>& fields() const { return obj_; }

  std::string str(const std::string& key, const std::string& def = "") const;
  double num(const std::string& key, double def = 0) const;
  long long integer(const std::string& key, long long def = 0) const;
  bool boolean(const std::string& key, bool def = false) const;
  const Json& child(const std::string& key) const;

  // Parse from text. On failure returns a null value and fills `error`.
  static Json parse(const std::string& text, std::string* error = nullptr);
  static bool loadFile(const std::string& path, Json& out, std::string* error = nullptr);

  std::string dump(int indent = -1) const;
  bool saveFile(const std::string& path, int indent = 2) const;

 private:
  void dumpTo(std::string& out, int indent, int depth) const;
  Type type_;
  bool bool_ = false;
  double num_ = 0;
  std::string str_;
  std::vector<Json> arr_;
  std::map<std::string, Json> obj_;
  static const Json& nullValue();
};

// Escape a string for JSON output.
std::string jsonEscape(const std::string& s);

}  // namespace stf

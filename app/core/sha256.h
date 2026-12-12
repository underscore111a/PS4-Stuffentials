// PS4 Stuffentials - SHA-256 (FIPS 180-4).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace stf {

class Sha256 {
 public:
  Sha256();
  void update(const void* data, size_t len);
  void update(const std::string& s) { update(s.data(), s.size()); }
  void finish(uint8_t out[32]);
  std::string hexDigest();

  static std::string hash(const void* data, size_t len);
  static std::string hashFile(const std::string& path);
  static std::string hash(const std::string& s) { return hash(s.data(), s.size()); }

 private:
  void transform(const uint8_t* block);
  uint32_t state_[8];
  uint64_t bitlen_;
  uint8_t buffer_[64];
  size_t bufferLen_;
};

}  // namespace stf

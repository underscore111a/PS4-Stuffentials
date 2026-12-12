// PS4 Stuffentials - HTTPS client (platform backends: libSceHttp / WinHTTP).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace stf {

struct HttpHeader {
  std::string name;
  std::string value;
};

struct HttpResponse {
  bool ok = false;
  int status = 0;
  std::string body;
  std::string error;
  std::vector<HttpHeader> headers;

  std::string header(const std::string& name) const;
};

// Called with (downloadedBytes, totalBytes). totalBytes is 0 when unknown.
// Return false to cancel the transfer.
using ProgressFn = std::function<bool(uint64_t, uint64_t)>;

bool httpGet(const std::string& url, const std::vector<std::string>& headers, HttpResponse& out);
bool httpDownload(const std::string& url, const std::string& destPath, const ProgressFn& progress,
                  std::string* error);

// Rejects anything that is not a well-formed https URL without embedded credentials.
bool isValidHttpsUrl(const std::string& url, std::string* error);

// Resolves a possibly relative reference against a base URL.
std::string urlResolve(const std::string& base, const std::string& ref);
std::string urlEncode(const std::string& text);
std::string urlDecode(const std::string& text);
std::string urlHostOf(const std::string& url);
std::string urlPathOf(const std::string& url);

namespace httpdetail {
bool backendGet(const std::string& url, const std::vector<std::string>& headers, HttpResponse& out);
bool backendDownload(const std::string& url, const std::string& destPath, const ProgressFn& progress,
                     std::string* error);
}  // namespace httpdetail

}  // namespace stf

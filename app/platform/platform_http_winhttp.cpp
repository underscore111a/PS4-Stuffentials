// PS4 Stuffentials - WinHTTP HTTPS backend (host build).
// Certificate verification uses WinHTTP defaults: no ignore-flags are set,
// so requests against invalid/expired/untrusted certificates fail.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <windows.h>
#include <winhttp.h>

#include <cstdio>
#include <string>
#include <vector>

#include "core/http.h"
#include "core/util.h"

#pragma comment(lib, "winhttp.lib")

namespace stf {
namespace httpdetail {
namespace {

std::wstring widen(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring out(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
  return out;
}

std::string narrow(const std::wstring& w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), n, nullptr, nullptr);
  return out;
}

struct Session {
  HINTERNET open = nullptr, connect = nullptr, request = nullptr;
  ~Session() {
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    if (open) WinHttpCloseHandle(open);
  }
};

bool runRequest(const std::string& url, const std::vector<std::string>& headers,
                const ProgressFn& progress, HttpResponse* outBody, const std::string* destPath,
                std::string* error) {
  // Split URL.
  std::string rest = url.substr(8);  // after https://
  size_t pathStart = rest.find('/');
  std::string authority = pathStart == std::string::npos ? rest : rest.substr(0, pathStart);
  std::string path = pathStart == std::string::npos ? "/" : rest.substr(pathStart);
  size_t colon = authority.rfind(':');
  int port = INTERNET_DEFAULT_HTTPS_PORT;
  if (colon != std::string::npos) {
    port = std::atoi(authority.c_str() + colon + 1);
    if (port <= 0) port = INTERNET_DEFAULT_HTTPS_PORT;
    authority = authority.substr(0, colon);
  }

  Session s;
  s.open = WinHttpOpen(L"PS4-Stuffentials/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                       WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!s.open) {
    if (error) *error = "WinHttpOpen failed (" + std::to_string(GetLastError()) + ")";
    return false;
  }
  // Restrict to modern TLS; certificates are still fully verified.
  DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
  WinHttpSetOption(s.open, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));

  std::wstring host = widen(authority);
  s.connect = WinHttpConnect(s.open, host.c_str(), (INTERNET_PORT)port, 0);
  if (!s.connect) {
    if (error) *error = "WinHttpConnect failed (" + std::to_string(GetLastError()) + ")";
    return false;
  }

  std::wstring wpath = widen(path);
  s.request = WinHttpOpenRequest(s.connect, L"GET", wpath.c_str(), nullptr,
                                 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                 WINHTTP_FLAG_SECURE);
  if (!s.request) {
    if (error) *error = "WinHttpOpenRequest failed (" + std::to_string(GetLastError()) + ")";
    return false;
  }

  // Deliberately no WINHTTP_OPTION_SECURITY_FLAGS ignore bits: certificate
  // errors must fail the request.
  std::wstring headerStr;
  for (const std::string& h : headers) {
    size_t c = h.find(':');
    if (c == std::string::npos) continue;
    headerStr += widen(h.substr(0, c)) + L": " + widen(h.substr(c + 1)) + L"\r\n";
  }
  if (!headerStr.empty()) headerStr += L"\r\n";

  if (!WinHttpSendRequest(s.request, headerStr.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS
                                                       : headerStr.c_str(),
                          (DWORD)headerStr.size(), WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
    DWORD e = GetLastError();
    if (error) {
      *error = "WinHttpSendRequest failed (" + std::to_string(e) + ")" +
               (e == ERROR_WINHTTP_SECURE_FAILURE ? " [certificate verification failed]" : "");
    }
    return false;
  }
  if (!WinHttpReceiveResponse(s.request, nullptr)) {
    DWORD e = GetLastError();
    if (error) {
      *error = "WinHttpReceiveResponse failed (" + std::to_string(e) + ")" +
               (e == ERROR_WINHTTP_SECURE_FAILURE ? " [certificate verification failed]" : "");
    }
    return false;
  }

  DWORD status = 0, size = sizeof(status);
  WinHttpQueryHeaders(s.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
  if (outBody) outBody->status = (int)status;

  // Response headers.
  DWORD hdrLen = 0;
  WinHttpQueryHeaders(s.request, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX,
                      WINHTTP_NO_OUTPUT_BUFFER, &hdrLen, WINHTTP_NO_HEADER_INDEX);
  if (hdrLen > 0 && outBody) {
    std::wstring raw(hdrLen, L'\0');
    if (WinHttpQueryHeaders(s.request, WINHTTP_QUERY_RAW_HEADERS_CRLF,
                            WINHTTP_HEADER_NAME_BY_INDEX, raw.data(), &hdrLen,
                            WINHTTP_NO_HEADER_INDEX)) {
      std::string utf8 = narrow(raw);
      size_t pos = 0;
      bool first = true;
      while (pos < utf8.size()) {
        size_t eol = utf8.find("\r\n", pos);
        std::string line = utf8.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
        pos = eol == std::string::npos ? utf8.size() : eol + 2;
        if (first || line.empty()) { first = false; continue; }
        size_t c = line.find(':');
        if (c == std::string::npos) continue;
        outBody->headers.push_back({trim(line.substr(0, c)), trim(line.substr(c + 1))});
      }
    }
  }

  uint64_t total = 0;
  DWORD lenSize = sizeof(total);
  if (WinHttpQueryHeaders(s.request,
                          WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64,
                          WINHTTP_HEADER_NAME_BY_INDEX, &total, &lenSize,
                          WINHTTP_NO_HEADER_INDEX)) {
    // got length
  } else {
    total = 0;
  }

  FILE* f = nullptr;
  if (destPath) {
    std::string tmp = *destPath + ".part";
    f = std::fopen(tmp.c_str(), "wb");
    if (!f) {
      if (error) *error = "cannot open " + tmp + " for writing";
      return false;
    }
  }

  uint64_t received = 0;
  bool cancel = false;
  for (;;) {
    DWORD available = 0;
    if (!WinHttpQueryDataAvailable(s.request, &available)) {
      if (error) *error = "WinHttpQueryDataAvailable failed";
      if (f) std::fclose(f);
      return false;
    }
    if (available == 0) break;
    std::vector<char> chunk(available);
    DWORD read = 0;
    if (!WinHttpReadData(s.request, chunk.data(), available, &read)) {
      if (error) *error = "WinHttpReadData failed";
      if (f) std::fclose(f);
      return false;
    }
    if (read == 0) break;
    if (f && std::fwrite(chunk.data(), 1, read, f) != read) {
      if (error) *error = "disk write failed";
      std::fclose(f);
      return false;
    }
    if (outBody && !destPath) outBody->body.append(chunk.data(), read);
    received += read;
    if (progress && !progress(received, total)) {
      cancel = true;
      break;
    }
  }
  if (f) {
    std::fflush(f);
    std::fclose(f);
  }

  if (cancel) {
    if (destPath) removeFile(*destPath + ".part");
    if (error) *error = "cancelled";
    return false;
  }

  if (destPath) {
    std::string tmp = *destPath + ".part";
    if (!renamePath(tmp, *destPath)) {
      removeFile(tmp);
      if (error) *error = "cannot finalize " + *destPath;
      return false;
    }
  }
  if (outBody) outBody->ok = status >= 200 && status < 300;
  return true;
}

}  // namespace

bool backendGet(const std::string& url, const std::vector<std::string>& headers,
                HttpResponse& out) {
  return runRequest(url, headers, nullptr, &out, nullptr, &out.error);
}

bool backendDownload(const std::string& url, const std::string& destPath, const ProgressFn& progress,
                     std::string* error) {
  return runRequest(url, {}, progress, nullptr, &destPath, error);
}

}  // namespace httpdetail
}  // namespace stf

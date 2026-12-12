// PS4 Stuffentials - libSceHttp + libSceSsl HTTPS backend (PS4 build).
// HTTPS certificate verification is enforced: the SSL callback rejects any
// handshake whose verification error is non-zero. The system CA store loaded
// by sceSslInit is used for trust.
// SPDX-License-Identifier: GPL-2.0-or-later
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>

#include "core/appinfo.h"
#include "core/http.h"
#include "core/log.h"
#include "core/util.h"

namespace stf {
namespace httpdetail {
namespace {

// Header modes for sceHttpAddRequestHeader (official SDK values; the stub
// header does not define them).
constexpr int32_t kHttpHeaderOverwrite = 0;
constexpr int32_t kHttpHeaderAdd = 1;

constexpr size_t kNetPoolSize = 256 * 1024;
constexpr size_t kSslPoolSize = 512 * 1024;
constexpr size_t kHttpPoolSize = 1024 * 1024;
constexpr const char* kUserAgent = "PS4-Stuffentials/1.0 (PS4 Stuffentials)";

int g_netMemId = 0, g_httpCtxId = 0, g_sslCtxId = 0;
int g_refCount = 0;

// Real certificate verification. verifyErr is 0 when the certificate chain
// validated against the system trust store. Anything else is rejected; the
// error code is surfaced to the caller through the request error string.
int32_t verifySslCallback(int32_t libsslCtxId, uint32_t verifyErr,
                          void* const sslCert[], int32_t certNum, void* userArg) {
  (void)libsslCtxId;
  (void)sslCert;
  (void)certNum;
  (void)userArg;
  logInfo("http: ssl verifyErr=0x%08X certs=%d", verifyErr, certNum);
  return verifyErr == 0 ? 1 : 0;
}

bool ensureInit(std::string* error) {
  if (g_httpCtxId != 0) {
    g_refCount++;
    return true;
  }
  if ((int32_t)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0 ||
      (int32_t)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0 ||
      (int32_t)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0) {
    if (error) *error = "failed to load network system modules";
    return false;
  }
  sceNetInit();
  g_netMemId = sceNetPoolCreate("stfNet", kNetPoolSize, 0);
  if (g_netMemId < 0) {
    if (error) *error = "sceNetPoolCreate failed";
    return false;
  }
  g_sslCtxId = sceSslInit(kSslPoolSize);
  if (g_sslCtxId < 0) {
    if (error) *error = "sceSslInit failed";
    return false;
  }
  g_httpCtxId = sceHttpInit(g_netMemId, g_sslCtxId, kHttpPoolSize);
  if (g_httpCtxId < 0) {
    if (error) *error = "sceHttpInit failed";
    return false;
  }
  g_refCount++;
  return true;
}

struct Handles {
  int32_t tpl = 0, conn = 0, req = 0;
  ~Handles() {
    if (req > 0) sceHttpDeleteRequest(req);
    if (conn > 0) sceHttpDeleteConnection(conn);
    if (tpl > 0) sceHttpDeleteTemplate(tpl);
  }
};

bool runRequest(const std::string& url, const std::vector<std::string>& headers,
                const ProgressFn& progress, HttpResponse* outBody, const std::string* destPath,
                std::string* error) {
  if (!ensureInit(error)) return false;

  Handles h;
  h.tpl = sceHttpCreateTemplate(g_httpCtxId, kUserAgent, ORBIS_HTTP_VERSION_1_1, 1);
  if (h.tpl < 0) {
    if (error) *error = "sceHttpCreateTemplate failed";
    return false;
  }
  // Enforce certificate verification. sceHttpsEnableOption would enable
  // fallbacks/ignore flags - we do not use it.
  sceHttpsSetSslCallback(h.tpl, verifySslCallback, nullptr);

  h.conn = sceHttpCreateConnectionWithURL(h.tpl, url.c_str(), 1);
  if (h.conn < 0) {
    if (error) *error = "sceHttpCreateConnectionWithURL failed (DNS/TLS/proxy?)";
    return false;
  }
  h.req = sceHttpCreateRequestWithURL(h.conn, ORBIS_METHOD_GET, url.c_str(), 0);
  if (h.req < 0) {
    if (error) *error = "sceHttpCreateRequestWithURL failed";
    return false;
  }
  for (const std::string& header : headers) {
    size_t c = header.find(':');
    if (c == std::string::npos) continue;
    sceHttpAddRequestHeader(h.req, header.substr(0, c).c_str(),
                            header.substr(c + 1).c_str(), kHttpHeaderOverwrite);
  }
  reinterpret_cast<int32_t (*)(int32_t, int32_t)>(sceHttpSetAutoRedirect)(h.req, 1);

  if (sceHttpSendRequest(h.req, nullptr, 0) < 0) {
    if (error) *error = "sceHttpSendRequest failed (connection or certificate rejected)";
    return false;
  }

  int32_t status = 0;
  if (sceHttpGetStatusCode(h.req, &status) < 0) {
    if (error) *error = "sceHttpGetStatusCode failed";
    return false;
  }
  if (outBody) outBody->status = status;

  uint64_t contentLength = 0;
  int32_t lenType = 0;
  if (sceHttpGetResponseContentLength(h.req, &lenType, &contentLength) < 0 ||
      lenType != ORBIS_HTTP_CONTENTLEN_EXIST) {
    contentLength = 0;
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

  char buf[32 * 1024];
  uint64_t received = 0;
  bool cancel = false;
  for (;;) {
    int read = sceHttpReadData(h.req, buf, sizeof(buf));
    if (read < 0) {
      if (error) *error = "sceHttpReadData failed";
      if (f) std::fclose(f);
      return false;
    }
    if (read == 0) break;
    if (f && std::fwrite(buf, 1, (size_t)read, f) != (size_t)read) {
      if (error) *error = "disk write failed";
      std::fclose(f);
      return false;
    }
    if (outBody && !destPath) outBody->body.append(buf, (size_t)read);
    received += (uint64_t)read;
    if (progress && !progress(received, contentLength)) {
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

// PS4 Stuffentials - self updater (GitHub releases + manifest with SHA-256).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "modules/updates.h"

#include <algorithm>

#include "core/appinfo.h"
#include "core/http.h"
#include "core/json.h"
#include "core/log.h"
#include "core/sha256.h"
#include "core/util.h"
#include "core/version.h"

namespace stf {
namespace {

bool validSha256(const std::string& s) {
  if (s.size() != 64) return false;
  for (char c : s) {
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!ok) return false;
  }
  return true;
}

bool validAssetName(const std::string& name) {
  if (name.empty() || name.size() > 160) return false;
  if (!endsWith(toLower(name), kPackageAssetSuffix)) return false;
  for (char c : name) {
    if (c == '/' || c == '\\' || c == ':' || c == '"' || c == '<' || c == '>' || c == '|' ||
        (unsigned char)c < 0x20)
      return false;
  }
  return true;
}

std::string repoSlug() {
  return std::string(kRepoOwner) + "/" + kRepoName;
}

}  // namespace

UpdateService::UpdateService() = default;

UpdateManifest UpdateService::parseManifest(const std::string& body, std::string* error) {
  UpdateManifest m;
  auto fail = [&](const std::string& msg) {
    m.valid = false;
    m.error = msg;
    if (error) *error = msg;
    return m;
  };
  if (body.empty()) return fail("manifest is empty");
  if (body.size() > 256 * 1024) return fail("manifest is unreasonably large");
  Json j;
  std::string perr;
  if (!Json::parse(body, &perr).isObject()) {
    return fail("manifest is not a JSON object: " + perr);
  }
  j = Json::parse(body, &perr);

  m.app = j.str("app");
  m.repo = j.str("repo");
  m.version = j.str("version");
  m.tag = j.str("tag");
  m.asset = j.str("asset");
  m.sha256 = toLower(j.str("sha256"));
  m.minVersion = j.str("min_version");
  m.notes = j.str("notes");
  double sizeNum = j.num("size", 0);

  if (m.app != kAppIdentifier) return fail("manifest is for a different app: '" + m.app + "'");
  if (toLower(m.repo) != toLower(repoSlug())) return fail("manifest is for a different repository: '" + m.repo + "'");
  Version v = Version::parse(m.version);
  if (!v.valid) return fail("manifest version is invalid");
  if (!m.tag.empty()) {
    Version tv = Version::parse(m.tag);
    if (!tv.valid || compareVersions(tv, v) != 0) return fail("manifest tag and version disagree");
  }
  if (!validAssetName(m.asset)) return fail("manifest asset must be a plain .pkg file name");
  if (!validSha256(m.sha256)) return fail("manifest sha256 is not a 64 character hex digest");
  if (sizeNum < 1024 || sizeNum > 4.0 * 1024 * 1024 * 1024) return fail("manifest size is out of range");
  m.size = (uint64_t)sizeNum;
  if (!m.minVersion.empty()) {
    Version mv = Version::parse(m.minVersion);
    if (!mv.valid) return fail("manifest min_version is invalid");
    Version installed = Version::parse(kAppVersion);
    if (compareVersions(installed, mv) < 0) {
      return fail("this build (" + std::string(kAppVersion) + ") is older than the minimum supported version " +
                  m.minVersion);
    }
  }
  m.valid = true;
  m.error.clear();
  if (error) error->clear();
  return m;
}

UpdateInfo UpdateService::check() {
  UpdateInfo info;
  info.checked = true;
  info.installedVersion = kAppVersion;

  std::vector<std::string> headers;
  headers.push_back(std::string("User-Agent: ") + kAppShortName + "/" + kAppVersion);
  headers.push_back("Accept: application/vnd.github+json");

  HttpResponse resp;
  if (!httpGet(kReleasesApiUrl, headers, resp)) {
    if (resp.status == 404) {
      info.error = "No published releases on GitHub yet (HTTP 404)";
    } else if (resp.status > 0) {
      info.error = "GitHub returned HTTP " + std::to_string(resp.status);
    } else {
      info.error = resp.error.empty() ? "could not reach GitHub" : resp.error;
    }
    logWarn("updates: %s", info.error.c_str());
    return info;
  }
  if (resp.status != 200) {
    info.error = "GitHub returned HTTP " + std::to_string(resp.status);
    return info;
  }
  std::string perr;
  Json release = Json::parse(resp.body, &perr);
  if (!release.isObject()) {
    info.error = "invalid GitHub response: " + perr;
    return info;
  }

  info.tag = release.str("tag_name");
  info.latestVersion = info.tag;
  if (!info.latestVersion.empty() && (info.latestVersion[0] == 'v' || info.latestVersion[0] == 'V'))
    info.latestVersion = info.latestVersion.substr(1);
  info.publishedAt = release.str("published_at");
  info.releasePageUrl = release.str("html_url", std::string(kRepoUrl) + "/releases");
  info.notes = release.str("body");
  if (info.notes.size() > 20000) info.notes = info.notes.substr(0, 20000);

  Version installed = Version::parse(kAppVersion);
  Version latest = Version::parse(info.latestVersion);
  if (!latest.valid) {
    info.error = "release tag is not a version: " + info.tag;
    return info;
  }
  if (compareVersions(latest, installed) <= 0) {
    info.available = false;
    return info;
  }

  // Locate the manifest and package assets from the real release payload.
  const Json& assets = release.child("assets");
  if (!assets.isArray()) {
    info.error = "release has no assets";
    return info;
  }
  std::string manifestUrl;
  std::string pkgUrl;
  uint64_t pkgApiSize = 0;
  for (const Json& asset : assets.items()) {
    std::string name = asset.str("name");
    std::string url = asset.str("browser_download_url");
    uint64_t size = (uint64_t)asset.integer("size", 0);
    if (name == kManifestAssetName) {
      manifestUrl = url;
      info.manifestName = name;
    }
    if (endsWith(toLower(name), kPackageAssetSuffix)) {
      if (pkgUrl.empty()) {
        pkgUrl = url;
        pkgApiSize = size;
        info.assetName = name;
      }
    }
  }
  if (manifestUrl.empty()) {
    info.error = std::string("release is missing ") + kManifestAssetName;
    return info;
  }
  info.manifestUrl = manifestUrl;

  HttpResponse man;
  if (!httpGet(manifestUrl, headers, man) || man.status != 200) {
    info.error = "cannot download update manifest" + (man.error.empty() ? "" : ": " + man.error);
    return info;
  }
  std::string merr;
  UpdateManifest manifest = parseManifest(man.body, &merr);
  if (!manifest.valid) {
    info.error = merr;
    return info;
  }
  info.assetName = manifest.asset;
  info.assetSize = manifest.size;
  info.sha256 = manifest.sha256;
  info.notes = manifest.notes.empty() ? info.notes : manifest.notes;
  info.latestVersion = manifest.version;
  if (!manifest.tag.empty()) info.tag = manifest.tag;

  // The manifest's file name must be present in the release, with the same size.
  bool found = false;
  for (const Json& asset : assets.items()) {
    if (asset.str("name") == manifest.asset) {
      found = true;
      info.assetUrl = asset.str("browser_download_url");
      uint64_t size = (uint64_t)asset.integer("size", 0);
      if (size != manifest.size) {
        info.error = "asset size in manifest does not match GitHub (" + std::to_string(manifest.size) + " vs " +
                     std::to_string(size) + ")";
        return info;
      }
      break;
    }
  }
  if (!found || info.assetUrl.empty()) {
    info.error = "manifest names a package that the release does not contain";
    return info;
  }
  (void)pkgUrl;
  (void)pkgApiSize;

  Version manifestVersion = Version::parse(manifest.version);
  if (compareVersions(manifestVersion, installed) <= 0) {
    info.available = false;
    return info;
  }
  info.available = true;
  logInfo("updates: %s available (installed %s)", info.latestVersion.c_str(), kAppVersion);
  return info;
}

UpdateResult UpdateService::download(const UpdateInfo& info,
                                     const std::function<bool(uint64_t, uint64_t)>& progress) {
  UpdateResult result;
  if (!info.available) {
    result.error = "no update available";
    return result;
  }
  std::string err;
  if (!isValidHttpsUrl(info.assetUrl, &err)) {
    result.error = "asset URL is not https: " + err;
    return result;
  }
  if (info.assetName.find('/') != std::string::npos || info.assetName.find('\\') != std::string::npos) {
    result.error = "asset name is unsafe";
    return result;
  }
  if (updateDir_.empty()) {
    result.error = "update directory is not configured";
    return result;
  }
  if (!ensureDir(updateDir_)) {
    result.error = "cannot create " + updateDir_;
    return result;
  }
  std::string dest = path::join(updateDir_, info.assetName);
  std::string tmp = dest + ".part";
  removeFile(tmp);
  std::string dlError;
  auto cb = [&](uint64_t got, uint64_t total) {
    if (total > 0 && info.assetSize > 0 && total != info.assetSize) {
      // Servers may report chunked sizes; accept but remember.
    }
    return progress ? progress(got, total) : true;
  };
  if (!httpDownload(info.assetUrl, tmp, cb, &dlError)) {
    removeFile(tmp);
    result.error = dlError.empty() ? "download failed" : dlError;
    return result;
  }
  uint64_t size = fileSize(tmp);
  if (size != info.assetSize) {
    removeFile(tmp);
    result.error = "downloaded size mismatch (expected " + std::to_string(info.assetSize) + ", got " +
                   std::to_string(size) + ")";
    return result;
  }
  std::string digest = Sha256::hashFile(tmp);
  if (toLower(digest) != info.sha256) {
    removeFile(tmp);
    result.error = "SHA-256 mismatch: package rejected";
    logError("updates: checksum mismatch for %s", info.assetName.c_str());
    return result;
  }
  if (!renamePath(tmp, dest)) {
    removeFile(tmp);
    result.error = "cannot finalise package on disk";
    return result;
  }
  result.ok = true;
  result.savedPath = dest;
  result.sha256 = digest;
  result.bytes = size;

  Json record = Json::object();
  record["app"] = kAppIdentifier;
  record["version"] = info.latestVersion;
  record["tag"] = info.tag;
  record["asset"] = info.assetName;
  record["size"] = (double)size;
  record["sha256"] = digest;
  record["verifiedAt"] = (double)nowUnix();
  record["installedVersion"] = kAppVersion;
  record.saveFile(path::join(updateDir_, "verified-update.json"), 2);

  logInfo("updates: verified %s (%s)", dest.c_str(), formatBytes(size).c_str());
  return result;
}

std::string updateInstallNote(const UpdateInfo& info, const UpdateResult& result) {
  if (!result.ok) return result.error.empty() ? "Update did not complete." : result.error;
  std::string note =
      "Package verified and saved to:\n" + result.savedPath + "\n\n" +
      "SHA-256 matches the manifest (" + result.sha256.substr(0, 16) + "...).\n\n" +
      "Stuffentials never installs packages on its own. Install the .pkg with your usual package "
      "installer, then start the app again. Your settings, downloads and bookmarks are kept in "
      "/data/Stuffentials and are not removed by the update.";
  (void)info;
  return note;
}

}  // namespace stf

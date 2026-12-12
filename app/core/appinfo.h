// PS4 Stuffentials - application identity and build metadata.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>

namespace stf {

constexpr const char* kAppName = "PS4 Stuffentials";
constexpr const char* kAppShortName = "Stuffentials";
constexpr const char* kAppVersion = "1.0.0";
constexpr const char* kAppIdentifier = "stuffentials";
constexpr const char* kAppTagline = "Everything your console should have shipped with.";

constexpr const char* kTitleId = "STUF00001";
constexpr const char* kContentId = "IV0000-STUF00001_00-STUFFENTIALS0000";

// Update source. No credentials are ever embedded: only the public repository.
constexpr const char* kRepoOwner = "underscore111a";
constexpr const char* kRepoName = "PS4-Stuffentials";
constexpr const char* kRepoBranch = "main";
constexpr const char* kReleasesApiUrl =
    "https://api.github.com/repos/underscore111a/PS4-Stuffentials/releases/latest";
constexpr const char* kRepoUrl = "https://github.com/underscore111a/PS4-Stuffentials";
constexpr const char* kManifestAssetName = "Stuffentials-update.json";
constexpr const char* kPackageAssetSuffix = ".pkg";
constexpr const char* kCallbackProtocol = "stuffentials://update";

// Optional browser handoff: an already installed, authorised homebrew browser
// can take over when the user asks for the full desktop web experience.
constexpr const char* kOrbisWebTitleId = "ORBISWEB1";

const char* buildStamp();
const char* buildConfigName();

}  // namespace stf

// PS4 Stuffentials - platform abstraction (window, input, audio, time, system).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace stf {

enum class Button {
  Up, Down, Left, Right,
  Cross, Circle, Square, Triangle,
  L1, R1, L2, R2, L3, R3,
  Options, Share, Touchpad, Ps,
  Count
};

struct InputFrame {
  bool held[(int)Button::Count] = {};
  bool pressed[(int)Button::Count] = {};

  float axisX = 0, axisY = 0;      // left stick, -1..1
  float axisRX = 0, axisRY = 0;    // right stick

  float mouseX = 0, mouseY = 0;
  bool mouseDown = false;
  bool mouseClicked = false;
  float wheel = 0;

  std::string text;                // printable characters typed this frame
  bool backspace = false;
  bool enter = false;
  bool quit = false;

  bool heldBtn(Button b) const { return held[(int)b]; }
  bool pressedBtn(Button b) const { return pressed[(int)b]; }
};

namespace platform {

struct TimeInfo {
  int year = 1970, month = 1, day = 1;
  int hour = 0, minute = 0, second = 0;
  bool valid = false;
};

struct NetInfo {
  bool available = false;      // API reachable
  bool connected = false;
  std::string connectionType;  // "Wi-Fi", "Ethernet", "Unknown"
  std::string ip, netmask, gateway, dns1, dns2, ssid, mac;
  int signalPercent = -1;
  int mtu = 0;
};

struct SysInfo {
  std::string consoleName;
  std::string firmware;
  std::string cpuMode;
  std::string storagePath;
  uint64_t storageFree = 0;
  uint64_t storageTotal = 0;
  uint64_t memoryTotal = 0;
  int appUptimeSec = 0;
  bool storageValid = false;
  bool memoryValid = false;
};

bool init(int width, int height, const char* title, std::string* error);
void shutdown();
void present(const uint32_t* argbPixels, int width, int height);
// Fills input for this frame. Returns false when the app must exit.
bool poll(InputFrame& input);
double nowSeconds();
void sleepMs(int ms);
std::string clipboardText();  // empty when unsupported

TimeInfo localTime();
SysInfo sysInfo();
NetInfo netInfo();
// Resolves a hostname to an IPv4/IPv6 string. Returns false on failure.
bool resolveHost(const std::string& host, std::string& outAddress, std::string* error);
// Human readable dump of the active video output (used by System page).
std::string videoInfo();

std::string exeDir();
std::string assetsDir();
std::string dataDir();
std::string downloadsDir();
std::string updatesDir();
std::string cacheDir();
void logLine(const char* line);

bool launchApp(const std::string& titleId, std::string* error);
bool appInstalled(const std::string& titleId);

// Audio output. The mixer callback runs on the audio thread and must fill
// `frames` stereo float samples in [-1, 1].
using AudioCallback = std::function<void(float* stereo, int frames)>;
bool audioStart(int sampleRate, AudioCallback cb);
void audioStop();
void audioSetPaused(bool paused);

bool keyboardPresent();
void setLightbar(uint8_t r, uint8_t g, uint8_t b);

}  // namespace platform
}  // namespace stf

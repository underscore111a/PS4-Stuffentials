// PS4 Stuffentials - SDL2 platform backend (video, audio, input, time).
// PS4 specifics: scePad input, sceRtc clock, sceNetCtl/sys services, app launch.
// Host specifics: Win32 system/network info; SDL desktop window.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform/platform.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <SDL.h>

#ifdef STF_PS4
#include <orbis/libkernel.h>
#include <orbis/Net.h>
#include <orbis/NetCtl.h>
#include <orbis/Pad.h>
#include <orbis/Rtc.h>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/AppInstUtil.h>
#include <sys/statvfs.h>
#else
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#endif

#include "core/log.h"
#include "core/util.h"

namespace stf {
namespace platform {
namespace {

SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
SDL_Texture* g_texture = nullptr;
int g_width = 0, g_height = 0;

AudioCallback g_audioCb;
SDL_AudioDeviceID g_audioDev = 0;

std::vector<SDL_GameController*> g_controllers;
bool g_kbdHeld[(int)Button::Count] = {};

uint32_t g_prevPadBits = 0;
int g_padHandle = -1;
int g_userId = -1;
#ifdef STF_PS4
bool g_netCtlReady = false;
#endif

void SDLCALL audioRoute(void* userdata, Uint8* stream, int len) {
  (void)userdata;
  if (!g_audioCb) {
    std::memset(stream, 0, len);
    return;
  }
  g_audioCb(reinterpret_cast<float*>(stream), len / (int)(2 * sizeof(float)));
}

Button mapControllerButton(Uint8 b) {
  switch (b) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return Button::Up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Button::Down;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Button::Left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Button::Right;
    case SDL_CONTROLLER_BUTTON_A: return Button::Cross;
    case SDL_CONTROLLER_BUTTON_B: return Button::Circle;
    case SDL_CONTROLLER_BUTTON_X: return Button::Square;
    case SDL_CONTROLLER_BUTTON_Y: return Button::Triangle;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Button::L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Button::R1;
    case SDL_CONTROLLER_BUTTON_START: return Button::Options;
    case SDL_CONTROLLER_BUTTON_BACK: return Button::Share;
#if SDL_VERSION_ATLEAST(2, 0, 14)
    case SDL_CONTROLLER_BUTTON_TOUCHPAD: return Button::Touchpad;
#endif
    case SDL_CONTROLLER_BUTTON_GUIDE: return Button::Ps;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return Button::L3;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return Button::R3;
    default: return Button::Count;
  }
}

void pressButton(InputFrame& in, Button b) {
  if (b == Button::Count) return;
  in.pressed[(int)b] = true;
  in.held[(int)b] = true;
}

// Edge detect helper: pressed only on transition from the previous frame.
void applyPadBits(InputFrame& in, uint32_t bits) {
  struct Map { uint32_t bit; Button btn; };
  static const Map maps[] = {
    {0x0010, Button::Up},    {0x0040, Button::Down},
    {0x0080, Button::Left},  {0x0020, Button::Right},
    {0x4000, Button::Cross}, {0x2000, Button::Circle},
    {0x8000, Button::Square},{0x1000, Button::Triangle},
    {0x0400, Button::L1},    {0x0800, Button::R1},
    {0x0100, Button::L2},    {0x0200, Button::R2},
    {0x0002, Button::L3},    {0x0004, Button::R3},
    {0x0008, Button::Options},
    {0x100000, Button::Touchpad},
  };
  for (const Map& m : maps) {
    bool now = (bits & m.bit) != 0;
    in.held[(int)m.btn] = now;
    if (now && !(g_prevPadBits & m.bit)) in.pressed[(int)m.btn] = true;
  }
  g_prevPadBits = bits;
}

#ifdef STF_PS4
const char* sysmoduleLoadFail = nullptr;

bool loadInternal(uint32_t id) {
  if ((int32_t)sceSysmoduleLoadModuleInternal(static_cast<OrbisSysModuleInternal>(id)) < 0) return false;
  return true;
}
#endif

}  // namespace

bool init(int width, int height, const char* title, std::string* error) {
  g_width = width;
  g_height = height;

#ifdef STF_PS4
  if (!loadInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE)) {
    if (error) *error = "sceSysmodule: UserService failed";
    return false;
  }
  if (!loadInternal(ORBIS_SYSMODULE_INTERNAL_PAD)) {
    if (error) *error = "sceSysmodule: Pad failed";
    return false;
  }
  if (!loadInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE)) {
    if (error) *error = "sceSysmodule: SystemService failed";
    return false;
  }
  // Loading UserService only makes its exports available.  It must also be
  // initialised before asking for the active user; otherwise scePadOpen gets
  // ORBIS_USER_SERVICE_USER_ID_INVALID and no controller can ever open.
  OrbisUserServiceInitializeParams userParams{};
  // Use the platform's normal priority.  A null parameter block is accepted
  // by some firmwares but can leave the user-service worker unconfigured,
  // producing late or missing controller reads.
  userParams.priority = ORBIS_KERNEL_PRIO_FIFO_NORMAL;
  if (sceUserServiceInitialize(&userParams) < 0) {
    if (error) *error = "sceUserServiceInitialize failed";
    return false;
  }
  if (sceUserServiceGetInitialUser(&g_userId) < 0 || g_userId < 0) {
    if (error) *error = "No signed-in PS4 user is available for controller input";
    return false;
  }
  // The Pad PRX has process-local state. Loading it is not enough: it must
  // be initialised before scePadOpen, otherwise opening a DS4 always fails.
  if (scePadInit() < 0) {
    if (error) *error = "scePadInit failed";
    return false;
  }
  // NetCtl is used by the Network section.  Initialise it once during app
  // startup rather than reinitialising the PS4 service on every screen visit.
  if (loadInternal(ORBIS_SYSMODULE_INTERNAL_NETCTL) && sceNetCtlInit() == 0) {
    g_netCtlReady = true;
  } else {
    logWarn("platform: NetCtl unavailable; network details are disabled");
  }
  // AppInstUtil is optional (OrbisWeb detection).  Do not call into its
  // export table when the PRX is unavailable: on some firmware versions that
  // is an immediate process crash rather than a normal error return.
  if (loadInternal(ORBIS_SYSMODULE_INTERNAL_APP_INST_UTIL)) {
    sceAppInstUtilInitialize();
  } else {
    logWarn("platform: AppInstUtil unavailable; app detection is disabled");
  }

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
    if (error) *error = std::string("SDL_Init: ") + SDL_GetError();
    return false;
  }
  g_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              width, height, SDL_WINDOW_SHOWN);
#else
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
    if (error) *error = std::string("SDL_Init: ") + SDL_GetError();
    return false;
  }
  SDL_StartTextInput();
  g_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              width * 2 / 3, height * 2 / 3,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
#endif

  if (!g_window) {
    if (error) *error = std::string("SDL_CreateWindow: ") + SDL_GetError();
    return false;
  }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "best");
  g_renderer = SDL_CreateRenderer(g_window, -1, 0);
  if (!g_renderer) {
    if (error) *error = std::string("SDL_CreateRenderer: ") + SDL_GetError();
    return false;
  }
  SDL_RenderSetLogicalSize(g_renderer, width, height);
  g_texture = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ARGB8888,
                                SDL_TEXTUREACCESS_STREAMING, width, height);
  if (!g_texture) {
    if (error) *error = std::string("SDL_CreateTexture: ") + SDL_GetError();
    return false;
  }

#ifdef STF_PS4
  g_padHandle = scePadOpen(g_userId, ORBIS_PAD_PORT_TYPE_STANDARD, 0, nullptr);
  if (g_padHandle < 0) {
    // Non-fatal: app still runs; we retry each poll (pad may connect later).
    g_padHandle = -1;
  }
  OrbisPadColor col{64, 130, 255, 255};
  if (g_padHandle >= 0) scePadSetLightBar(g_padHandle, &col);
  logInfo("platform: PS4 init ok (pad handle %d, user %d)", g_padHandle, g_userId);
#else
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    if (SDL_IsGameController(i)) {
      SDL_GameController* gc = SDL_GameControllerOpen(i);
      if (gc) g_controllers.push_back(gc);
    }
  }
  logInfo("platform: host init ok (%d controllers)", (int)g_controllers.size());
#endif
  return true;
}

void shutdown() {
#ifdef STF_PS4
  if (g_padHandle >= 0) {
    scePadClose(g_padHandle);
    g_padHandle = -1;
  }
#else
  for (SDL_GameController* gc : g_controllers) SDL_GameControllerClose(gc);
  g_controllers.clear();
#endif
  if (g_texture) { SDL_DestroyTexture(g_texture); g_texture = nullptr; }
  if (g_renderer) { SDL_DestroyRenderer(g_renderer); g_renderer = nullptr; }
  if (g_window) { SDL_DestroyWindow(g_window); g_window = nullptr; }
  SDL_Quit();
}

void present(const uint32_t* argbPixels, int width, int height) {
  if (!g_renderer || !g_texture) return;
  SDL_UpdateTexture(g_texture, nullptr, argbPixels, width * sizeof(uint32_t));
  SDL_RenderClear(g_renderer);
  SDL_RenderCopy(g_renderer, g_texture, nullptr, nullptr);
  SDL_RenderPresent(g_renderer);
}

bool poll(InputFrame& in) {
  in = InputFrame();
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
#ifdef STF_PS4
    if (e.type == SDL_QUIT) in.quit = true;
#else
    if (e.type == SDL_QUIT) { in.quit = true; continue; }
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE) {
      in.quit = true;
      continue;
    }

    // SDL >= 2.0.18 scales mouse coordinates into the renderer's logical
    // (1920x1080) space automatically when SDL_RenderSetLogicalSize is set.
    if (e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN ||
        e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEWHEEL) {
      if (e.type == SDL_MOUSEMOTION) {
        in.mouseX = (float)e.motion.x;
        in.mouseY = (float)e.motion.y;
      } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        in.mouseDown = true;
        in.mouseClicked = true;
        in.mouseX = (float)e.button.x;
        in.mouseY = (float)e.button.y;
      } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        in.mouseDown = false;
      } else if (e.type == SDL_MOUSEWHEEL) {
        in.wheel = (float)e.wheel.preciseY;
      }
    }
    if (e.type == SDL_TEXTINPUT) {
      in.text += e.text.text;
    }
    if (e.type == SDL_KEYDOWN) {
      SDL_Keycode k = e.key.keysym.sym;
      Button b = Button::Count;
      switch (k) {
        case SDLK_UP: b = Button::Up; break;
        case SDLK_DOWN: b = Button::Down; break;
        case SDLK_LEFT: b = Button::Left; break;
        case SDLK_RIGHT: b = Button::Right; break;
        case SDLK_RETURN: case SDLK_KP_ENTER: b = Button::Cross; in.enter = true; break;
        case SDLK_ESCAPE: b = Button::Circle; break;
        case SDLK_BACKSPACE: in.backspace = true; break;
        case SDLK_PAGEUP: b = Button::L1; break;
        case SDLK_PAGEDOWN: b = Button::R1; break;
        case SDLK_F1: b = Button::Square; break;
        case SDLK_F2: b = Button::Triangle; break;
        case SDLK_F4: b = Button::Options; break;
        case SDLK_F12: b = Button::Ps; break;
        default: break;
      }
      if (b != Button::Count && !g_kbdHeld[(int)b]) {
        in.pressed[(int)b] = true;
        g_kbdHeld[(int)b] = true;
      }
    }
    if (e.type == SDL_KEYUP) {
      SDL_Keycode k = e.key.keysym.sym;
      Button b = Button::Count;
      switch (k) {
        case SDLK_UP: b = Button::Up; break;
        case SDLK_DOWN: b = Button::Down; break;
        case SDLK_LEFT: b = Button::Left; break;
        case SDLK_RIGHT: b = Button::Right; break;
        case SDLK_RETURN: case SDLK_KP_ENTER: b = Button::Cross; break;
        case SDLK_ESCAPE: b = Button::Circle; break;
        case SDLK_PAGEUP: b = Button::L1; break;
        case SDLK_PAGEDOWN: b = Button::R1; break;
        case SDLK_F1: b = Button::Square; break;
        case SDLK_F2: b = Button::Triangle; break;
        case SDLK_F4: b = Button::Options; break;
        case SDLK_F12: b = Button::Ps; break;
        default: break;
      }
      if (b != Button::Count) g_kbdHeld[(int)b] = false;
    }
    if (e.type == SDL_CONTROLLERDEVICEADDED) {
      SDL_GameController* gc = SDL_GameControllerOpen(e.cdevice.which);
      if (gc) g_controllers.push_back(gc);
    }
    if (e.type == SDL_CONTROLLERBUTTONDOWN) {
      pressButton(in, mapControllerButton(e.cbutton.button));
    }
    if (e.type == SDL_CONTROLLERBUTTONUP) {
      Button b = mapControllerButton(e.cbutton.button);
      if (b != Button::Count) in.held[(int)b] = false;
    }
#endif
  }

#ifndef STF_PS4
  // Rebuild held controller state from live controllers each frame.
  for (SDL_GameController* gc : g_controllers) {
    if (!gc) continue;
    const struct { SDL_GameControllerButton b; Button btn; } held[] = {
      {SDL_CONTROLLER_BUTTON_DPAD_UP, Button::Up},
      {SDL_CONTROLLER_BUTTON_DPAD_DOWN, Button::Down},
      {SDL_CONTROLLER_BUTTON_DPAD_LEFT, Button::Left},
      {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, Button::Right},
      {SDL_CONTROLLER_BUTTON_A, Button::Cross},
      {SDL_CONTROLLER_BUTTON_B, Button::Circle},
      {SDL_CONTROLLER_BUTTON_X, Button::Square},
      {SDL_CONTROLLER_BUTTON_Y, Button::Triangle},
      {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, Button::L1},
      {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, Button::R1},
      {SDL_CONTROLLER_BUTTON_START, Button::Options},
      {SDL_CONTROLLER_BUTTON_BACK, Button::Share},
    };
    for (const auto& h : held) {
      if (SDL_GameControllerGetButton(gc, h.b)) in.held[(int)h.btn] = true;
    }
    Sint16 lx = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
    Sint16 ly = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
    Sint16 rx = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTX);
    Sint16 ry = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTY);
    in.axisX = std::abs(lx) > 6000 ? lx / 32767.f : 0;
    in.axisY = std::abs(ly) > 6000 ? ly / 32767.f : 0;
    in.axisRX = std::abs(rx) > 6000 ? rx / 32767.f : 0;
    in.axisRY = std::abs(ry) > 6000 ? ry / 32767.f : 0;
  }
  // Keyboard held state persists until keyup.
  for (int i = 0; i < (int)Button::Count; i++) {
    if (g_kbdHeld[i]) in.held[i] = true;
  }
#endif

#ifdef STF_PS4
  if (g_padHandle < 0) {
    g_padHandle = scePadOpen(g_userId, ORBIS_PAD_PORT_TYPE_STANDARD, 0, nullptr);
  }
  if (g_padHandle >= 0) {
    OrbisPadData data{};
    if (scePadReadState(g_padHandle, &data) == 0 && data.connected) {
      applyPadBits(in, data.buttons);
      in.axisX = std::abs((int)data.leftStick.x - 128) > 24
                     ? ((int)data.leftStick.x - 128) / 128.f : 0;
      in.axisY = std::abs((int)data.leftStick.y - 128) > 24
                     ? ((int)data.leftStick.y - 128) / 128.f : 0;
      in.axisRX = std::abs((int)data.rightStick.x - 128) > 24
                      ? ((int)data.rightStick.x - 128) / 128.f : 0;
      in.axisRY = std::abs((int)data.rightStick.y - 128) > 24
                      ? ((int)data.rightStick.y - 128) / 128.f : 0;
    } else {
      // Avoid retaining a button press while a controller is disconnected.
      g_prevPadBits = 0;
    }
  }
#endif

  // Stick-as-dpad convenience for focus navigation.
  if (in.axisY < -0.55f) pressButton(in, Button::Up);
  if (in.axisY > 0.55f) pressButton(in, Button::Down);
  if (in.axisX < -0.55f) pressButton(in, Button::Left);
  if (in.axisX > 0.55f) pressButton(in, Button::Right);

  // Text input should not double-fire navigation keys.
  if (!in.text.empty()) in.enter = false;

  return !in.quit;
}

double nowSeconds() {
  static uint64_t freq = SDL_GetPerformanceFrequency();
  return (double)SDL_GetPerformanceCounter() / (double)freq;
}

void sleepMs(int ms) { SDL_Delay(ms); }

std::string clipboardText() {
  char* t = SDL_GetClipboardText();
  std::string out = t ? t : "";
  SDL_free(t);
  return out;
}

TimeInfo localTime() {
  TimeInfo t;
#ifdef STF_PS4
  TimeTable tt{};
  if (sceRtcGetCurrentClockLocalTime(&tt) == 0) {
    t.year = tt.year; t.month = tt.month; t.day = tt.day;
    t.hour = tt.hour; t.minute = tt.minute; t.second = tt.second;
    t.valid = true;
  }
#else
  time_t now = time(nullptr);
  struct tm lt{};
#ifdef _WIN32
  localtime_s(&lt, &now);
#else
  localtime_r(&now, &lt);
#endif
  t.year = lt.tm_year + 1900; t.month = lt.tm_mon + 1; t.day = lt.tm_mday;
  t.hour = lt.tm_hour; t.minute = lt.tm_min; t.second = lt.tm_sec;
  t.valid = true;
#endif
  return t;
}

#ifdef STF_PS4

std::string videoInfo() {
  SDL_version v{};
  SDL_GetVersion(&v);
  return std::string("SDL PS4 video driver, 1920x1080 (SDL ") +
         std::to_string(v.major) + "." + std::to_string(v.minor) + "." +
         std::to_string(v.patch) + ")";
}

SysInfo sysInfo() {
  SysInfo s;
  OrbisKernelSwVersion sw{};
  if (sceKernelGetSystemSwVersion(&sw) == 0) {
    std::string v(sw.VersionString, sizeof(sw.VersionString));
    s.firmware = "Firmware " + trim(v);
  } else {
    s.firmware = "Firmware unknown";
  }
  s.cpuMode = sceKernelIsNeoMode() ? "Neo mode (PS4 Pro)" : "Base mode";
  s.consoleName = sceKernelHasNeoMode() ? "PlayStation 4" : "PlayStation 4";

  struct statvfs fs{};
  if (statvfs("/data", &fs) == 0) {
    s.storagePath = "/data";
    s.storageFree = (uint64_t)fs.f_bavail * (uint64_t)fs.f_frsize;
    s.storageTotal = (uint64_t)fs.f_blocks * (uint64_t)fs.f_frsize;
    s.storageValid = true;
  }
  // Total RAM is not exposed to apps; keep memoryValid=false and say so.
  s.memoryValid = false;
  return s;
}

NetInfo netInfo() {
  NetInfo n;
  if (!g_netCtlReady) {
    n.available = false;
    n.connectionType = "Unknown";
    return n;
  }
  n.available = true;
  OrbisNetCtlInfo info{};
  if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_DEVICE, &info) == 0) {
    // 0 = disconnected, 1 = wired, 2 = wireless (per ORBIS_NET_CTL_INFO_DEVICE docs)
    if (info.device == 1) n.connectionType = "Ethernet";
    else if (info.device == 2) { n.connectionType = "Wi-Fi"; n.connected = true; }
    else n.connectionType = "Not connected";
    if (info.device != 0) n.connected = true;
  }
  auto getStr = [&](int32_t id) {
    OrbisNetCtlInfo i{};
    if (sceNetCtlGetInfo(id, &i) == 0) return std::string(i.ip_address);
    return std::string();
  };
  n.ip = getStr(ORBIS_NET_CTL_INFO_IP_ADDRESS);
  n.netmask = getStr(ORBIS_NET_CTL_INFO_NETMASK);
  n.gateway = getStr(ORBIS_NET_CTL_INFO_DEFAULT_ROUTE);
  n.dns1 = getStr(ORBIS_NET_CTL_INFO_PRIMARY_DNS);
  n.dns2 = getStr(ORBIS_NET_CTL_INFO_SECONDARY_DNS);
  {
    OrbisNetCtlInfo i{};
    if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_SSID, &i) == 0) n.ssid = std::string(i.ssid);
  }
  {
    OrbisNetCtlInfo i{};
    if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_RSSI_PERCENTAGE, &i) == 0)
      n.signalPercent = i.rssi_percentage;
  }
  {
    OrbisNetCtlInfo i{};
    if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_ETHER_ADDR, &i) == 0) {
      char buf[24];
      std::snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
                    (unsigned char)i.ether_addr[0], (unsigned char)i.ether_addr[1],
                    (unsigned char)i.ether_addr[2], (unsigned char)i.ether_addr[3],
                    (unsigned char)i.ether_addr[4], (unsigned char)i.ether_addr[5]);
      n.mac = buf;
    }
  }
  {
    OrbisNetCtlInfo i{};
    if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_MTU, &i) == 0) n.mtu = (int)i.mtu;
  }
  return n;
}

bool resolveHost(const std::string& host, std::string& outAddress, std::string* error) {
  outAddress.clear();
  if ((int32_t)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0) {
    if (error) *error = "NET sysmodule unavailable";
    return false;
  }
  sceNetInit();
  int32_t pool = sceNetPoolCreate("stfDns", 16 * 1024, 0);
  if (pool < 0) {
    if (error) *error = "sceNetPoolCreate failed";
    return false;
  }
  OrbisNetId rid = sceNetResolverCreate("stfRes", pool, 0);
  if (rid < 0) {
    sceNetPoolDestroy(pool);
    if (error) *error = "sceNetResolverCreate failed";
    return false;
  }
  OrbisNetInAddr addr{};
  int32_t rc = sceNetResolverStartNtoa(rid, host.c_str(), &addr, 5000000, 2, 0);
  sceNetResolverDestroy(rid);
  sceNetPoolDestroy(pool);
  if (rc < 0) {
    if (error) *error = "DNS lookup failed";
    return false;
  }
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&addr.s_addr);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
  outAddress = buf;
  return true;
}

std::string exeDir() { return "/app0"; }
std::string assetsDir() { return "/app0/assets"; }
std::string dataDir() { return "/data/Stuffentials"; }
std::string downloadsDir() { return dataDir() + "/Downloads"; }
std::string updatesDir() { return dataDir() + "/Updates"; }
std::string cacheDir() { return dataDir() + "/Cache"; }

void logLine(const char* line) {
  std::puts(line);
  std::fflush(stdout);
}

bool launchApp(const std::string& titleId, std::string* error) {
  LncAppParam param{};
  param.size = sizeof(LncAppParam);
  param.user_id = (uint32_t)std::max(0, g_userId);
  param.app_opt = 0;
  param.crash_report = 0;
  int32_t r = sceLncUtilLaunchApp(titleId.c_str(), nullptr, &param);
  if (r < 0) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%08X", (uint32_t)r);
    if (error) *error = std::string("sceLncUtilLaunchApp failed (0x") + buf + ")";
    return false;
  }
  return true;
}

bool appInstalled(const std::string& titleId) {
  int32_t exists = 0;
  if (sceAppInstUtilAppExists(titleId.c_str(), &exists) < 0) return false;
  return exists != 0;
}

void setLightbar(uint8_t r, uint8_t g, uint8_t b) {
  if (g_padHandle < 0) return;
  OrbisPadColor col{r, g, b, 255};
  scePadSetLightBar(g_padHandle, &col);
}

#else  // host (Windows)

std::string videoInfo() {
  SDL_version v{};
  SDL_GetVersion(&v);
  SDL_Rect bounds{};
  int displays = SDL_GetNumVideoDisplays();
  std::string res = displays > 0 && SDL_GetDisplayBounds(0, &bounds) == 0
                        ? std::to_string(bounds.w) + "x" + std::to_string(bounds.h)
                        : "unknown";
  return std::string("SDL ") + std::to_string(v.major) + "." + std::to_string(v.minor) +
         "." + std::to_string(v.patch) + " [" + SDL_GetCurrentVideoDriver() +
         "], display " + res;
}

SysInfo sysInfo() {
  SysInfo s;
  s.consoleName = "Windows host";
  s.cpuMode = sizeof(void*) == 8 ? "x64" : "x86";
  s.firmware = "Host OS (no console firmware)";

  ULARGE_INTEGER freeBytes{}, totalBytes{};
  std::string probe = dataDir().substr(0, 3);
  if (GetDiskFreeSpaceExA(probe.c_str(), &freeBytes, &totalBytes, nullptr)) {
    s.storageFree = freeBytes.QuadPart;
    s.storageTotal = totalBytes.QuadPart;
    s.storageValid = true;
    s.storagePath = probe;
  }

  MEMORYSTATUSEX ms{};
  ms.dwLength = sizeof(ms);
  if (GlobalMemoryStatusEx(&ms)) {
    s.memoryTotal = ms.ullTotalPhys;
    s.memoryValid = true;
  }
  return s;
}

NetInfo netInfo() {
  NetInfo n;
  n.connectionType = "Unknown";

  WSADATA wsa{};
  bool wsaOk = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);

  ULONG bufLen = 16 * 1024;
  std::vector<uint8_t> buf(bufLen);
  auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
  ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST |
                GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
  if (GetAdaptersAddresses(AF_INET, flags, nullptr, addrs, &bufLen) == ERROR_BUFFER_OVERFLOW) {
    buf.resize(bufLen);
    addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
  }
  if (GetAdaptersAddresses(AF_INET, flags, nullptr, addrs, &bufLen) == NO_ERROR) {
    n.available = true;
    const IP_ADAPTER_ADDRESSES* best = nullptr;
    for (auto* a = addrs; a; a = a->Next) {
      if (a->OperStatus != IfOperStatusUp) continue;
      if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || a->IfType == IF_TYPE_TUNNEL) continue;
      if (!a->FirstUnicastAddress) continue;
      char ip[64] = {};
      getnameinfo(a->FirstUnicastAddress->Address.lpSockaddr,
                  a->FirstUnicastAddress->Address.iSockaddrLength, ip, sizeof(ip),
                  nullptr, 0, NI_NUMERICHOST);
      if (ip[0] == '\0') continue;
      // Prefer an adapter with a default gateway and non-APIPA address.
      bool isApipa = std::strncmp(ip, "169.254.", 8) == 0;
      if (a->FirstGatewayAddress && !isApipa) {
        best = a;
        break;
      }
      if (!best && !isApipa) best = a;
      if (!best) best = a;
    }
    if (best) {
      char ip[64] = {}, gw[64] = {}, mask[64] = {}, mac[32] = {};
      if (best->FirstUnicastAddress) {
        getnameinfo(best->FirstUnicastAddress->Address.lpSockaddr,
                    best->FirstUnicastAddress->Address.iSockaddrLength, ip, sizeof(ip),
                    nullptr, 0, NI_NUMERICHOST);
        int prefix = best->FirstUnicastAddress->OnLinkPrefixLength;
        uint32_t m = prefix <= 0 || prefix > 32 ? 0 : (~0u << (32 - prefix));
        std::snprintf(mask, sizeof(mask), "%u.%u.%u.%u", (m >> 24) & 255,
                      (m >> 16) & 255, (m >> 8) & 255, m & 255);
      }
      if (best->FirstGatewayAddress) {
        getnameinfo(best->FirstGatewayAddress->Address.lpSockaddr,
                    best->FirstGatewayAddress->Address.iSockaddrLength, gw, sizeof(gw),
                    nullptr, 0, NI_NUMERICHOST);
      }
      std::snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                    best->PhysicalAddress[0], best->PhysicalAddress[1],
                    best->PhysicalAddress[2], best->PhysicalAddress[3],
                    best->PhysicalAddress[4], best->PhysicalAddress[5]);

      n.ip = ip;
      n.gateway = gw;
      n.netmask = mask;
      n.mac = mac;
      n.mtu = (int)best->Mtu;
      n.connectionType =
          best->IfType == IF_TYPE_IEEE80211 ? "Wi-Fi"
          : best->IfType == IF_TYPE_ETHERNET_CSMACD ? "Ethernet" : "Other";
      n.connected = !n.ip.empty();
    }
  }
  if (wsaOk) WSACleanup();

  // DNS servers via GetNetworkParams.
  FIXED_INFO* fi = nullptr;
  ULONG fl = sizeof(FIXED_INFO);
  std::vector<uint8_t> fbuf(fl);
  fi = reinterpret_cast<FIXED_INFO*>(fbuf.data());
  if (GetNetworkParams(fi, &fl) == ERROR_BUFFER_OVERFLOW) {
    fbuf.resize(fl);
    fi = reinterpret_cast<FIXED_INFO*>(fbuf.data());
    if (GetNetworkParams(fi, &fl) == NO_ERROR) {
      n.dns1 = fi->DnsServerList.IpAddress.String;
      if (fi->DnsServerList.Next) n.dns2 = fi->DnsServerList.Next->IpAddress.String;
    }
  } else if (GetNetworkParams(fi, &fl) == NO_ERROR) {
    n.dns1 = fi->DnsServerList.IpAddress.String;
  }
  return n;
}

bool resolveHost(const std::string& host, std::string& outAddress, std::string* error) {
  outAddress.clear();
  WSADATA wsa{};
  bool wsaOk = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
  struct addrinfo hints{}, *res = nullptr;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  int rc = getaddrinfo(host.c_str(), "443", &hints, &res);
  if (rc != 0 || !res) {
    if (error) *error = "DNS lookup failed (" + std::to_string(rc) + ")";
    if (wsaOk) WSACleanup();
    return false;
  }
  char buf[64] = {};
  getnameinfo(res->ai_addr, (socklen_t)res->ai_addrlen, buf, sizeof(buf), nullptr, 0, NI_NUMERICHOST);
  freeaddrinfo(res);
  if (wsaOk) WSACleanup();
  outAddress = buf;
  if (outAddress.empty()) {
    if (error) *error = "no address returned";
    return false;
  }
  return true;
}

std::string exeDir() {
  char path[MAX_PATH]{};
  GetModuleFileNameA(nullptr, path, MAX_PATH);
  std::string p = path;
  size_t slash = p.find_last_of("\\/");
  return slash == std::string::npos ? "." : p.substr(0, slash);
}
std::string assetsDir() { return exeDir() + "/assets"; }
std::string dataDir() { return exeDir() + "/data"; }
std::string downloadsDir() { return dataDir() + "/Downloads"; }
std::string updatesDir() { return dataDir() + "/Updates"; }
std::string cacheDir() { return dataDir() + "/Cache"; }

void logLine(const char* line) {
  OutputDebugStringA(line);
  OutputDebugStringA("\n");
  std::puts(line);
}

bool launchApp(const std::string& titleId, std::string* error) {
  (void)titleId;
  if (error) *error = "Launching other applications is only supported on PS4.";
  return false;
}

bool appInstalled(const std::string&) { return false; }

void setLightbar(uint8_t, uint8_t, uint8_t) {}

#endif

bool audioStart(int sampleRate, AudioCallback cb) {
  SDL_AudioSpec want{}, have{};
  want.freq = sampleRate;
  want.format = AUDIO_F32SYS;
  want.channels = 2;
  want.samples = 1024;
  want.callback = audioRoute;
  g_audioCb = std::move(cb);
  g_audioDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (g_audioDev == 0) return false;
  SDL_PauseAudioDevice(g_audioDev, 0);
  return true;
}

void audioStop() {
  if (g_audioDev) {
    SDL_PauseAudioDevice(g_audioDev, 1);
    SDL_CloseAudioDevice(g_audioDev);
    g_audioDev = 0;
  }
  g_audioCb = nullptr;
}

void audioSetPaused(bool paused) {
  if (g_audioDev) SDL_PauseAudioDevice(g_audioDev, paused ? 1 : 0);
}

bool keyboardPresent() {
#ifdef STF_PS4
  return false;  // USB keyboard detection not wired; DS4/IME path only.
#else
  return true;
#endif
}

}  // namespace platform
}  // namespace stf

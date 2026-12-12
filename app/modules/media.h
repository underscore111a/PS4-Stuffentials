// PS4 Stuffentials - audio mixer, decoders and video/image playback.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/image.h"

namespace stf {

enum class MediaKind { None, Audio, Video, Image };

MediaKind mediaKindFor(const std::string& path);

// Audio engine: decodes music and background music with miniaudio and mixes
// them into one lock-free ring buffer that the platform audio thread drains.
class AudioEngine {
 public:
  bool init(int sampleRate = 48000);
  void shutdown();

  bool playMedia(const std::string& path, std::string* error);
  void stopMedia();
  void togglePause();
  void setPaused(bool paused);
  bool paused() const { return paused_.load(); }
  bool hasMedia() const { return mediaOpen_.load(); }
  bool mediaPlaying() const { return mediaOpen_.load() && !paused_.load() && !mediaEnded_.load(); }
  bool mediaEnded() const { return mediaEnded_.load(); }
  bool seekMedia(double seconds);
  double mediaDuration() const { return mediaDuration_.load(); }
  double mediaPosition() const;
  void setMediaVolume(float v) { mediaVolume_.store(clamp01(v)); }
  float mediaVolume() const { return mediaVolume_.load(); }
  std::string mediaPath() const;
  // Peak level of the current block, 0..1 (drives the visualiser).
  float level() const { return level_.load(); }

  // Background music.
  bool loadBackground(const std::string& path, std::string* error);
  void setBackgroundEnabled(bool on);
  bool backgroundEnabled() const { return bgmEnabled_.load(); }
  void setBackgroundVolume(float v) { bgmVolume_.store(clamp01(v)); }
  float backgroundVolume() const { return bgmVolume_.load(); }
  bool backgroundAvailable() const { return bgmAvailable_.load(); }
  std::string backgroundPath() const;
  void setDuckWhilePlaying(bool on) { duck_.store(on); }

  // Called from the main loop: decodes ahead and mixes.
  void pump();
  // Audio thread: fills interleaved stereo float samples.
  void render(float* out, int frames);

  const std::string& lastError() const { return lastError_; }

 private:
  static float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
  struct Decoder;
  Decoder* media_ = nullptr;
  Decoder* bgm_ = nullptr;
  std::string mediaPath_, bgmPath_;
  std::string lastError_;

  static constexpr int kRingFrames = 48000;
  std::vector<float> mediaRing_;
  std::vector<float> bgmRing_;
  std::atomic<uint32_t> mediaW_{0}, mediaR_{0}, bgmW_{0}, bgmR_{0};
  std::atomic<bool> mediaFlush_{false}, bgmFlush_{false};

  std::atomic<bool> mediaOpen_{false};
  std::atomic<bool> mediaEnded_{false};
  std::atomic<bool> paused_{false};
  std::atomic<double> mediaDuration_{0.0};
  std::atomic<float> mediaVolume_{0.9f};
  std::atomic<float> bgmVolume_{0.45f};
  std::atomic<bool> bgmEnabled_{true};
  std::atomic<bool> bgmAvailable_{false};
  std::atomic<bool> duck_{true};
  std::atomic<float> level_{0.f};
  std::atomic<float> mediaGainTarget_{0.f};
  std::atomic<float> bgmGainTarget_{0.f};
  std::atomic<uint64_t> mediaPlayedFrames_{0};
  std::atomic<uint64_t> mediaSeekBase_{0};
  // Audio-thread-only mixer state.  The main loop publishes only the atomic
  // targets above; keeping these exclusively in render() avoids a data race
  // with SDL's callback thread.
  float bgmGainSmoothed_ = 0.f;
  float mediaGainSmoothed_ = 0.f;
  bool initialized_ = false;
  bool bgmWasPlaying_ = false;
};

// Minimal MJPEG (.mjpg/.mjpeg) and still-image viewer.
class VideoPlayer {
 public:
  bool open(const std::string& path, std::string* error);
  void close();
  bool isOpen() const { return !frames_.empty(); }
  bool isStillImage() const { return still_; }
  double duration() const { return duration_; }
  double position() const { return position_; }
  void seek(double seconds);
  // Advances playback using `dt` seconds and refreshes the current frame.
  void update(double dt);
  void setPaused(bool p) { paused_ = p; }
  bool paused() const { return paused_; }
  void setVolumeHint(float) {}
  const Bitmap& frame() const { return current_; }
  int width() const { return width_; }
  int height() const { return height_; }
  const std::string& path() const { return path_; }
  // Subtitle support (SRT sidecar).
  bool loadSubtitles(const std::string& path);
  std::string subtitleAt(double seconds) const;
  bool hasSubtitles() const { return !subs_.empty(); }
  const std::string& error() const { return error_; }

 private:
  struct Subtitle { double start = 0, end = 0; std::string text; };
  bool decodeFrameAt(size_t index);
  std::string path_;
  std::string error_;
  std::vector<uint64_t> frames_;  // byte offsets of JPEG frames
  size_t currentIndex_ = 0;
  Bitmap current_;
  int width_ = 0, height_ = 0;
  double fps_ = 30.0;
  double duration_ = 0;
  double position_ = 0;
  bool paused_ = false;
  bool still_ = false;
  std::vector<Subtitle> subs_;
};

// Reads MP4 sample descriptions so unsupported codecs can be named precisely.
std::string probeVideoCodec(const std::string& path);

}  // namespace stf

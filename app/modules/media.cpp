// PS4 Stuffentials - audio mixer, decoders and video/image playback.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "modules/media.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include "core/lock.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define MA_NO_DEVICE_IO
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include "core/log.h"
#include "core/util.h"

namespace stf {

namespace {
constexpr int kSampleRate = 48000;
constexpr int kMixBlock = 1024;

double durationOfDecoder(ma_decoder* dec) {
  ma_uint64 len = 0;
  if (ma_decoder_get_length_in_pcm_frames(dec, &len) != MA_SUCCESS) return 0;
  ma_uint32 rate = dec->outputSampleRate;
  return rate ? (double)len / (double)rate : 0;
}

Mutex g_mediaMutex;  // guards decoder lifetime
}  // namespace

struct AudioEngine::Decoder {
  ma_decoder dec{};
  bool open = false;
  bool eof = false;
  double duration = 0;
  std::string path;
};

MediaKind mediaKindFor(const std::string& path) {
  std::string ext = path::extension(path);
  if (ext == "mp3" || ext == "ogg" || ext == "oga" || ext == "wav" || ext == "flac" || ext == "m4a" ||
      ext == "aac" || ext == "opus" || ext == "wma")
    return MediaKind::Audio;
  if (ext == "mjpg" || ext == "mjpeg" || ext == "mp4" || ext == "mkv" || ext == "mov" || ext == "webm" ||
      ext == "avi" || ext == "m4v" || ext == "mpg" || ext == "mpeg")
    return MediaKind::Video;
  if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "gif" || ext == "webp")
    return MediaKind::Image;
  return MediaKind::None;
}

bool AudioEngine::init(int sampleRate) {
  (void)sampleRate;
  mediaRing_.assign((size_t)kRingFrames * 2, 0.f);
  bgmRing_.assign((size_t)kRingFrames * 2, 0.f);
  mediaW_.store(0);
  mediaR_.store(0);
  bgmW_.store(0);
  bgmR_.store(0);
  initialized_ = true;
  return true;
}

void AudioEngine::shutdown() {
  LockGuard<Mutex> lock(g_mediaMutex);
  if (media_ && media_->open) ma_decoder_uninit(&media_->dec);
  if (bgm_ && bgm_->open) ma_decoder_uninit(&bgm_->dec);
  delete media_;
  delete bgm_;
  media_ = nullptr;
  bgm_ = nullptr;
  mediaOpen_.store(false);
  bgmAvailable_.store(false);
  mediaGainTarget_.store(0.f);
  bgmGainTarget_.store(0.f);
  level_.store(0.f);
  initialized_ = false;
}

bool AudioEngine::playMedia(const std::string& path, std::string* error) {
  if (!initialized_) {
    if (error) *error = "audio engine not initialised";
    return false;
  }
  LockGuard<Mutex> lock(g_mediaMutex);
  Decoder* d = new Decoder();
  ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, kSampleRate);
  ma_result r = ma_decoder_init_file(path.c_str(), &cfg, &d->dec);
  if (r != MA_SUCCESS) {
    delete d;
    lastError_ = std::string("cannot open audio: ") + ma_result_description(r);
    if (error) *error = lastError_;
    logWarn("media: open %s failed: %s", path.c_str(), ma_result_description(r));
    return false;
  }
  d->open = true;
  d->path = path;
  d->duration = durationOfDecoder(&d->dec);
  if (media_ && media_->open) ma_decoder_uninit(&media_->dec);
  delete media_;
  media_ = d;
  mediaPath_ = path;
  mediaDuration_.store(d->duration);
  mediaOpen_.store(true);
  mediaEnded_.store(false);
  paused_.store(false);
  mediaSeekBase_.store(0);
  mediaPlayedFrames_.store(0);
  mediaFlush_.store(true);
  logInfo("media: playing %s (%.1fs)", path.c_str(), d->duration);
  return true;
}

void AudioEngine::stopMedia() {
  LockGuard<Mutex> lock(g_mediaMutex);
  if (media_ && media_->open) ma_decoder_uninit(&media_->dec);
  delete media_;
  media_ = nullptr;
  mediaOpen_.store(false);
  mediaEnded_.store(false);
  mediaPath_.clear();
  mediaDuration_.store(0);
  mediaSeekBase_.store(0);
  mediaPlayedFrames_.store(0);
  mediaFlush_.store(true);
}

void AudioEngine::togglePause() {
  if (!mediaOpen_.load()) return;
  paused_.store(!paused_.load());
}

void AudioEngine::setPaused(bool paused) {
  if (mediaOpen_.load()) paused_.store(paused);
}

bool AudioEngine::seekMedia(double seconds) {
  LockGuard<Mutex> lock(g_mediaMutex);
  if (!media_ || !media_->open) return false;
  double dur = mediaDuration_.load();
  if (seconds < 0) seconds = 0;
  if (dur > 0 && seconds > dur) seconds = dur;
  ma_uint64 target = (ma_uint64)(seconds * (double)kSampleRate);
  if (ma_decoder_seek_to_pcm_frame(&media_->dec, target) != MA_SUCCESS) return false;
  mediaSeekBase_.store((uint64_t)target);
  mediaPlayedFrames_.store(0);
  mediaEnded_.store(false);
  mediaFlush_.store(true);
  return true;
}

std::string AudioEngine::mediaPath() const {
  return mediaPath_;
}

double AudioEngine::mediaPosition() const {
  uint64_t played = mediaPlayedFrames_.load();
  double pos = (double)(mediaSeekBase_.load() + played) / (double)kSampleRate;
  double dur = mediaDuration_.load();
  if (dur > 0 && pos > dur) pos = dur;
  return pos;
}

bool AudioEngine::loadBackground(const std::string& path, std::string* error) {
  LockGuard<Mutex> lock(g_mediaMutex);
  Decoder* d = new Decoder();
  ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, kSampleRate);
  ma_result r = ma_decoder_init_file(path.c_str(), &cfg, &d->dec);
  if (r != MA_SUCCESS) {
    delete d;
    bgmAvailable_.store(false);
    lastError_ = std::string("background music unavailable: ") + ma_result_description(r);
    if (error) *error = lastError_;
    return false;
  }
  d->open = true;
  d->path = path;
  d->duration = durationOfDecoder(&d->dec);
  if (bgm_ && bgm_->open) ma_decoder_uninit(&bgm_->dec);
  delete bgm_;
  bgm_ = d;
  bgmPath_ = path;
  bgmAvailable_.store(true);
  bgmEnabled_.store(true);
  bgmFlush_.store(true);
  logInfo("media: background music %s (%.1fs)", path.c_str(), d->duration);
  return true;
}

std::string AudioEngine::backgroundPath() const {
  return bgmPath_;
}

void AudioEngine::setBackgroundEnabled(bool on) {
  bgmEnabled_.store(on);
  if (on) bgmFlush_.store(true);
}

namespace {

size_t decodeInto(ma_decoder* dec, float* out, size_t frames) {
  ma_uint64 read = 0;
  ma_result r = ma_decoder_read_pcm_frames(dec, out, frames, &read);
  if (r != MA_SUCCESS && r != MA_AT_END) return (size_t)read;
  return (size_t)read;
}

size_t decodeLoopedInto(ma_decoder* dec, float* out, size_t frames) {
  size_t totalRead = 0;
  int attempts = 0;
  while (totalRead < frames && attempts < 3) {
    size_t got = decodeInto(dec, out + totalRead * 2, frames - totalRead);
    totalRead += got;
    if (totalRead < frames) {
      if (ma_decoder_seek_to_pcm_frame(dec, 0) != MA_SUCCESS) break;
      attempts++;
      if (got == 0 && attempts >= 2) break;
    }
  }
  return totalRead;
}

}  // namespace

void AudioEngine::pump() {
  if (!initialized_ || mediaRing_.empty()) return;

  bool mediaOn = mediaOpen_.load() && !paused_.load() && !mediaEnded_.load();
  bool bgmOn = bgmEnabled_.load() && bgmAvailable_.load();

  float targetMedia = mediaOn ? mediaVolume_.load() : 0.f;
  float targetBgm = 0.f;
  if (bgmOn) {
    float duck = (duck_.load() && mediaOn) ? 0.20f : 1.0f;
    targetBgm = bgmVolume_.load() * duck;
    if (!bgmWasPlaying_) targetBgm *= 0.25f;
  }
  bgmWasPlaying_ = bgmOn;
  mediaGainTarget_.store(targetMedia);
  bgmGainTarget_.store(targetBgm);

  static float block[kMixBlock * 2];

  // Media ring.
  if (mediaOn) {
    uint32_t w = mediaW_.load(std::memory_order_relaxed);
    uint32_t r = mediaR_.load(std::memory_order_acquire);
    int freeFrames = kRingFrames - (int)(w - r);
    while (freeFrames >= kMixBlock) {
      size_t got = 0;
      {
        LockGuard<Mutex> lock(g_mediaMutex);
        if (!media_ || !media_->open) break;
        got = decodeInto(&media_->dec, block, kMixBlock);
      }
      uint32_t base = (w % kRingFrames) * 2;
      for (int i = 0; i < kMixBlock * 2; i++) {
        uint32_t idx = (base + (uint32_t)i) % (uint32_t)(kRingFrames * 2);
        mediaRing_[idx] = i < (int)got * 2 ? block[i] : 0.f;
      }
      w += kMixBlock;
      freeFrames -= kMixBlock;
      if (got < (size_t)kMixBlock) {
        mediaEnded_.store(true);
        mediaOn = false;
        break;
      }
    }
    mediaW_.store(w, std::memory_order_release);
  }

  // Background ring.
  if (bgmOn) {
    uint32_t w = bgmW_.load(std::memory_order_relaxed);
    uint32_t r = bgmR_.load(std::memory_order_acquire);
    int freeFrames = kRingFrames - (int)(w - r);
    while (freeFrames >= kMixBlock) {
      size_t got = 0;
      {
        LockGuard<Mutex> lock(g_mediaMutex);
        if (!bgm_ || !bgm_->open) break;
        got = decodeLoopedInto(&bgm_->dec, block, kMixBlock);
      }
      uint32_t base = (w % kRingFrames) * 2;
      for (int i = 0; i < kMixBlock * 2; i++) {
        uint32_t idx = (base + (uint32_t)i) % (uint32_t)(kRingFrames * 2);
        bgmRing_[idx] = i < (int)got * 2 ? block[i] : 0.f;
      }
      w += kMixBlock;
      freeFrames -= kMixBlock;
      if (got == 0) break;
    }
    bgmW_.store(w, std::memory_order_release);
  }

  float peak = level_.load() * 0.9f;
  level_.store(peak);
}

void AudioEngine::render(float* out, int frames) {
  if (mediaFlush_.exchange(false)) {
    mediaR_.store(mediaW_.load(std::memory_order_acquire));
  }
  if (bgmFlush_.exchange(false)) {
    bgmR_.store(bgmW_.load(std::memory_order_acquire));
  }
  uint32_t mr = mediaR_.load(std::memory_order_relaxed);
  uint32_t mw = mediaW_.load(std::memory_order_acquire);
  uint32_t br = bgmR_.load(std::memory_order_relaxed);
  uint32_t bw = bgmW_.load(std::memory_order_acquire);
  mediaGainSmoothed_ += (mediaGainTarget_.load() - mediaGainSmoothed_) * 0.25f;
  bgmGainSmoothed_ += (bgmGainTarget_.load() - bgmGainSmoothed_) * 0.08f;
  float mediaGain = mediaGainSmoothed_;
  float bgmGain = bgmGainSmoothed_;
  float peak = 0.f;
  uint64_t consumed = 0;
  for (int i = 0; i < frames; i++) {
    float l = 0.f, r = 0.f;
    if (mr != mw) {
      uint32_t idx = (mr % kRingFrames) * 2;
      l += mediaRing_[idx] * mediaGain;
      r += mediaRing_[idx + 1] * mediaGain;
      mr++;
      consumed++;
    }
    if (br != bw) {
      uint32_t idx = (br % kRingFrames) * 2;
      l += bgmRing_[idx] * bgmGain;
      r += bgmRing_[idx + 1] * bgmGain;
      br++;
    }
    l = std::max(-1.f, std::min(1.f, l));
    r = std::max(-1.f, std::min(1.f, r));
    peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
    out[i * 2] = l;
    out[i * 2 + 1] = r;
  }
  mediaR_.store(mr, std::memory_order_release);
  bgmR_.store(br, std::memory_order_release);
  if (consumed) mediaPlayedFrames_.fetch_add(consumed);
  level_.store(std::max(peak, level_.load() * 0.9f));
}

// ------------------------------------------------------------------ video

bool VideoPlayer::open(const std::string& path, std::string* error) {
  close();
  path_ = path;
  std::string ext = path::extension(path);
  if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "gif" || ext == "webp") {
    Bitmap bmp;
    if (!loadBitmap(path, bmp, &error_)) {
      if (error) *error = error_;
      return false;
    }
    current_ = std::move(bmp);
    width_ = current_.width;
    height_ = current_.height;
    still_ = true;
    duration_ = 0;
    position_ = 0;
    logInfo("media: image %s (%dx%d)", path.c_str(), width_, height_);
    return true;
  }

  if (ext == "mp4" || ext == "mov" || ext == "m4v" || ext == "mkv" || ext == "webm" || ext == "avi" ||
      ext == "mpg" || ext == "mpeg") {
    std::string codec = probeVideoCodec(path);
    error_ = codec.empty()
                 ? "container is not MJPEG; this build decodes MJPEG, JPEG and PNG only"
                 : "video codec '" + codec + "' is not decodable by this build";
    if (error) *error = error_;
    return false;
  }

  // Streaming scan for JPEG SOI/EOI pairs, so large files stay cheap.
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    error_ = "cannot read " + path;
    if (error) *error = error_;
    return false;
  }
  {
    std::vector<char> buf(1 << 20);
    uint64_t base = 0;
    bool inFrame = false;
    uint64_t frameStart = 0;
    int prev = -1;
    while (f) {
      f.read(buf.data(), (std::streamsize)buf.size());
      std::streamsize n = f.gcount();
      for (std::streamsize i = 0; i < n; i++) {
        int cur = (unsigned char)buf[(size_t)i];
        if (prev == 0xFF && cur == 0xD8) {
          inFrame = true;
          frameStart = base + (uint64_t)i - 1;
        } else if (prev == 0xFF && cur == 0xD9 && inFrame) {
          frames_.push_back(frameStart);
          inFrame = false;
        }
        prev = cur;
      }
      base += (uint64_t)n;
    }
  }

  if (frames_.empty()) {
    error_ = "no playable video frames found (supports MJPEG, JPEG/PNG stills)";
    if (error) *error = error_;
    return false;
  }

  duration_ = (double)frames_.size() / fps_;
  still_ = false;
  position_ = 0;
  currentIndex_ = 0;
  if (!decodeFrameAt(0)) {
    error_ = "cannot decode first frame";
    if (error) *error = error_;
    return false;
  }
  std::string srt = path::join(path::parent(path), path::baseName(path) + ".srt");
  if (fileExists(srt)) loadSubtitles(srt);
  logInfo("media: MJPEG %s (%zu frames, %.1fs)", path.c_str(), frames_.size(), duration_);
  return true;
}

void VideoPlayer::close() {
  frames_.clear();
  subs_.clear();
  current_ = Bitmap();
  currentIndex_ = 0;
  width_ = height_ = 0;
  duration_ = position_ = 0;
  still_ = false;
  paused_ = false;
  error_.clear();
}

void VideoPlayer::seek(double seconds) {
  if (still_ || frames_.empty()) return;
  if (seconds < 0) seconds = 0;
  if (duration_ > 0 && seconds > duration_) seconds = duration_;
  position_ = seconds;
  size_t idx = (size_t)(seconds * fps_);
  if (idx >= frames_.size()) idx = frames_.size() - 1;
  if (idx != currentIndex_ || current_.empty()) decodeFrameAt(idx);
}

void VideoPlayer::update(double dt) {
  if (still_ || frames_.empty() || paused_) return;
  position_ += dt;
  if (position_ >= duration_) {
    position_ = duration_ > 0 ? duration_ : 0;
    paused_ = true;
    return;
  }
  size_t idx = (size_t)(position_ * fps_);
  if (idx >= frames_.size()) idx = frames_.size() - 1;
  if (idx != currentIndex_) decodeFrameAt(idx);
}

bool VideoPlayer::decodeFrameAt(size_t index) {
  if (index >= frames_.size()) return false;
  uint64_t start = frames_[index];
  uint64_t end = index + 1 < frames_.size() ? frames_[index + 1] : fileSize(path_);
  if (end <= start) return false;
  uint64_t len = std::min<uint64_t>(end - start, 64ull * 1024 * 1024);
  std::ifstream f(path_, std::ios::binary);
  if (!f) return false;
  f.seekg((std::streamoff)start);
  std::string data;
  data.resize((size_t)len);
  f.read(&data[0], (std::streamsize)len);
  size_t got = (size_t)f.gcount();
  if (got == 0) return false;
  Bitmap bmp;
  if (!decodeBitmap((const uint8_t*)data.data(), got, bmp, &error_)) return false;
  current_ = std::move(bmp);
  width_ = current_.width;
  height_ = current_.height;
  currentIndex_ = index;
  position_ = (double)index / fps_;
  return true;
}

bool VideoPlayer::loadSubtitles(const std::string& path) {
  std::string text;
  if (!readFile(path, text)) return false;
  subs_.clear();
  if (startsWith(text, "\xEF\xBB\xBF")) text = text.substr(3);
  text = replaceAll(text, "\r\n", "\n");
  auto parseTime = [](const std::string& s, double& out) {
    int h = 0, m = 0, sec = 0, ms = 0;
    if (std::sscanf(s.c_str(), "%d:%d:%d,%d", &h, &m, &sec, &ms) >= 3) {
      out = h * 3600.0 + m * 60.0 + sec + ms / 1000.0;
      return true;
    }
    if (std::sscanf(s.c_str(), "%d:%d:%d.%d", &h, &m, &sec, &ms) >= 3) {
      out = h * 3600.0 + m * 60.0 + sec + ms / 1000.0;
      return true;
    }
    return false;
  };
  std::vector<std::string> lines = split(text, '\n');
  size_t i = 0;
  while (i < lines.size()) {
    while (i < lines.size() && trim(lines[i]).empty()) i++;
    if (i >= lines.size()) break;
    if (lines[i].find("-->") == std::string::npos) i++;
    if (i >= lines.size()) break;
    size_t arrow = lines[i].find("-->");
    if (arrow == std::string::npos) {
      i++;
      continue;
    }
    Subtitle sub;
    std::string a = trim(lines[i].substr(0, arrow));
    std::string b = trim(lines[i].substr(arrow + 3));
    size_t sp = b.find(' ');
    if (sp != std::string::npos) b = b.substr(0, sp);
    if (!parseTime(a, sub.start) || !parseTime(b, sub.end)) {
      i++;
      continue;
    }
    i++;
    std::string body;
    while (i < lines.size() && !trim(lines[i]).empty()) {
      if (!body.empty()) body += "\n";
      body += trim(lines[i]);
      i++;
    }
    std::string clean;
    bool inTag = false;
    for (char c : body) {
      if (c == '<') inTag = true;
      else if (c == '>') inTag = false;
      else if (!inTag) clean.push_back(c);
    }
    sub.text = clean;
    if (!clean.empty()) subs_.push_back(sub);
  }
  return !subs_.empty();
}

std::string VideoPlayer::subtitleAt(double seconds) const {
  for (const Subtitle& s : subs_) {
    if (seconds >= s.start && seconds <= s.end) return s.text;
  }
  return "";
}

std::string probeVideoCodec(const std::string& path) {
  std::string data;
  if (!readFile(path, data)) return "";
  if (data.size() < 32) return "";
  if (data.compare(4, 4, "ftyp") != 0 && data.compare(4, 4, "moov") != 0 && data.compare(4, 4, "mdat") != 0 &&
      data.compare(4, 4, "wide") != 0 && data.compare(4, 4, "free") != 0)
    return "";
  size_t pos = 0;
  while ((pos = data.find("stsd", pos)) != std::string::npos) {
    size_t entry = pos + 16;
    if (entry + 4 <= data.size()) {
      std::string codec = data.substr(entry, 4);
      bool printable = true;
      for (char c : codec) {
        if (c < 0x20 || c > 0x7E) printable = false;
      }
      if (printable) return codec;
    }
    pos += 4;
  }
  return "";
}

}  // namespace stf

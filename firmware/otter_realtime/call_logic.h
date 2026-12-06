#pragma once
// Board-independent call logic, kept free of Arduino headers so firmware/test can run it on a laptop.
#include <stddef.h>
#include <stdint.h>

namespace otter {

// Reports one press per physical click: the level must hold for debounceMs before it counts.
class ButtonDebouncer {
 public:
  explicit ButtonDebouncer(uint32_t debounceMs = 30) : debounceMs_(debounceMs) {}

  bool pressed(bool rawDown, uint32_t nowMs) {
    if (rawDown != lastRaw_) {
      lastRaw_ = rawDown;
      changedAt_ = nowMs;
    }
    if (rawDown != stable_ && nowMs - changedAt_ >= debounceMs_) {
      stable_ = rawDown;
      return stable_;
    }
    return false;
  }

 private:
  uint32_t debounceMs_;
  bool lastRaw_ = false, stable_ = false;
  uint32_t changedAt_ = 0;
};

enum class CallState { Idle, Connecting, Live };
enum class CallAction { None, Start, Hangup, Cancel };

// One button: a press while idle places the call, any press after that ends it. While the board
// is still dialing (Wi-Fi, token, handshake) the press cancels the call once that step returns.
inline CallAction onButtonPress(CallState s, bool dialing = false) {
  if (dialing) return CallAction::Cancel;
  return s == CallState::Idle ? CallAction::Start : CallAction::Hangup;
}

// Mic audio goes upstream only while nothing is queued for the speaker and the room has had
// tailMs to go quiet, so server VAD never hears the otter's own voice.
inline bool micOpen(size_t playbackQueuedBytes, uint32_t nowMs, uint32_t lastSpeakerAudioMs,
                    uint32_t tailMs = 300) {
  return playbackQueuedBytes == 0 && nowMs - lastSpeakerAudioMs >= tailMs;
}

// Status LED during a call: amber while connecting or while the otter works out its reply, blue
// while it talks (mic muted), green when it's your turn.
enum class CallLight { Off, Wait, Listening, OtterTalking };

inline CallLight callLight(CallState s, bool micIsOpen, bool otterThinking) {
  if (s == CallState::Idle) return CallLight::Off;
  if (s == CallState::Connecting) return CallLight::Wait;
  if (!micIsOpen) return CallLight::OtterTalking;
  return otterThinking ? CallLight::Wait : CallLight::Listening;
}

inline bool callExpired(uint32_t nowMs, uint32_t callStartMs, uint32_t maxMinutes) {
  return maxMinutes > 0 && nowMs - callStartMs >= maxMinutes * 60000UL;
}

// 24-bit I2S mic sample (left-aligned in 32 bits) to PCM16; lower shift = louder.
inline int16_t micToPcm16(int32_t raw, int shift) {
  int32_t s = raw >> shift;
  if (s > 32767) return 32767;
  if (s < -32768) return -32768;
  return (int16_t)s;
}

inline int16_t applyVolume(int16_t s, int volumePct) { return (int32_t)s * volumePct / 100; }

// Splits "https://host[:port]/path" into parts. Only https is accepted: the device token
// must never travel in clear text.
struct HttpsUrl {
  char host[128];
  uint16_t port;
  char path[128];
};

inline bool parseHttpsUrl(const char *url, HttpsUrl &out) {
  const char *scheme = "https://";
  for (size_t i = 0; scheme[i]; i++)
    if (url[i] != scheme[i]) return false;
  const char *p = url + 8;
  size_t h = 0;
  while (*p && *p != ':' && *p != '/') {
    if (h + 1 >= sizeof(out.host)) return false;
    out.host[h++] = *p++;
  }
  out.host[h] = 0;
  if (h == 0) return false;
  out.port = 443;
  if (*p == ':') {
    uint32_t port = 0;
    p++;
    if (*p < '0' || *p > '9') return false;
    while (*p >= '0' && *p <= '9') port = port * 10 + (*p++ - '0');
    if (port == 0 || port > 65535) return false;
    out.port = (uint16_t)port;
  }
  if (*p == 0) p = "/";
  if (*p != '/') return false;
  size_t n = 0;
  while (*p) {
    if (n + 1 >= sizeof(out.path)) return false;
    out.path[n++] = *p++;
  }
  out.path[n] = 0;
  return true;
}

}  // namespace otter

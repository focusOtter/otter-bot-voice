// Otter Bot Voice: talk to an OpenAI Realtime model from an ESP32-S3 + INMP441 I2S mic +
// MAX98357A amp.
// One button (tactile switch on GPIO4, or BOOT): press to start a call, press again to hang up.
// No wake word.
// Server VAD on OpenAI's side decides when you've finished talking.
// Serial menu (115200 baud): c = call/hang up, t = tone, m = mic level, l = loopback.
#include <WiFi.h>
#include <ESP_I2S.h>
#include <ArduinoJson.h>
#include "freertos/stream_buffer.h"
#include "mbedtls/base64.h"
#include "call_logic.h"
#include "ws_client.h"
#include "token_client.h"
#include "root_ca.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.example.h to secrets.h and fill in your Wi-Fi, token server URL and device token"
#endif

using otter::CallAction;
using otter::CallState;

// Pin map: everything sits on the left header (J1), away from strapping, USB and PSRAM pins.
constexpr int AMP_BCLK = 5, AMP_LRC = 6, AMP_DIN = 7;
constexpr int MIC_SCK = 15, MIC_WS = 16, MIC_SD = 17;
constexpr int CALL_BUTTON = 4;  // tactile switch from GPIO4 to GND; not a strapping pin
constexpr int BOOT_BUTTON = 0;  // the onboard BOOT button does the same job on the breadboard
constexpr int STATUS_LED = 48;  // onboard RGB LED: 48 on v1.0 boards, 38 on v1.1

constexpr uint32_t SAMPLE_RATE = 24000;            // Realtime API: PCM16 mono 24 kHz both ways
constexpr size_t MIC_FRAME_SAMPLES = SAMPLE_RATE / 50;  // 20 ms I2S reads
constexpr size_t SEND_BYTES = SAMPLE_RATE / 10 * 2;     // 100 ms per input_audio_buffer.append
constexpr size_t MIC_BUF_BYTES = SEND_BYTES * 20;       // 2 s of slack if Wi-Fi stalls
constexpr size_t PLAY_BUF_BYTES = SAMPLE_RATE * 2 * 30;  // 30 s of reply audio in PSRAM
constexpr size_t LOOPBACK_SAMPLES = SAMPLE_RATE * 4;
constexpr uint32_t CALL_MAX_MINUTES = 10;  // hang up a forgotten call; 0 = never
constexpr bool GREET_ON_CONNECT = true;    // the otter says hello so you know the call is live

const char *OPENAI_HOST = "api.openai.com";

I2SClass speaker, mic;
WsClient ws;
StreamBufferHandle_t playBuf, micBuf;
otter::ButtonDebouncer button;

enum Mode { MENU, LEVEL, LOOPBACK, CALL };
volatile Mode mode = MENU;
volatile CallState callState = CallState::Idle;
volatile int volumePct = 50;     // keep it modest on USB power
volatile int micGainShift = 13;  // 32-bit mic sample >> shift = 16-bit PCM (lower = louder)
volatile bool flushPlayback = false;
volatile int micChannel = -1;    // -1 = auto-detect left/right slot
volatile int32_t micPeak = 0;
volatile float micRmsDb = -120;
volatile uint32_t lastSpeakerAudioMs = 0;
volatile size_t droppedReplyBytes = 0;
volatile bool otterThinking = false;  // server heard you stop; the reply hasn't started yet
volatile bool dialing = false;        // dial task owns Wi-Fi join, token fetch and the socket
volatile bool cancelDial = false;     // button pressed while dialing
const char *volatile dialError = nullptr;
uint32_t callStartMs = 0;

int16_t *loopback = nullptr;
volatile size_t loopbackLen = 0;

void setLed(uint8_t r, uint8_t g, uint8_t b) { rgbLedWrite(STATUS_LED, r, g, b); }

// ---------- audio tasks ----------

void playbackTask(void *) {
  static int16_t buf[256];
  for (;;) {
    if (flushPlayback) {
      xStreamBufferReset(playBuf);
      flushPlayback = false;
    }
    size_t got = xStreamBufferReceive(playBuf, buf, sizeof(buf), pdMS_TO_TICKS(20));
    if (got == 0) {
      memset(buf, 0, sizeof(buf));
      got = sizeof(buf);
    } else {
      lastSpeakerAudioMs = millis();
    }
    int vol = volumePct;
    for (size_t i = 0; i < got / 2; i++) buf[i] = otter::applyVolume(buf[i], vol);
    speaker.write((uint8_t *)buf, got);
  }
}

void micTask(void *) {
  static int32_t raw[MIC_FRAME_SAMPLES * 2];
  static int16_t pcm[MIC_FRAME_SAMPLES];
  for (;;) {
    size_t got = mic.readBytes((char *)raw, sizeof(raw));
    size_t frames = got / 8;
    if (frames == 0) continue;

    if (micChannel < 0) {  // the mic answers on one slot only (set by its L/R pin); find which
      int64_t e[2] = {0, 0};
      for (size_t i = 0; i < frames; i++)
        for (int c = 0; c < 2; c++) e[c] += llabs((int64_t)(raw[2 * i + c] >> 8));
      if (e[0] > 0 || e[1] > 0) {
        micChannel = e[1] > e[0] ? 1 : 0;
        Serial.printf("Mic found on the %s slot\n", micChannel ? "right" : "left");
      }
    }
    int ch = micChannel < 0 ? 0 : micChannel;

    int shift = micGainShift;
    int32_t peak = 0;
    double sumSq = 0;
    for (size_t i = 0; i < frames; i++) {
      pcm[i] = otter::micToPcm16(raw[2 * i + ch], shift);
      peak = max(peak, (int32_t)abs(pcm[i]));
      sumSq += (double)pcm[i] * pcm[i];
    }
    micPeak = peak;
    micRmsDb = 20 * log10f(sqrtf(sumSq / frames) / 32768.0f + 1e-9f);

    if (mode == LOOPBACK && loopback && loopbackLen < LOOPBACK_SAMPLES) {
      size_t n = min(frames, LOOPBACK_SAMPLES - loopbackLen);
      memcpy(loopback + loopbackLen, pcm, n * 2);
      loopbackLen += n;
    } else if (mode == CALL && callState == CallState::Live &&
               otter::micOpen(xStreamBufferBytesAvailable(playBuf), millis(), lastSpeakerAudioMs)) {
      if (xStreamBufferSpacesAvailable(micBuf) >= frames * 2)  // whole chunk or nothing
        xStreamBufferSend(micBuf, pcm, frames * 2, 0);
    }
  }
}

// ---------- hardware checks ----------

void playTone(float hz, int ms) {
  static int16_t buf[256];
  size_t total = SAMPLE_RATE * ms / 1000;
  float phase = 0, step = 2 * PI * hz / SAMPLE_RATE;
  const float fade = SAMPLE_RATE / 100.0f;  // 10 ms
  for (size_t done = 0; done < total;) {
    size_t n = min((size_t)256, total - done);
    for (size_t i = 0; i < n; i++) {
      float env = min(1.0f, min((done + i) / fade, (total - done - i) / fade));
      buf[i] = sinf(phase) * 20000 * env;
      phase += step;
    }
    xStreamBufferSend(playBuf, buf, n * 2, portMAX_DELAY);
    done += n;
  }
}

void runToneTest() {
  Serial.println("\nTone test: you should hear three rising beeps.");
  playTone(440, 400); playTone(0, 150);
  playTone(660, 400); playTone(0, 150);
  playTone(880, 600);
  Serial.println("No sound? Check amp VIN to 5V, GND, BCLK/LRC/DIN, and the speaker on the + and - terminals.");
}

void printLevel() {
  int db = micRmsDb;
  int bars = constrain((db + 80) / 2, 0, 40);
  char bar[41];
  memset(bar, '#', bars);
  bar[bars] = 0;
  Serial.printf("mic %4d dBFS  peak %5ld  |%-40s|\n", db, (long)micPeak, bar);
}

void runLoopback() {
  Serial.println("\nLoopback: talk for 4 s...");
  setLed(40, 0, 0);
  loopbackLen = 0;
  mode = LOOPBACK;
  while (loopbackLen < LOOPBACK_SAMPLES) delay(20);
  mode = MENU;
  setLed(0, 0, 0);
  Serial.println("...playing it back.");
  for (size_t off = 0; off < LOOPBACK_SAMPLES * 2;)
    off += xStreamBufferSend(playBuf, (uint8_t *)loopback + off, LOOPBACK_SAMPLES * 2 - off, portMAX_DELAY);
}

// ---------- OpenAI Realtime call ----------

bool startsWithType(const char *msg, size_t len, const char *type) {
  char needle[64];
  int n = snprintf(needle, sizeof(needle), "\"type\":\"%s\"", type);
  size_t scan = min(len, (size_t)256);  // "type" leads every event; never scan the audio payload
  for (size_t i = 0; i + n <= scan; i++)
    if (!memcmp(msg + i, needle, n)) return true;
  return false;
}

void queueReplyAudio(char *msg, size_t len) {
  const char *key = "\"delta\":\"";
  char *b64 = strstr(msg, key);
  if (!b64) return;
  b64 += strlen(key);
  char *end = strchr(b64, '"');
  if (!end) return;
  size_t outLen = 0;
  auto *dst = (unsigned char *)msg;  // decode in place: output is always shorter than input
  if (mbedtls_base64_decode(dst, len, &outLen, (const unsigned char *)b64, end - b64) != 0) return;
  outLen &= ~(size_t)1;
  otterThinking = false;
  size_t room = xStreamBufferSpacesAvailable(playBuf) & ~(size_t)1;  // whole samples only
  size_t sent = xStreamBufferSend(playBuf, dst, min(outLen, room), 0);  // bounded: never stall the socket
  if (sent < outLen) droppedReplyBytes += outLen - sent;
}

void onRealtimeEvent(char *msg, size_t len) {
  if (startsWithType(msg, len, "response.output_audio.delta")) {
    queueReplyAudio(msg, len);
    return;
  }
  JsonDocument filter;
  filter["type"] = true;
  filter["transcript"] = true;
  filter["error"]["message"] = true;
  filter["error"]["code"] = true;
  filter["response"]["status"] = true;
  filter["session"]["model"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, msg, len, DeserializationOption::Filter(filter))) return;
  const char *type = doc["type"] | "";

  if (!strcmp(type, "session.created")) {
    callState = CallState::Live;
    callStartMs = millis();
    xStreamBufferReset(micBuf);
    Serial.printf("Connected to %s. Talk any time; press the button to hang up.\n",
                  doc["session"]["model"] | "OpenAI Realtime");
    if (GREET_ON_CONNECT) {
      const char *hello = "{\"type\":\"response.create\"}";
      ws.sendText(hello, strlen(hello));
    }
  } else if (!strcmp(type, "input_audio_buffer.speech_started")) {
    flushPlayback = true;  // barge-in, should the room ever be loud enough to get past the mic gate
    otterThinking = false;
  } else if (!strcmp(type, "input_audio_buffer.speech_stopped")) {
    otterThinking = true;
  } else if (!strcmp(type, "conversation.item.input_audio_transcription.completed")) {
    Serial.printf("you:   %s\n", doc["transcript"] | "");
  } else if (!strcmp(type, "response.output_audio_transcript.done")) {
    Serial.printf("otter: %s\n", doc["transcript"] | "");
  } else if (!strcmp(type, "response.done")) {
    const char *status = doc["response"]["status"] | "";
    if (strcmp(status, "completed") && strcmp(status, "cancelled"))
      Serial.printf("Response ended: %s\n", status);
    if (droppedReplyBytes) {
      Serial.printf("Reply audio overflowed the buffer; dropped %u bytes\n", (unsigned)droppedReplyBytes);
      droppedReplyBytes = 0;
    }
    otterThinking = false;
  } else if (!strcmp(type, "error")) {
    Serial.printf("OpenAI error: %s (%s)\n", doc["error"]["message"] | "?", doc["error"]["code"] | "-");
  }
}

bool ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  Serial.printf("Joining Wi-Fi \"%s\"", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // power save adds latency to every audio packet
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED && !cancelDial; i++) {
    delay(500);
    Serial.print('.');
  }
  if (WiFi.status() != WL_CONNECTED) {
    if (cancelDial) return false;
    Serial.println("\nWi-Fi failed. Is it 2.4 GHz, and is the antenna snapped on?");
    return false;
  }
  Serial.printf("\nWi-Fi OK, IP %s, signal %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  configTime(0, 0, "pool.ntp.org", "time.google.com");  // TLS checks certificate dates
  for (int i = 0; i < 20 && time(nullptr) < 1700000000; i++) delay(250);
  return true;
}

void showCallLight(otter::CallLight light) {
  static otter::CallLight shown = otter::CallLight::Off;
  if (light == shown) return;  // the RGB LED write is slow; only touch it on a change
  shown = light;
  switch (light) {
    case otter::CallLight::Off: setLed(0, 0, 0); break;
    case otter::CallLight::Wait: setLed(40, 20, 0); break;
    case otter::CallLight::Listening: setLed(0, 40, 0); break;
    case otter::CallLight::OtterTalking: setLed(0, 0, 40); break;
  }
}

void failCall(const char *why) {
  Serial.println(why);
  callState = CallState::Idle;
  mode = MENU;
  for (int i = 0; i < 3; i++) {
    setLed(40, 0, 0); delay(150);
    setLed(0, 0, 0); delay(150);
  }
  showCallLight(otter::CallLight::Off);
}

// Runs off the main loop so the button stays live: a press while dialing cancels the call
// after the current step (Wi-Fi join stops at once; a token fetch or TLS handshake finishes first).
const char *dialRealtime() {
  if (!ensureWifi()) return "No Wi-Fi, no call.";
  if (cancelDial) return nullptr;

  Serial.println("Getting a call token...");
  RealtimeToken token;  // fetched fresh for every call; it expires within minutes
  if (!fetchRealtimeToken(TOKEN_SERVER_URL, DEVICE_TOKEN, ROOT_CA, token))
    return "Couldn't get a token from the token server.";
  if (cancelDial) return nullptr;

  Serial.printf("Calling %s...\n", token.model.c_str());
  String path = "/v1/realtime?model=" + token.model;
  String auth = "Authorization: Bearer " + token.clientSecret + "\r\n";
  bool ok = ws.connect(OPENAI_HOST, path.c_str(), ROOT_CA, auth.c_str(), onRealtimeEvent);
  auth.clear();
  token.clientSecret.clear();
  return ok ? nullptr : "OpenAI refused the call (see the reply above).";
}

void dialTask(void *) {
  dialError = dialRealtime();
  dialing = false;
  vTaskDelete(nullptr);
}

void startCall() {
  mode = CALL;
  callState = CallState::Connecting;
  otterThinking = false;
  cancelDial = false;
  dialError = nullptr;
  showCallLight(otter::CallLight::Wait);
  dialing = true;
  // TLS handshakes need a deep stack.
  if (xTaskCreatePinnedToCore(dialTask, "dial", 16384, nullptr, 1, nullptr, 1) != pdPASS) {
    dialing = false;
    failCall("Out of memory for the call.");
  }
  // callLoop picks up the result; callState turns Live on session.created.
}

void hangUp(const char *why) {
  ws.close();
  callState = CallState::Idle;
  mode = MENU;
  flushPlayback = true;
  xStreamBufferReset(micBuf);
  showCallLight(otter::CallLight::Off);
  Serial.printf("%s Press the button (or c) to call again.\n", why);
}

void sendMicAudio() {
  static uint8_t pcm[SEND_BYTES];
  static char json[SEND_BYTES * 4 / 3 + 96];
  const char *head = "{\"type\":\"input_audio_buffer.append\",\"audio\":\"";
  const size_t headLen = strlen(head);
  while (xStreamBufferBytesAvailable(micBuf) >= SEND_BYTES) {
    xStreamBufferReceive(micBuf, pcm, SEND_BYTES, 0);
    size_t n = 0;
    memcpy(json, head, headLen);
    mbedtls_base64_encode((unsigned char *)json + headLen, sizeof(json) - headLen - 3, &n, pcm, SEND_BYTES);
    memcpy(json + headLen + n, "\"}", 2);
    ws.sendText(json, headLen + n + 2);
  }
}

void callLoop() {
  if (dialing) return;  // the dial task owns the socket until it finishes
  if (cancelDial) {
    cancelDial = false;
    return hangUp("Call cancelled.");
  }
  if (dialError) {
    const char *why = dialError;
    dialError = nullptr;
    return failCall(why);
  }
  ws.poll();
  if (!ws.connected()) return hangUp("Call dropped.");
  if (callState == CallState::Live) {
    bool open = otter::micOpen(xStreamBufferBytesAvailable(playBuf), millis(), lastSpeakerAudioMs);
    showCallLight(otter::callLight(callState, open, otterThinking));
    sendMicAudio();
    if (otter::callExpired(millis(), callStartMs, CALL_MAX_MINUTES))
      hangUp("Hung up after the call time limit.");
  }
}

void onPress() {
  switch (onButtonPress(callState, dialing)) {
    case CallAction::Start: startCall(); break;
    case CallAction::Cancel:
      if (!cancelDial) Serial.println("Cancelling the call...");
      cancelDial = true;
      break;
    default: hangUp("Call ended."); break;
  }
}

// ---------- menu ----------

void printMenu() {
  Serial.println("\n=== Otter Bot Voice ===");
  Serial.println("  c  call / hang up (same as the call button or BOOT)");
  Serial.println("  t  tone test (speaker + amp)");
  Serial.println("  m  mic level meter (10 s)");
  Serial.println("  l  loopback: talk for 4 s, hear it back");
  Serial.println("  +/-  volume     [/]  mic gain");
  Serial.printf("  volume %d%%, mic shift %d\n", volumePct, micGainShift);
}

void handleKey(char k) {
  if (mode == CALL && k != 'c' && k != '+' && k != '-' && k != '\n' && k != '\r') return;
  switch (k) {
    case 'c': onPress(); break;
    case 't': runToneTest(); break;
    case 'm':
      mode = LEVEL;
      Serial.println("\nMic level: stay quiet for 3 s, then talk, then clap.");
      for (int i = 0; i < 100; i++) { printLevel(); delay(100); }
      mode = MENU;
      Serial.println("Quiet room is usually below -60 dBFS; talking at arm's length -35 to -20.");
      printMenu();
      break;
    case 'l': runLoopback(); break;
    case '+': volumePct = min(100, volumePct + 10); Serial.printf("volume %d%%\n", volumePct); break;
    case '-': volumePct = max(0, volumePct - 10); Serial.printf("volume %d%%\n", volumePct); break;
    case '[': micGainShift = min(16, micGainShift + 1); Serial.printf("mic shift %d (quieter)\n", micGainShift); break;
    case ']': micGainShift = max(8, micGainShift - 1); Serial.printf("mic shift %d (louder)\n", micGainShift); break;
    case '\n': case '\r': break;
    default: printMenu();
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  pinMode(CALL_BUTTON, INPUT_PULLUP);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  setLed(0, 0, 0);

  if (!psramFound()) Serial.println("WARNING: no PSRAM. In Arduino IDE set Tools > PSRAM > OPI PSRAM.");
  static StaticStreamBuffer_t playCtl, micCtl;
  auto *playStore = (uint8_t *)ps_malloc(PLAY_BUF_BYTES + 1);
  auto *micStore = (uint8_t *)ps_malloc(MIC_BUF_BYTES + 1);
  loopback = (int16_t *)ps_malloc(LOOPBACK_SAMPLES * 2);
  if (!playStore || !micStore || !loopback) {
    Serial.println("Out of memory: enable OPI PSRAM and reflash.");
    for (;;) delay(1000);
  }
  playBuf = xStreamBufferCreateStatic(PLAY_BUF_BYTES, 1, playStore, &playCtl);
  micBuf = xStreamBufferCreateStatic(MIC_BUF_BYTES, 1, micStore, &micCtl);

  speaker.setPins(AMP_BCLK, AMP_LRC, AMP_DIN);
  if (!speaker.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_BOTH))
    Serial.println("Speaker I2S failed to start");
  mic.setPins(MIC_SCK, MIC_WS, -1, MIC_SD);
  if (!mic.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO))
    Serial.println("Mic I2S failed to start");

  xTaskCreatePinnedToCore(playbackTask, "play", 4096, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(micTask, "mic", 6144, nullptr, 5, nullptr, 1);
  printMenu();
}

void loop() {
  if (Serial.available()) handleKey(Serial.read());
  bool down = digitalRead(CALL_BUTTON) == LOW || digitalRead(BOOT_BUTTON) == LOW;
  if (button.pressed(down, millis())) onPress();
  if (mode == CALL) callLoop();
  delay(mode == CALL ? 1 : 10);
}

#pragma once
// Asks the token server for a short-lived OpenAI Realtime client secret.
// Contract (docs/PLAN.md): POST /v1/realtime/token, Authorization: Bearer <device token>,
// 200 -> {"client_secret": "...", "expires_at": <unix s>, "model": "..."}.
// Neither the device token nor the client secret is ever printed.
#include <NetworkClientSecure.h>
#include <ArduinoJson.h>
#include "call_logic.h"

struct RealtimeToken {
  String clientSecret;
  String model;
  int64_t expiresAt = 0;
};

inline bool fetchRealtimeToken(const char *url, const char *deviceToken, const char *rootCa,
                               RealtimeToken &out) {
  otter::HttpsUrl u;
  if (!otter::parseHttpsUrl(url, u)) {
    Serial.println("TOKEN_SERVER_URL must look like https://host/v1/realtime/token");
    return false;
  }
  NetworkClientSecure tls;
  tls.setCACert(rootCa);
  if (!tls.connect(u.host, u.port)) {
    Serial.printf("Couldn't reach the token server at %s (TLS or DNS failed)\n", u.host);
    return false;
  }
  tls.printf("POST %s HTTP/1.1\r\nHost: %s\r\nAuthorization: Bearer %s\r\n"
             "Content-Type: application/json\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}",
             u.path, u.host, deviceToken);
  uint32_t deadline = millis() + 10000;
  while (!tls.available() && tls.connected() && millis() < deadline) delay(5);

  String status = tls.readStringUntil('\n');
  int code = status.length() > 12 ? status.substring(9, 12).toInt() : 0;
  bool chunked = false;
  while (true) {
    String line = tls.readStringUntil('\n');
    if (line.length() <= 1) break;
    line.toLowerCase();
    if (line.startsWith("transfer-encoding:") && line.indexOf("chunked") >= 0) chunked = true;
  }
  String body;
  deadline = millis() + 10000;
  while ((tls.connected() || tls.available()) && millis() < deadline) {
    if (tls.available()) body += (char)tls.read();
    else delay(2);
  }
  tls.stop();
  if (chunked) {  // drop the chunk-size lines; the JSON body is small
    int start = body.indexOf('{'), end = body.lastIndexOf('}');
    body = (start >= 0 && end > start) ? body.substring(start, end + 1) : "";
  }

  if (code != 200) {
    if (code == 401 || code == 403) Serial.println("Token server rejected DEVICE_TOKEN; check secrets.h.");
    else Serial.printf("Token server answered HTTP %d\n", code);
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body)) {
    Serial.println("Token server reply wasn't JSON");
    return false;
  }
  out.clientSecret = doc["client_secret"] | "";
  out.model = doc["model"] | "";
  out.expiresAt = doc["expires_at"] | (int64_t)0;
  if (out.clientSecret.isEmpty() || out.model.isEmpty()) {
    Serial.println("Token server reply is missing client_secret or model");
    return false;
  }
  return true;
}

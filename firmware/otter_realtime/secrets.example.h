#pragma once
// Copy this file to secrets.h (same folder) and fill it in. secrets.h is gitignored.
// The OpenAI API key never goes on the board: the token server holds it and hands the board a
// short-lived client secret for each call.

// 2.4 GHz Wi-Fi only: the ESP32-S3 can't join 5 GHz networks.
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASS "your-wifi-password"

// Token server endpoint (https only) and this board's device token (the server's DEVICE_TOKEN).
#define TOKEN_SERVER_URL "https://your-token-server.example.com/v1/realtime/token"
#define DEVICE_TOKEN "paste-the-device-token-here"

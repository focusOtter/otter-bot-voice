# Otter Bot Voice project plan

## Goals

- Hold a spoken conversation with an OpenAI Realtime model from an ESP32-S3.
- Capture voice with the ICS-43434 I2S mic (INMP441 compatible) and play responses through the MAX98357A I2S amp and speaker.
- Keep the long-lived OpenAI API key on a small token server. The board receives only short-lived
  OpenAI credentials.
- Preserve the original ElevenLabs breadboard prototype as a working reference. The hardware has
  arrived; OpenAI integration and bench validation are still planned.

## Scope

**In scope:** USB-powered prototype, 2.4 GHz Wi-Fi provisioning, authenticated token minting,
two-way speech over Realtime, one-button calls, repeatable bench checks, and a recorded demo.

**Out of scope:** Production fleet management, battery power, servos, cloud audio storage, and a
production enclosure, and wake words. One button starts and ends a call; server VAD handles turns
within the call.

## Interfaces

### Board ↔ token server

| Item | Agreed contract |
| --- | --- |
| Request | `POST /v1/realtime/token` over HTTPS. Authenticate with a provisioned device credential in the `Authorization` header. No audio or caller-supplied model settings. |
| Upstream | Server calls OpenAI `POST /v1/realtime/client_secrets` with the server-side key and approved session defaults. |
| Success | `200 OK`, `Cache-Control: no-store`, JSON with `client_secret` (opaque string), `expires_at` (Unix time in seconds) and `model` (the Realtime model the secret was minted for). |
| Session defaults | PCM16 24 kHz mono in and out; `server_vad` turn detection (`TURN_DETECTION=none` on the server switches to manual). |
| Errors | `401` for missing or invalid device credentials; `429` for rate limiting; `502` if upstream minting fails. Never return upstream secrets or raw provider error bodies. |
| Token lifecycle | Mint just before connecting. Keep the client secret in memory only. Request a fresh one if expired or needed for a new connection. Never log either credential. |

### Board ↔ OpenAI Realtime

- Direct TLS WebSocket: `wss://api.openai.com/v1/realtime?model=<model>` with
  `Authorization: Bearer <client_secret>`, using `model` from the token response. Never fall back to
  putting the standard OpenAI key on the board.
- For the WebSocket path, target signed little-endian PCM16 at 24 kHz mono for both input and output.
  Convert the mic's I2S samples before sending base64 PCM in `input_audio_buffer.append`. Decode
  `response.output_audio.delta` into a bounded playback buffer. If WebRTC is selected, negotiate
  its media codec separately and keep the board's capture/playback PCM boundary explicit.
- One button: press to start a call, press again to hang up. Within the call, server VAD decides
  when the speaker has finished. The board sends no mic audio while reply audio is queued or
  playing, plus a 300 ms tail, so the server never hears the speaker. Validate acoustic feedback on
  the bench.

### Board ↔ I2S hardware

The [breadboard pin map](../README.md#pin-map) is the working map for the Realtime build. Confirm it
on the bench before soldering the perfboard, which keeps the same GPIOs.

| Device | Signals | Realtime GPIO assignment |
| --- | --- | --- |
| ICS-43434 / INMP441 | SCK, WS, SD; L/R to GND | GPIO15, GPIO16, GPIO17 (breadboard; not bench-tested) |
| MAX98357A | BCLK, LRC, DIN; GAIN and SD open | GPIO5, GPIO6, GPIO7 (breadboard; not bench-tested) |
| Call button | Tactile switch to GND; BOOT also works | GPIO4; BOOT is GPIO0 |

Use a shared ground. Power the mic from 3.3 V and the amp from 5 V as in the
[bench guide](bench-test.md#2-wire-the-breadboard-about-20-min-usb-unplugged). Connect the speaker
to the amp output terminals.

## Milestones and tasks

| ID | Milestone | Task | Discipline | Acceptance criteria |
| --- | --- | --- | --- | --- |
| M1.1 | Bench baseline | Validate Realtime prototype wiring and enclosure layout | hardware | Document the confirmed pin map and power rails, then sketch a layout that separates mic and speaker and keeps USB accessible. |
| M1.2 | Bench baseline | Implement I2S microphone capture | firmware | Capture speech with the correct mic slot and convert it to 24 kHz mono PCM16 without clipping in the bench test. |
| M1.3 | Bench baseline | Implement I2S speaker playback | firmware | Play a 24 kHz PCM16 clip through the amp and verify tone, volume, and underrun handling. |
| M2.1 | Secure connection | Build the Realtime token server | web | Mint an ephemeral client secret for authorized devices only and check expiry, authentication failures, rate limiting, and secret redaction. |
| M2.2 | Secure connection | Provision Wi-Fi and token server settings | firmware | Join 2.4 GHz Wi-Fi and fetch a token over verified TLS without checking in device credentials or exposing them in logs. |
| M2.3 | Secure connection | Validate ephemeral Realtime transport on ESP32-S3 | firmware | Prove ephemeral authentication over WebSocket or document the WebRTC fallback results and its memory requirements. |
| M3.1 | Voice conversation | Stream Realtime audio and events | firmware | Use the selected transport to send mic audio and play the reply with bounded buffers and clean recovery from disconnects. |
| M3.2 | Voice conversation | Implement one-button call control with server VAD | firmware | One press starts a call and the next ends it; turns complete via server VAD without playback feeding back into the mic. |
| M4.1 | Demo readiness | Run end-to-end Realtime voice QA | qa | Record several successful turns and response latency. Exercise Wi-Fi loss, token expiry, clipping, and playback recovery. Verify that the board and logs contain no OpenAI API key. |
| M4.2 | Demo readiness | Produce a demo video and build write-up | content | Capture a working conversation and explain the wiring, credential flow, and known limitations with no secrets visible. |

## Assets

- Project Google Drive folder: **TBD**. Add the shared folder URL when available.
- [Breadboard bench guide](bench-test.md) and [breadboard wiring image](breadboard.png).
- [Original ElevenLabs architecture source](architecture.excalidraw).
- [GitHub social preview artwork](social-preview.png).

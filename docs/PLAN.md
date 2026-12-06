# Otter Bot Voice project plan

## Goals

- Hold a spoken conversation with an OpenAI Realtime model from an ESP32-S3.
- Capture voice with the INMP441 I2S mic and play responses through the MAX98357A I2S amp and speaker.
- Keep the long-lived OpenAI API key on a small token server. The board receives only short-lived
  OpenAI credentials.
- Preserve the original ElevenLabs breadboard prototype as a working reference. The hardware has
  arrived; OpenAI integration and bench validation are still planned.

## Scope

**In scope:** USB-powered prototype, 2.4 GHz Wi-Fi provisioning, authenticated token minting,
two-way speech over Realtime, push-to-talk, repeatable bench checks, and a recorded demo.

**Out of scope:** Production fleet management, battery power, servos, cloud audio storage, and a
production enclosure. Hands-free voice activity detection (VAD) is a follow-up evaluation rather
than a prerequisite for the first demo.

## Interfaces

### Board ↔ token server

| Item | Contract (implemented in [`server/`](../server/README.md)) |
| --- | --- |
| Request | `POST /v1/realtime/token` over HTTPS with `Authorization: Bearer <device token>`. Each board has its own token; the server stores only SHA-256 hashes. Body and query are ignored: no audio or caller-supplied model settings. |
| Upstream | Server calls OpenAI `POST /v1/realtime/client_secrets` with the server-side key and fixed session defaults: model `gpt-realtime-2.1`, voice `marin`, PCM16 24 kHz in and out, server VAD turn detection, 60 s secret lifetime. |
| Success | `200 OK`, `Cache-Control: no-store`, JSON `{"client_secret": "ek_...", "expires_at": <Unix seconds>, "model": "<model>"}`. |
| Errors | `401` for missing or invalid device credentials; `429` with `Retry-After` for rate limiting (per device, and per IP after repeated auth failures); `502` if upstream minting fails. Never return upstream secrets or raw provider error bodies. |
| Board connect | `wss://api.openai.com/v1/realtime?model=<model>` with `Authorization: Bearer <client_secret>`. The secret only has to be valid when the socket opens. |
| Token lifecycle | Mint just before connecting. Keep the client secret in memory only. Request a fresh one for each new connection. Never log either credential. |

### Board ↔ OpenAI Realtime

- Prefer a direct TLS WebSocket if the selected OpenAI Realtime endpoint accepts an ephemeral
  credential from this client. Prove this in a connection spike before implementing audio
  streaming. If not supported, evaluate a direct WebRTC connection with client-secret
  authentication and measure viability on the ESP32-S3. Do not fall back to putting the standard
  OpenAI key on the board.
- For the WebSocket path, target signed little-endian PCM16 at 24 kHz mono for both input and output.
  Convert the mic's I2S samples before sending base64 PCM in `input_audio_buffer.append`. Decode
  `response.output_audio.delta` into a bounded playback buffer. If WebRTC is selected, negotiate
  its media codec separately and keep the board's capture/playback PCM boundary explicit.
- Start with manual turn control: press to record, release to commit input and request a reply.
  Mute the mic during playback unless explicitly starting a new turn. Validate interruptions and
  acoustic feedback on the bench before trying VAD.

### Board ↔ I2S hardware

Use the [existing breadboard pin map](../README.md#pin-map) as a reference, not as a confirmed map
for the new build. Fill in the final GPIOs after validating the board silkscreen and wiring.

| Device | Signals | Realtime GPIO assignment |
| --- | --- | --- |
| INMP441 | SCK, WS, SD | TBD; reference GPIO15, GPIO16, GPIO17 |
| MAX98357A | BCLK, LRC, DIN | TBD; reference GPIO5, GPIO6, GPIO7 |
| Push-to-talk | BOOT | TBD; reference GPIO0 |

Use a shared ground. Power the mic from 3.3 V and the amp from 5 V as in the
[bench guide](bench-test.md#2-wire-the-breadboard-about-15-min-usb-unplugged). Connect the speaker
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
| M3.2 | Voice conversation | Implement push-to-talk turn control and evaluate VAD | firmware | Press and release complete a turn without playback feeding back into the mic. Record whether VAD is worth pursuing later. |
| M4.1 | Demo readiness | Run end-to-end Realtime voice QA | qa | Record several successful turns and response latency. Exercise Wi-Fi loss, token expiry, clipping, and playback recovery. Verify that the board and logs contain no OpenAI API key. |
| M4.2 | Demo readiness | Produce a demo video and build write-up | content | Capture a working conversation and explain the wiring, credential flow, and known limitations with no secrets visible. |

## Assets

- Project Google Drive folder: **TBD**. Add the shared folder URL when available.
- [Breadboard bench guide](bench-test.md) and [wiring image](wiring.png).
- [Original ElevenLabs architecture source](architecture.excalidraw).
- [GitHub social preview artwork](social-preview.png).

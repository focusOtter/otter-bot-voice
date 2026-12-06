# Otter Bot Voice

![Otter Bot Voice: Realtime voice on ESP32-S3](docs/social-preview.png)

Talk to OpenAI Realtime models through an ESP32-S3 with an I2S microphone and speaker.

**Status:** The hardware has arrived. The OpenAI Realtime firmware (`firmware/otter_realtime/`)
compiles but hasn't been bench-tested yet; the token server is built separately. The ElevenLabs
prototype remains available as a bench-test reference.

## Architecture

The token server uses the OpenAI API key to mint short-lived client credentials. The board uses a
client credential to open its own Realtime connection. The token server never handles audio and the
board never holds the OpenAI API key.

```mermaid
flowchart LR
    Mic["ICS-43434 microphone"] -->|I2S| Board["ESP32-S3"]
    Board -->|I2S| Speaker["MAX98357A amp and speaker"]
    Board <-->|HTTPS token request and response| Token["Token server"]
    Token <-->|HTTPS client secret creation| OpenAI["OpenAI Realtime"]
    Board <-->|Realtime audio and events over TLS| OpenAI
```

## Parts

| Part | What arrived | Notes |
| --- | --- | --- |
| Board | FORIOT ESP32-S3 N16R8 DevKitC (headers soldered) | Snap the antenna on |
| Amp | SATUY MAX98357A I2S 3 W class-D breakout | Solder the header strip |
| Mic | ICS-43434 I2S MEMS mic module (INMP441 wires the same) | Solder the header strip |
| Call button | 6 mm tactile switch | Straddles the breadboard gap |
| Speaker | Gikfun 40 mm 4 Ω 3 W (EK1794) | Goes in the amp's screw terminal |
| Misc | Two half-size breadboards, ~16 jumpers, USB-C cable | USB power only |

## Pin map

| ESP32-S3 (left header J1) | MAX98357A | ICS-43434 / INMP441 |
| --- | --- | --- |
| 5V | VIN | |
| 3V3 | | VDD |
| G | GND | GND, L/R |
| GPIO5 | BCLK | |
| GPIO6 | LRC | |
| GPIO7 | DIN | |
| GPIO15 | | SCK |
| GPIO16 | | WS |
| GPIO17 | | SD |
| GPIO4 | tactile call button to GND (BOOT/GPIO0 also works) | |

Leave the amp's GAIN and SD pins unconnected (9 dB gain, amp on). Never wire the mic to 5V.

![Breadboard wiring](docs/breadboard.png)

## Getting started

- **Today:** Follow the [breadboard bench guide](docs/bench-test.md) for soldering, wiring,
  flashing, the speaker, mic and loopback checks, and a one-button Realtime call.
- **Token server:** Deploy it with the OpenAI key and a device token stored server-side.
- **Realtime firmware:** Same IDE setup and board options as the bench guide, then:
  1. Copy `firmware/otter_realtime/secrets.example.h` to `secrets.h` and fill in the Wi-Fi name and
     password, `TOKEN_SERVER_URL` (`https://.../v1/realtime/token`) and `DEVICE_TOKEN`.
  2. Flash `firmware/otter_realtime/otter_realtime.ino`:
     ```bash
     arduino-cli compile --upload -p /dev/cu.usbserial-XXXX \
       -b "esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" firmware/otter_realtime
     ```
  3. Run `t`, `m` and `l` in the Serial Monitor (115200 baud) to check the speaker and mic.
  4. Press the call button (GPIO4) or BOOT to call. The LED turns amber while connecting, then green, and the otter says hello.
     Talk normally; the server hears when you stop. The LED is blue while the otter talks, and the
     mic is muted then so it can't hear itself. Press the button again to hang up. Calls end on their own
     after 10 minutes.

  On the perfboard, keep the momentary switch from GPIO4 to GND. GPIO4 isn't a strapping pin,
  so holding it at power-up is safe (holding BOOT puts the board in download mode).
  Host tests for the call logic: `g++ -std=c++17 -I firmware/otter_realtime firmware/test/test_call_logic.cpp -o /tmp/t && /tmp/t`.

The [project plan](docs/PLAN.md) defines the proposed interfaces and milestones.
Follow [GitHub Issues](https://github.com/focusOtter/otter-bot-voice/issues) for individual tasks.
See the [OpenAI Realtime guide](https://developers.openai.com/api/docs/guides/realtime) for API details.

## Repo layout

```
firmware/otter_realtime/ OpenAI Realtime firmware: one-button calls via the token server
firmware/test/          Host tests for the firmware's call logic
firmware/otter_voice/   Existing Arduino and ElevenLabs prototype
agent/                  Existing ElevenLabs agent configuration
docs/                   Realtime plan, social preview, and original bench-test assets
tools/                  Existing agent smoke test and diagram generators
```

The [original architecture diagram](docs/architecture.svg) and
[editable source](docs/architecture.excalidraw) describe the ElevenLabs prototype only.

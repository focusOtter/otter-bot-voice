# Otter Bot Voice

![Otter Bot Voice: Realtime voice on ESP32-S3](docs/social-preview.png)

Talk to OpenAI Realtime models through an ESP32-S3 with an I2S microphone and speaker.

**Status:** The hardware has arrived and the [token server](server/README.md) is built. The OpenAI
Realtime firmware is in progress. The existing ElevenLabs prototype remains available as a bench-test reference.

## Architecture

The token server uses the OpenAI API key to mint short-lived client credentials. The board uses a
client credential to open its own Realtime connection. The token server never handles audio and the
board never holds the OpenAI API key.

```mermaid
flowchart LR
    Mic["INMP441 microphone"] -->|I2S| Board["ESP32-S3"]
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
| Mic | INMP441 I2S MEMS mic module | Solder the header strip |
| Speaker | Gikfun 40 mm 4 Ω 3 W (EK1794) | Goes in the amp's screw terminal |
| Misc | Half-size breadboard, ~12 jumpers, USB-C cable | USB power only |

## Pin map

| ESP32-S3 (left header J1) | MAX98357A | INMP441 |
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
| BOOT button (GPIO0) | push-to-talk | |

Leave the amp's GAIN and SD pins unconnected (9 dB gain, amp on). Never wire the mic to 5V.

![Wiring](docs/wiring.png)

## Getting started

- **Today:** Follow the [breadboard bench guide](docs/bench-test.md) for soldering, wiring, and the
  speaker tone, mic level, and loopback checks. Its conversation instructions still use ElevenLabs.
- **When the Realtime firmware is ready:** Configure 2.4 GHz Wi-Fi and the token server URL, then
  flash the new firmware. Build, flash, and provisioning commands will be added here.
- **Token server:** Follow [server/README.md](server/README.md) to store the OpenAI key
  server-side and create a device token for the board.

The [project plan](docs/PLAN.md) defines the proposed interfaces and milestones.
Follow [GitHub Issues](https://github.com/focusOtter/otter-bot-voice/issues) for individual tasks.
See the [OpenAI Realtime guide](https://developers.openai.com/api/docs/guides/realtime) for API details.

## Repo layout

```
firmware/otter_voice/   Existing Arduino and ElevenLabs prototype
agent/                  Existing ElevenLabs agent configuration
server/                 Realtime token server (Node.js, no dependencies)
docs/                   Realtime plan, social preview, and original bench-test assets
tools/                  Existing agent smoke test and diagram generators
```

The [original architecture diagram](docs/architecture.svg) and
[editable source](docs/architecture.excalidraw) describe the ElevenLabs prototype only.

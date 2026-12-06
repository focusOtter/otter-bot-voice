# Bench test: one-button OpenAI Realtime call on a breadboard

About 60 to 90 minutes the first time, most of it soldering. Power comes from USB only. Michael does
every step here on the bench; none of it has been run on real hardware yet.

## 0. What you need

- Everything in the [parts table](../README.md#parts): ESP32-S3 N16R8 DevKitC, MAX98357A amp,
  INMP441 mic, 40 mm 4 Ω speaker, one 6 mm tactile switch,
  a half-size breadboard and about 16 jumpers.
- The Pinecil, solder, flush cutters and the header strips from the amp and mic bags.
- A Mac with [Arduino IDE 2](https://www.arduino.cc/en/software) or `arduino-cli`, and a USB-C data cable.
- Your 2.4 GHz Wi-Fi name and password (the ESP32-S3 can't join 5 GHz).
- For the call itself (step 5 only): the deployed token server's URL and its `DEVICE_TOKEN`. The
  OpenAI API key stays on the server and never goes on the board. Steps 1 to 4 work without them.

## 1. Solder the headers (about 30 min)

Follow the [First Soldering Session Guide](https://docs.google.com/document/d/1tdPMQEAPjI0QWa7ej5oEV0HyoV3aXKeF2Xji-4P-hq8/edit).

1. Push a header strip, long pins down, into the breadboard, and drop the board on top so the pins
   poke up through its holes. The breadboard holds everything straight while you solder.
2. Solder the INMP441's 6 pins with the mic hole facing up, away from the breadboard.
3. Solder the MAX98357A's 7-pin row (LRC, BCLK, DIN, GAIN, SD, GND, VIN). If the speaker screw
   terminal came loose in the bag, solder it on too, with its openings facing outward.
4. Check every joint is a shiny little cone and no two neighbouring pins are bridged.

## 2. Wire the breadboard (about 20 min, USB unplugged)

![Breadboard wiring](breadboard.png)

The ESP32-S3 DevKitC is too wide for one half-size breadboard, so it sits on its own (breadboard A,
or two boards side by side) and the audio parts go on breadboard B. Hole names below are for B
(rows 1 to 30, columns a to j, rails marked + and -). Use the labels printed on each board's
silkscreen, not header positions: clone boards and mic breakouts reorder pins.

1. If your board has an IPEX antenna jack (a tiny gold socket by the module), snap the Wi-Fi antenna on.
2. **Rails.** ESP32 `5V` to B's right + rail, `3V3` to B's left + rail, `G` to both - rails. Add one
   jumper between the two - rails so every ground is shared.
3. **Amp** (header in column f, rows 1 to 7, LRC at the top; the board hangs over a to e):

   | Amp pin | Goes to |
   | --- | --- |
   | LRC | GPIO6 |
   | BCLK | GPIO5 |
   | DIN | GPIO7 |
   | GAIN | nothing (9 dB) |
   | SD | nothing (amp on) |
   | GND | right - rail |
   | VIN | right + rail (**5V**) |

4. **Mic** (header in column e, rows 22 to 27, hole facing up; the board hangs over f to j). Go by the
   labels on the mic board: pin order varies between INMP441 makers.

   | Mic pin | Goes to |
   | --- | --- |
   | SCK | GPIO15 |
   | WS | GPIO16 |
   | L/R | left - rail (GND = left channel) |
   | SD | GPIO17 |
   | VDD | left + rail (**3V3, never 5V**) |
   | GND | left - rail |

5. **Call button.** Straddle the centre gap with the tactile switch, legs in e13, e15, f13 and f15.
   Wire a13 to GPIO4 and j15 to the right - rail. The onboard BOOT button also works as the call
   button, so you can test before this is wired.
6. **Speaker.** Red wire into the amp's `+` terminal, black into `-`, and tighten the screws.
7. Before plugging in, check: mic VDD on 3V3, amp VIN on 5V, both - rails joined, and nothing on
   GPIO35, 36 or 37 (PSRAM) or on GPIO0, 3, 45 or 46 (strapping pins).

## 3. Flash the firmware (about 10 min)

1. Arduino IDE > Boards Manager: install **esp32 by Espressif Systems** 4.0.0.
2. Library Manager: install **ArduinoJson** by Benoit Blanchon (v7).
3. Open `firmware/otter_realtime/otter_realtime.ino`.
4. Copy `secrets.example.h` to `secrets.h` in the same folder and fill in `WIFI_SSID`, `WIFI_PASS`,
   `TOKEN_SERVER_URL` (`https://.../v1/realtime/token`) and `DEVICE_TOKEN`. `secrets.h` is
   gitignored; never commit or paste it. Placeholders are fine until the token server is up.
5. Tools menu:
   - Board: **ESP32S3 Dev Module**
   - Flash Size: **16MB (128Mb)**
   - PSRAM: **OPI PSRAM**
   - Partition Scheme: **16M Flash (3MB APP/9.9MB FATFS)**
   - USB CDC On Boot: **Disabled**
6. Plug the USB-C cable into the port labelled **UART** (some boards say COM), pick its port and
   click Upload. If the upload never starts, hold BOOT, tap RST, release BOOT, then try again.
7. Open Serial Monitor at **115200** baud. You should see the `=== Otter Bot Voice ===` menu.

Same thing from Terminal on the Mac (`arduino-cli board list` shows the port name):

```bash
arduino-cli core install esp32:esp32@4.0.0
arduino-cli lib install ArduinoJson
arduino-cli compile --upload -p /dev/cu.usbserial-XXXX \
  -b "esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" firmware/otter_realtime
arduino-cli monitor -p /dev/cu.usbserial-XXXX -c baudrate=115200
```

## 4. Hardware checks

Type a letter in the Serial Monitor's input box and press Enter.

| Key | Test | Pass |
| --- | --- | --- |
| `t` | Tone | Three rising beeps from the speaker |
| `m` | Mic level, 10 s | Quiet room below about -60 dBFS; talking at arm's length -35 to -20; a clap spikes the bar |
| `l` | Loopback | Talk for 4 s, then hear yourself played back |

`+`/`-` change the volume, and `]`/`[` make the mic louder or quieter. The board prints
`Mic found on the left slot` the first time it hears the mic.

## 5. Make a call

Needs the token server deployed and its URL and device token in `secrets.h`.

1. Press the call button (or BOOT, or type `c`). The LED turns **amber** while the board joins
   Wi-Fi, fetches a call token and connects. Pressing again now cancels the call.
2. The LED turns **green** and the otter says hello. Talk normally; there is no wake word and no
   button to hold. The server hears when you stop.
3. After you stop, the LED goes **amber** while the otter thinks, then **blue** while it talks. The
   mic is muted while it talks, so it can't hear itself. The serial monitor shows both sides as text.
4. Press the same button again to hang up; the LED turns off. Calls also end on their own after
   10 minutes.

Pass: one press starts a call, a few back-and-forth turns work without the otter answering itself,
and the next press ends it.

## Troubleshooting

| Symptom | Fix |
| --- | --- |
| No beeps | Amp VIN on 5V (not 3V3), grounds shared, BCLK/LRC/DIN not swapped, speaker screws tight |
| Distorted or very loud tone | Press `-` a few times |
| Mic meter stuck near -120 dBFS | SCK/WS swapped, SD not on GPIO17, L/R floating, or the mic was on 5V (a 5V mic may be dead) |
| Call starts by itself, or every press is ignored | Button rotated: turn it 90° so it straddles the gap as in the diagram |
| Board resets while the otter talks | The USB port can't supply enough current. Use a powered hub or wall charger, or turn the volume down |
| `WARNING: no PSRAM` | Tools > PSRAM > OPI PSRAM, then reflash |
| Wi-Fi failed | 2.4 GHz network, antenna on, and the SSID typed exactly |
| Stuck after `Getting a call token...` | Token server URL wrong, server down, or `DEVICE_TOKEN` doesn't match the server's |
| `OpenAI error: ...` | The token server's OpenAI key or model is wrong; check the server logs |
| LED never lights | Your board is a v1.1 with the RGB LED on GPIO38: set `STATUS_LED = 38` in `otter_realtime.ino` and reflash. Everything else works without the LED |

Regenerate the diagram with `python3 tools/draw_breadboard.py` (needs `pip install cairosvg` for the PNG).

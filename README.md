# Mini Music Player

A tiny standalone MP3 player built on a **LilyGO T-Display S3** and a **DFPlayer Mini**, with a from-scratch DFPlayer driver instead of a third-party library. Two onboard buttons handle everything — shuffle playback, previous/restart, and volume — and the built-in screen shows what's playing.

Vibe-coded with [Claude Code](https://claude.com/claude-code).

## Why a driver from scratch?

The DFPlayer Mini talks over a dead-simple UART frame protocol (start byte, command, parameter, checksum, end byte). Rather than pull in an existing Arduino library, this project implements that protocol directly — encoding, checksum, and a resync-safe frame parser for the module's replies and unsolicited events (track finished, SD card inserted/removed, errors). See [`lib/DFPlayerMini`](lib/DFPlayerMini).

## Features

- **Shuffle by default** — the ESP32 (not the DFPlayer's own random mode) picks the next track, so the screen always knows what's actually playing. Avoids repeating the same song twice in a row.
- **Two-button control**
  - **KEY (GPIO14)**: short press → next random song. Hold → volume up.
  - **BOOT (GPIO0)**: short press → restart current song; press again within 3 s → actually go back to the previous song. Hold → volume down.
- **Auto-advance** when a track finishes (with de-duplication, since the DFPlayer reports "finished" twice per track).
- **Live SD card detection** — handles hot insert/remove and re-queries the track count.
- **On-screen status**: track number / total tracks, shuffle indicator, and a volume bar, drawn flicker-free via an off-screen sprite.

## Hardware

- [LilyGO T-Display S3](https://github.com/Xinyuan-LilyGO/T-Display-S3) (ESP32-S3, built-in 170x320 ST7789 display, two onboard buttons)
- DFPlayer Mini MP3 module + microSD card loaded with `.mp3` files
- A speaker (or headphones) wired to the DFPlayer's output

### Wiring

| DFPlayer pin | ESP32-S3 pin |
|---|---|
| RX | GPIO1 |
| TX | GPIO2 |
| VCC | 5V |
| GND | GND |

The display and buttons are already wired on-board — no extra connections needed there.

## Project layout

```
lib/DFPlayerMini/     - hand-written DFPlayer driver (UART protocol, commands, queries, events)
src/main.cpp          - button handling, shuffle logic, and the on-screen UI
platformio.ini        - board, framework, and TFT_eSPI display configuration
```

## Building

This is a [PlatformIO](https://platformio.org/) project.

```
pio run              # build
pio run -t upload    # flash to the board
pio device monitor   # serial log (115200 baud)
```

> Note: GPIO0 is the board's BOOT button. Holding it while powering on puts the ESP32 into flashing mode — that's normal and only matters at boot. Once running, it behaves like any other button.

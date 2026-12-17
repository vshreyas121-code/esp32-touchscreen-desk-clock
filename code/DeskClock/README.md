# Desk Clock Firmware

This is the PlatformIO firmware project for the ESP32 touchscreen desk clock.
The separate display/touch test project is in `code/ESP32_TouchTest`.

The firmware uses the DFR1092 display and GT911 touchscreen, connects to Wi-Fi
for time synchronization, and provides a home screen with a clock, timer, and
settings page. After the configured idle delay, the clock enters Ambient mode.
One tap shows Peek mode; a second tap within 800 ms fully wakes the screen.
The optional SEN0670 learned gesture can also wake it.

## Features

- **Clock:** Shows the current time and date after Wi-Fi/NTP synchronization.
- **Timer:** Focus, short-break, and long-break presets, adjustable from 1 to 99
  minutes, with pause/resume, cancel, and an animated progress ring. The timer
  continues while Ambient or Peek is displayed.
- **Timer alert:** A repeating two-tone passive-buzzer alert on GPIO 4 when the
  timer ends. Stop it from the completion screen or Peek.
- **Ambient and Peek:** Ambient displays animated eyes. Peek displays the clock
  and, when a timer is active, its remaining time and progress ring. Double-tap
  within 800 ms to return directly to full-brightness Active mode.
- **Settings:** Adjust Ambient brightness (8–128, step 8), idle delay before
  Ambient (15–300 seconds, step 15), and Peek duration (3–15 seconds). Settings
  are saved in ESP32 nonvolatile storage.
- **Optional gesture wake:** The SEN0670 is configured for learned gesture ID
  1. Wake requires similarity of at least 85 and two consecutive detections
  within one second to reduce accidental activation. If intentional gestures
  are missed, tune `WAKE_GESTURE_MIN_SCORE` in `src/desk_clock.h`.

The display, touchscreen, SEN0670 UART, and buzzer pin connections are listed in
the [touch-test wiring guide](../ESP32_TouchTest/README.md). The SEN0670 is
optional; the clock and touchscreen work without it. Set the SEN0670 mode
switch to UART and connect TX/RX crossed as shown in the wiring guide.

## Source layout

The firmware is split into independently compiled C++ files under `src`:

- `desk_clock.cpp` contains setup, the main loop, and touch-driven app flow.
- `desk_clock_timer.cpp` handles timer drawing, progress, and buzzer alerts.
- `desk_clock_ambient.cpp` handles Ambient eyes and Peek display.
- `desk_clock_modes.cpp` handles device modes, gesture polling, and settings.
- `desk_clock_screens.cpp` draws screens and manages Wi-Fi and settings input.
- `desk_clock_clock_ui.cpp` contains shared clock and text drawing helpers.
- `desk_clock_state.cpp` owns shared hardware and application state.
- `desk_clock.h` declares shared types, state, and feature interfaces.

## CAD models

The repository-root `CAD` folder contains the STL files for the desk clock
enclosure and components: `Base.stl`, `Body.stl`, `Plate.stl`, and
`Plate Cap.stl`.

## Build and upload

Open this folder in VS Code with the PlatformIO IDE extension, select the
`esp32dev` environment, then build and upload. The first build downloads the
ESP32 Arduino platform and the configured DFRobot libraries. Open the serial
monitor at 115200 baud for startup and Wi-Fi status messages.

Before building, copy `wifi_credentials.example.h` to `wifi_credentials.h` and
set your network name and password. The local credentials file is ignored by
Git and should not be committed. The ESP32 requires a 2.4 GHz Wi-Fi network.
If connection attempts time out, check the network name/password and verify
that the network offers 2.4 GHz access.

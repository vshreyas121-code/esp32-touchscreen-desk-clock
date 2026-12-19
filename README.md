# ESP32 Touchscreen Desk Clock

Firmware and 3D-printable parts for an ESP32 touchscreen desk clock built
around the DFRobot DFR1092 display and GT911 touchscreen.

The clock synchronizes time over Wi-Fi and provides clock, timer, settings,
Ambient, and Peek screens. An optional SEN0670 gesture sensor can wake the
display, and a passive buzzer signals when a timer ends.

## Repository contents

- [`code/DeskClock/`](code/DeskClock/) — PlatformIO firmware project.
- [`code/ESP32_TouchTest/`](code/ESP32_TouchTest/) — minimal display and touch
  test project, including wiring instructions.
- [`CAD/`](CAD/) — STL models for the enclosure and components:
  [`Base.stl`](CAD/Base.stl), [`Body.stl`](CAD/Body.stl),
  [`Plate.stl`](CAD/Plate.stl), and [`Plate Cap.stl`](CAD/Plate%20Cap.stl).
- [`PCB/`](PCB/) — optional PCB fabrication package
  ([`DeskClockPCB.zip`](PCB/DeskClockPCB.zip)).

The PCB is optional and is designed to pair with the enclosure CAD models.
The clock can be built without using the optional PCB. The ZIP contains the
board fabrication outputs, including Gerber and drill files, a bill of
materials, and component placement data.

## Photos

### Finished clock

**Demo video:** [Watch the clock in use on YouTube](https://youtu.be/vy_ddPJJ0HI)

| | |
|---|---|
| ![Front view](media/photos/front-view.jpg) | ![Back, with the USB-C power port](media/photos/back-usb-c-power-port.jpg) |
| **Front.** Touchscreen on the right, gesture camera on the left. | **Back.** USB-C port for the wall adapter. |
| ![Right side with the power switch](media/photos/right-side-power-switch.jpg) | ![Left side](media/photos/left-side-view.jpg) |
| **Right side.** Rocker power switch. | **Left side.** Cutout for the ESP32's USB port. |

### Inside

| | |
|---|---|
| ![Carrier PCB with the power modules and switch](media/photos/pcb-disassembled-power-modules.jpg) | ![Carrier PCB with the ESP32 and the display wiring](media/photos/pcb-disassembled-esp32-and-display-wiring.jpg) |
| **Carrier PCB, power side.** Rocker switch, step-down converter and USB-C power board wired to the headers. | **Carrier PCB with the ESP32.** The display, camera and power wiring connected on the bench. |

## Getting started

1. Install the PlatformIO IDE extension for VS Code.
2. Open [`code/DeskClock/`](code/DeskClock/) as the PlatformIO project.
3. Copy `wifi_credentials.example.h` to `wifi_credentials.h` in that folder
   and enter your Wi-Fi name and password. Keep the credentials file private;
   it is ignored by Git.
4. Connect the ESP32, select the `esp32dev` environment, then build and upload
   with PlatformIO. Open the serial monitor at 115200 baud for startup status.

The ESP32 needs a 2.4 GHz Wi-Fi network for time synchronization.

## Documentation

- [Assembly guide (PDF): materials, tools and step-by-step build](docs/Assembly-Guide.pdf)
- [Firmware features, source layout, and build details](code/DeskClock/README.md)
- [Display, touchscreen, sensor, and buzzer wiring](code/ESP32_TouchTest/README.md)

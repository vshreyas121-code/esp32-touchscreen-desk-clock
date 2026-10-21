# Desk Clock Firmware

This is the separate PlatformIO project for the desk clock application. The
touch test remains in `code/ESP32_TouchTest/ESP32_TouchTest`.

The starter initializes the DFR1092 display and GT911 touch controller using
the same pins and rotation as the touch-test project. It intentionally draws
nothing and leaves the main loop empty so the clock UI and behavior can be
implemented here.

## Build and upload

Open this folder in VS Code with the PlatformIO IDE extension, then build and
upload the `esp32dev` environment. The first build downloads the ESP32 Arduino
platform and DFRobot_GDL dependency. Open the serial monitor at 115200 baud for
startup messages.

The display wiring and controller details are documented in the touch-test
project README.

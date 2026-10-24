# Desk Clock Firmware

This is the separate PlatformIO project for the desk clock application. The
touch test remains in `code/ESP32_TouchTest`.

The firmware initializes the DFR1092 display and GT911 touch controller using
the same pins and rotation as the touch-test project. At startup it attempts to
connect to Wi-Fi without blocking the UI; the connected screen appears
automatically when a connection is established. A timeout shows a retry button.

## Build and upload

Open this folder in VS Code with the PlatformIO IDE extension, then build and
upload the `esp32dev` environment. The first build downloads the ESP32 Arduino
platform and DFRobot_GDL dependency. Open the serial monitor at 115200 baud for
startup messages.

The display wiring and controller details are documented in the touch-test
project README.

Before building, copy `wifi_credentials.example.h` to `wifi_credentials.h` and
set your network name and password. The local credentials file is ignored by
Git and should not be committed.

The ESP32 requires a 2.4 GHz Wi-Fi network. If connection attempts time out,
check that the configured network name and password are correct and that the
network offers 2.4 GHz access. Serial output at 115200 baud reports the
connection result and Wi-Fi status code.

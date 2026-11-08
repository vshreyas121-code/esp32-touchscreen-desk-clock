# ESP32 DFR1092 Display Test

A minimal PlatformIO Arduino project for the standard ESP32 DevKit / ESP32-WROOM-32 and DFRobot DFR1092 display. It initializes the documented ST7365P display driver and GT911 touch controller, then demonstrates a simple two-screen button interface. Tap **Next** on Home to switch to Screen 2, then tap **Back** to return. The button rectangles and coordinate checks illustrate touch hit-testing. It does not initialize the SD card, Wi-Fi, Bluetooth, or other hardware.

## Wiring

| Module pin / signal | ESP32 connection |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| CLK | GPIO18 |
| SI | GPIO23 |
| SO (SPI MISO) | GPIO13 |
| SCR_CS | GPIO27 |
| RST | GPIO26 |
| DC | GPIO25 |
| BL | GPIO32 |
| SCL | GPIO22 |
| SDA | GPIO21 |
| SEN0670 C/R (UART RXD) | ESP32 TX2 (GPIO17) |
| SEN0670 D/T (UART TXD) | ESP32 RX2 (GPIO16) |
| INT | GPIO33 |
| SD_CS | Not connected |
| TP_R (touch reset) | GPIO19 |
| Passive buzzer signal (clock firmware) | GPIO4 |
| Passive buzzer ground (clock firmware) | GND |

The buzzer connections apply to the desk clock firmware, not this minimal
display test. Check the buzzer's voltage and current requirements; use a
transistor or suitable driver if it draws more current than an ESP32 GPIO can
safely provide.

The SEN0670 is optional and is used only by the desk clock firmware. Set its
mode switch to UART, then power-cycle it. UART keeps the touchscreen's I2C bus
(GPIO21/GPIO22) dedicated to the GT911 touch controller. TX and RX are crossed:
ESP32 TX2 connects to sensor C/R (RXD), and sensor D/T (TXD) connects to ESP32
RX2. Connect sensor ground to ESP32 ground. The sensor's WAKEUP pin is not
required by the desk clock firmware.

## Build and upload in VS Code

1. Open this folder in VS Code and install the recommended PlatformIO IDE extension if prompted.
2. Connect the ESP32 over USB and select the `esp32dev` PlatformIO environment.
3. Run PlatformIO: Build, then PlatformIO: Upload. PlatformIO will download the ESP32 Arduino platform and DFRobot_GDL dependency on first build.
4. Open PlatformIO: Serial Monitor at 115200 baud. The monitor prints a message when either demo button is clicked.

The project can also be built from a terminal with `pio run`, uploaded with `pio run -t upload`, and monitored with `pio device monitor -b 115200`.

## Verified driver references

- [DFRobot DFR1092 wiki and examples](https://wiki.dfrobot.com/dfr1092/)
- [DFRobot DFR1092 basic display example](https://wiki.dfrobot.com/dfr1092/docs/23472/)
- [Official DFRobot_GDL source](https://github.com/DFRobot/DFRobot_GDL)

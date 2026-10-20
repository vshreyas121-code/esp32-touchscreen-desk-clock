#include <Arduino.h>
#include <SPI.h>
#include <DFRobot_GDL.h>
#include <DFRobot_Touch.h>

static constexpr uint8_t TFT_SCK = 18;
static constexpr uint8_t TFT_MISO = 19;
static constexpr uint8_t TFT_MOSI = 23;
static constexpr uint8_t TFT_CS = 27;
static constexpr uint8_t TFT_RST = 26;
static constexpr uint8_t TFT_DC = 25;
static constexpr uint8_t TFT_BL = 32;
static constexpr uint8_t TOUCH_RST = 13;
static constexpr uint8_t TOUCH_INT = 33;

DFRobot_ST7365P_320x480_HW_SPI screen(TFT_DC, TFT_CS, TFT_RST, TFT_BL);
DFRobot_Touch_GT911_IPS touch(0x5D, TOUCH_RST, TOUCH_INT);

void drawStartupScreen()
{
  screen.fillScreen(COLOR_RGB565_BLACK);
  screen.fillRect(0, 0, 480, 66, COLOR_RGB565_NAVY);

  screen.setTextWrap(false);
  screen.setTextSize(2);
  screen.setTextColor(COLOR_RGB565_WHITE);
  screen.setCursor(92, 24);
  screen.print("ESP32 touchscreen test");

  screen.setTextSize(1);
  screen.setTextColor(COLOR_RGB565_LGRAY);
  screen.setCursor(20, 88);
  screen.print("DFR1092 display check - ST7365P over SPI");

  screen.fillRect(36, 130, 110, 70, COLOR_RGB565_RED);
  screen.fillRect(185, 130, 110, 70, COLOR_RGB565_GREEN);
  screen.fillRect(334, 130, 110, 70, COLOR_RGB565_BLUE);
  screen.fillCircle(100, 260, 32, COLOR_RGB565_YELLOW);
  screen.fillTriangle(240, 225, 205, 290, 275, 290, COLOR_RGB565_CYAN);
  screen.drawRoundRect(330, 228, 90, 64, 12, COLOR_RGB565_MAGENTA);
}

void setup()
{
  Serial.begin(115200);
  delay(250);
  Serial.println();
  Serial.println("DFR1092 display test starting");
  Serial.println("SPI pins: SCK=18, MISO=19, MOSI=23, CS=27");
  Serial.println("Control pins: RST=26, DC=25, BL=32");
  Serial.println("Touch pins: SDA=21, SCL=22, RST=13, INT=33");

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  Serial.println("Backlight enabled");

  screen.begin();
  screen.setRotation(3);
  touch.setRotation(3);
  touch.begin();
  drawStartupScreen();

  Serial.printf("Display initialized: %d x %d (landscape)\n", screen.width(), screen.height());
  Serial.println("Touch initialized; tap the screen to print touch points.");
  Serial.println("If the screen stays blank, check power, pin connections, and the display module identity.");
}

void loop()
{
  static bool wasTouched = false;
  static uint32_t lastReport = 0;

  const String points = touch.scan();
  const bool isTouched = !points.startsWith("255,");

  if (isTouched && millis() - lastReport >= 100)
  {
    Serial.print("Touch point(s): ");
    Serial.println(points);
    lastReport = millis();
  }
  else if (!isTouched && wasTouched)
  {
    Serial.println("Touch released");
  }

  wasTouched = isTouched;
  delay(20);
}

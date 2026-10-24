#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <DFRobot_GDL.h>
#include <DFRobot_Touch.h>

static constexpr uint8_t TFT_CS = 27;
static constexpr uint8_t TFT_RST = 26;
static constexpr uint8_t TFT_DC = 25;
static constexpr uint8_t TFT_BL = 32;
static constexpr uint8_t TOUCH_RST = 13;
static constexpr uint8_t TOUCH_INT = 33;

DFRobot_ST7365P_320x480_HW_SPI screen(TFT_DC, TFT_CS, TFT_RST, TFT_BL);
DFRobot_Touch_GT911_IPS touch(0x5D, TOUCH_RST, TOUCH_INT);

struct Button
{
  int16_t x;
  int16_t y;
  int16_t width;
  int16_t height;
};

enum class DemoScreen
{
  Home,
  Timer_Setup,
  Running_Timer,
  Timer_Complete,
  Clock,
  //Eventually Sleep after 30 seconds animated screen
};

// Home Screen Buttons
static constexpr Button TIMER_BUTTON = {16, 264, 144, 48};
static constexpr Button CLOCK_BUTTON = {320, 264, 144, 48};

// Timer_Setup Screen Buttons
static constexpr Button FOCUS_BUTTON = {16, 64, 144, 48};
static constexpr Button SHORT_BREAK_BUTTON = {168, 64, 144, 48};
static constexpr Button LONG_BREAK_BUTTON = {320, 64, 144, 48};
static constexpr Button MINUS_BUTTON = {64, 128, 56, 56};
static constexpr Button PLUS_BUTTON = {360, 128, 56, 56};
static constexpr Button START_BUTTON = {128, 200, 224, 48};

// Running_Timer Screen Buttons
static constexpr Button PAUSE_BUTTON = {128, 200, 224, 48};

// Timer_Complete Screen Buttons
static constexpr Button RESTART_BUTTON = {80, 64, 320, 48};
static constexpr Button HOME_BUTTON = {80, 128, 320, 48};

//GeneralClock Buttons
static constexpr Button BACK_BUTTON = {16, 8, 80, 48};

DemoScreen currentScreen = DemoScreen::Home;

bool contains(const Button &button, int16_t x, int16_t y)
{
  return x >= button.x && x < button.x + button.width &&
         y >= button.y && y < button.y + button.height;
}

uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue)
{
  return ((red & 0xF8) << 8) |
         ((green & 0xFC) << 3) |
         (blue >> 3);
}

void drawButton(const Button &button, const char *label)
{
  screen.fillRoundRect(button.x, button.y, button.width, button.height, 10, rgb565(28, 36, 44));
  screen.setTextColor(rgb565(241, 245, 244));
  screen.setTextSize(2);
  screen.setCursor(button.x + 38, button.y + 24);
  screen.print(label);
}

bool readFirstTouchPoint(int16_t &x, int16_t &y)
{
  const String points = touch.scan();
  if (points.startsWith("255,"))
  {
    return false;
  }

  const int idComma = points.indexOf(',');
  const int xComma = points.indexOf(',', idComma + 1);
  const int yComma = points.indexOf(',', xComma + 1);
  if (idComma < 0 || xComma < 0 || yComma < 0)
  {
    Serial.print("Unexpected touch data: ");
    Serial.println(points);
    return false;
  }

  x = points.substring(idComma + 1, xComma).toInt();
  y = points.substring(xComma + 1, yComma).toInt();
  return true;
}

void drawCurrentScreen()
{
  screen.fillScreen(rgb565(16, 20, 25));
  screen.setTextWrap(false);
  screen.setTextColor(rgb565(241, 245, 244));
  screen.setTextSize(3);

  if (currentScreen == DemoScreen::Home)
  {
    screen.setCursor(170, 100);
    screen.print("Home");
    return;
  }
  else if (currentScreen == DemoScreen::Timer_Setup)
  {
    screen.setCursor(140, 100);
    screen.print("Timer Setup");
    return;
  }
  else if (currentScreen == DemoScreen::Running_Timer)
  {
    screen.setCursor(140, 100);
    screen.print("Running Timer");
    return;
  }
  else if (currentScreen == DemoScreen::Timer_Complete)
  {
    screen.setCursor(140, 100);
    screen.print("Timer Complete");
    return;
  }
  else if (currentScreen == DemoScreen::Clock)
  {
    screen.setCursor(140, 100);
    screen.print("Clock");
    return;
  }
}

void setup()
{
  Serial.begin(115200);
  delay(250);
  Serial.println("Desk clock firmware starting");
  Serial.println("SPI pins: SCK=18, MISO=19, MOSI=23, CS=27");
  Serial.println("Control pins: RST=26, DC=25, BL=32");
  Serial.println("Touch pins: SDA=21, SCL=22, RST=13, INT=33");

  SPI.begin(18, 19, 23, 27);
  Wire.begin(21, 22);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  pinMode(TOUCH_INT, INPUT_PULLUP);

  screen.begin();
  screen.setRotation(3);
  touch.setRotation(3);
  touch.begin();

  Serial.println("Display and touch initialized; no UI is drawn yet.");
}

void loop()
{
  delay(20);
}

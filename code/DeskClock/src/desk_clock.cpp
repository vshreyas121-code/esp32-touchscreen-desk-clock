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
static constexpr Button RESTART_BUTTON = {220, 100, 100, 48};
static constexpr Button HOME_BUTTON = {80, 100, 100, 48};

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
    screen.setCursor(16, 16);
    screen.print("Date");
    drawButton(TIMER_BUTTON, "Timer");
    drawButton(CLOCK_BUTTON, "Clock");
    return;
  }
  else if (currentScreen == DemoScreen::Timer_Setup)
  {
    screen.setCursor(320, 16);
    screen.print("Timer");
    drawButton(BACK_BUTTON, "Back");
    drawButton(FOCUS_BUTTON, "Focus");
    drawButton(SHORT_BREAK_BUTTON, "Short Break");
    drawButton(LONG_BREAK_BUTTON, "Long Break");
    drawButton(MINUS_BUTTON, "-");
    drawButton(PLUS_BUTTON, "+");
    drawButton(START_BUTTON, "Start");
    return;
  }
  else if (currentScreen == DemoScreen::Running_Timer)
  {
    drawButton(HOME_BUTTON, "Home");
    drawButton(PAUSE_BUTTON, "Pause");
    return;
  }
  else if (currentScreen == DemoScreen::Timer_Complete)
  {
    screen.setCursor(140, 100);
    screen.print("Timer Complete");
    screen.setCursor(140, 150);
    screen.print("Take a break!");
    drawButton(RESTART_BUTTON, "Restart");
    drawButton(HOME_BUTTON, "Not Yet. Go Home");
    return;
  }
  else if (currentScreen == DemoScreen::Clock)
  {
    screen.setCursor(140, 100);
    screen.print("Clock");
    drawButton(BACK_BUTTON, "Back");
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
  drawCurrentScreen();

  Serial.println("Display and touch initialized; UI is drawn.");
}

void loop()
{
  static bool wasTouched = false;
  int16_t touchX = 0;
  int16_t touchY = 0;
  const bool isTouched = readFirstTouchPoint(touchX, touchY);

  if (isTouched && !wasTouched)
  {
    Serial.print("Touch detected at: ");
    Serial.print(touchX);
    Serial.print(", ");
    Serial.println(touchY);

    if (currentScreen == DemoScreen::Home)
    {
      if (contains(TIMER_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Timer_Setup;
        drawCurrentScreen();
      }
      else if (contains(CLOCK_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Clock;
        drawCurrentScreen();
      }
    }
    else if (currentScreen == DemoScreen::Timer_Setup)
    {
      if (contains(BACK_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Home;
        drawCurrentScreen();
      }
      else if (contains(FOCUS_BUTTON, touchX, touchY))
      {
        Serial.println("Focus button pressed");
      }
      else if (contains(SHORT_BREAK_BUTTON, touchX, touchY))
      {
        Serial.println("Short Break button pressed");
      }
      else if (contains(LONG_BREAK_BUTTON, touchX, touchY))
      {
        Serial.println("Long Break button pressed");
      }
      else if (contains(MINUS_BUTTON, touchX, touchY))
      {
        Serial.println("Minus button pressed");
      }
      else if (contains(PLUS_BUTTON, touchX, touchY))
      {
        Serial.println("Plus button pressed");
      }
      else if (contains(START_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Running_Timer;
        drawCurrentScreen();
        Serial.println("Start button pressed; timer started");
      }
    }
    else if (currentScreen == DemoScreen::Running_Timer)
    {
      if (contains(HOME_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Home;
        drawCurrentScreen();
      }
      else if (contains(PAUSE_BUTTON, touchX, touchY))
      {
        Serial.println("Pause button pressed; timer paused");
      }
    }
    else if (currentScreen == DemoScreen::Timer_Complete)
    {
      if (contains(RESTART_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Running_Timer;
        drawCurrentScreen();
        Serial.println("Restart button pressed; timer restarted");
      }
      else if (contains(HOME_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Home;
        drawCurrentScreen();
        Serial.println("Not Yet. Go Home button pressed; returning to home screen");
      }
    }
    else if (currentScreen == DemoScreen::Clock)
    {
      if (contains(BACK_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Home;
        drawCurrentScreen();
      }
      else if (contains(TIMER_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Timer_Setup;
        drawCurrentScreen();
      }
    }
  }

  wasTouched = isTouched;
  delay(20);
}

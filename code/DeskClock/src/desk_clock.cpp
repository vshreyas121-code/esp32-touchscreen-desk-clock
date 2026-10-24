#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <DFRobot_GDL.h>
#include <DFRobot_Touch.h>
#include <WiFi.h>
#include <time.h>
#include "../wifi_credentials.h"

static constexpr uint8_t TFT_CS = 27;
static constexpr uint8_t TFT_RST = 26;
static constexpr uint8_t TFT_DC = 25;
static constexpr uint8_t TFT_BL = 32;
static constexpr uint8_t TOUCH_RST = 13;
static constexpr uint8_t TOUCH_INT = 33;
static constexpr unsigned long WIFI_CONNECT_TIMEOUT_MS = 30000;

DFRobot_ST7365P_320x480_HW_SPI screen(TFT_DC, TFT_CS, TFT_RST, TFT_BL);
DFRobot_Touch_GT911_IPS touch(0x5D, TOUCH_RST, TOUCH_INT);

const char *ntpServer = "pool.ntp.org";
const long gmtOffset_sec = -6 * 3600; // Eastern Standard Time (EST)
const int daylightOffset_sec = 3600; // Daylight Saving Time offset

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
  WiFi_Connecting,
  WiFi_Connected,
  WiFi_Failed,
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
static constexpr Button PAUSE_BUTTON = {128, 200, 100, 48};
static constexpr Button CANCEL_BUTTON = {256, 200, 100, 48};

// Timer_Complete Screen Buttons
static constexpr Button RESTART_BUTTON = {220, 100, 100, 48};
static constexpr Button HOME_BUTTON = {80, 100, 100, 48};

//GeneralClock Buttons
static constexpr Button BACK_BUTTON = {16, 8, 80, 48};

//WiFi_Connected Buttons
static constexpr Button CONTINUE_BUTTON = {128, 200, 224, 48};
static constexpr Button RETRY_BUTTON = {128, 200, 224, 48};

DemoScreen currentScreen = DemoScreen::WiFi_Connecting;
unsigned long wifiConnectionStartedAt = 0;
bool timeSyncConfigured = false;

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

void drawCurrentScreen();

void printCurrentTime()
{
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
  {
    Serial.println("Failed to obtain time");
    return;
  }

  char timeString[9]; // HH:MM:SS
  strftime(timeString, sizeof(timeString), "%H:%M", &timeinfo);
  screen.setTextSize(5);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(timeString, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor(
      (screen.width() - textWidth) / 2 - textX,
      (screen.height() - textHeight) / 2 - textY);
  screen.print(timeString);
}

void printCurrentDate()
{
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
  {
    Serial.println("Failed to obtain time");
    return;
  }

  char dateString[11]; // MM-DD-YY
  strftime(dateString, sizeof(dateString), "%m/%d/%y", &timeinfo);
  screen.setTextSize(2);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(dateString, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor(16,16);
  screen.print(dateString);
}

void drawButton(const Button &button, const char *label)
{
  screen.fillRoundRect(button.x, button.y, button.width, button.height, 10, rgb565(28, 36, 44));
  screen.setTextColor(rgb565(241, 245, 244));
  screen.setTextSize(2);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(label, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor((button.width/2) + button.x - (textWidth / 2), (button.height/2) + button.y - (textHeight / 2));
  screen.print(label);
}

void startWiFiConnection()
{
  currentScreen = DemoScreen::WiFi_Connecting;
  wifiConnectionStartedAt = millis();
  drawCurrentScreen();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("Starting WiFi connection.");
}

void updateWiFiConnection()
{
  if (WiFi.status() == WL_CONNECTED)
  {
    if (!timeSyncConfigured)
    {
      configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
      timeSyncConfigured = true;
    }

    if (currentScreen == DemoScreen::WiFi_Connecting ||
        currentScreen == DemoScreen::WiFi_Failed)
    {
      currentScreen = DemoScreen::WiFi_Connected;
      drawCurrentScreen();
      Serial.print("WiFi connected. IP address: ");
      Serial.println(WiFi.localIP());
    }
    return;
  }

  if (currentScreen == DemoScreen::WiFi_Connected)
  {
    currentScreen = DemoScreen::WiFi_Connecting;
    wifiConnectionStartedAt = millis();
    drawCurrentScreen();
    Serial.println("WiFi disconnected; waiting for reconnection.");
  }

  if (currentScreen == DemoScreen::WiFi_Connecting &&
      millis() - wifiConnectionStartedAt >= WIFI_CONNECT_TIMEOUT_MS)
  {
    currentScreen = DemoScreen::WiFi_Failed;
    drawCurrentScreen();
    Serial.print("WiFi connection timed out. WiFi status: ");
    Serial.println(static_cast<int>(WiFi.status()));
  }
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
    drawButton(TIMER_BUTTON, "Timer");
    drawButton(CLOCK_BUTTON, "Clock");
    printCurrentTime();
    printCurrentDate();
    return;
  }
  else if (currentScreen == DemoScreen::Timer_Setup)
  {
    screen.setCursor(320, 16);
    screen.print("Timer");
    drawButton(BACK_BUTTON, "Back");
    drawButton(FOCUS_BUTTON, "Focus");
    drawButton(SHORT_BREAK_BUTTON, "Short");
    drawButton(LONG_BREAK_BUTTON, "Long");
    drawButton(MINUS_BUTTON, "-");
    drawButton(PLUS_BUTTON, "+");
    drawButton(START_BUTTON, "Start");
    return;
  }
  else if (currentScreen == DemoScreen::Running_Timer)
  {
    drawButton(CANCEL_BUTTON, "Cancel");
    drawButton(PAUSE_BUTTON, "Pause");
    return;
  }
  else if (currentScreen == DemoScreen::Timer_Complete)
  {
    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    screen.getTextBounds("Timer Complete", 0, 0, &textX, &textY, &textWidth, &textHeight);
    screen.setCursor((screen.width() - textWidth) / 2 - textX, (screen.height() - textHeight) / 2 - textY);
    screen.print("Timer Complete");
    screen.getTextBounds("Take a break!", 0, 0, &textX, &textY, &textWidth, &textHeight);
    screen.setCursor((screen.width() - textWidth) / 2 - textX, (screen.height() - textHeight) / 2 - textY + 50);
    screen.print("Take a break!");
    drawButton(RESTART_BUTTON, "Restart");
    drawButton(HOME_BUTTON, "Not Yet. Go Home");
    return;
  }
  else if (currentScreen == DemoScreen::Clock)
  {
    drawButton(BACK_BUTTON, "Back");
    printCurrentTime();
    return;
  }
  else if (currentScreen == DemoScreen::WiFi_Connecting)
  {
    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    screen.getTextBounds("Connecting to WiFi...", 0, 0, &textX, &textY, &textWidth, &textHeight);
    screen.setCursor((screen.width() - textWidth) / 2 - textX, (screen.height() - textHeight) / 2 - textY);
    screen.print("Connecting to WiFi...");
    return;
  }
  else if (currentScreen == DemoScreen::WiFi_Connected)
  {
    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    screen.getTextBounds("WiFi Connected", 0, 0, &textX, &textY, &textWidth, &textHeight);
    screen.setCursor((screen.width() - textWidth) / 2 - textX, (screen.height() - textHeight) / 2 - textY);
    screen.print("WiFi Connected");
    drawButton(CONTINUE_BUTTON, "Continue");
    return;
  }
  else if (currentScreen == DemoScreen::WiFi_Failed)
  {
    const char *message = "WiFi connection failed";
    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    screen.getTextBounds(message, 0, 0, &textX, &textY, &textWidth, &textHeight);
    screen.setCursor((screen.width() - textWidth) / 2 - textX, (screen.height() - textHeight) / 2 - textY);
    screen.print(message);
    drawButton(RETRY_BUTTON, "Retry");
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

  startWiFiConnection();
}

void loop()
{
  updateWiFiConnection();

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
      if (contains(CANCEL_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Timer_Setup;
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
    else if (currentScreen == DemoScreen::WiFi_Connected)
    {
      if (contains(CONTINUE_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Home;
        drawCurrentScreen();
      }
    }
    else if (currentScreen == DemoScreen::WiFi_Failed)
    {
      if (contains(RETRY_BUTTON, touchX, touchY))
      {
        startWiFiConnection();
      }
    }
  }

  wasTouched = isTouched;
  delay(20);
}

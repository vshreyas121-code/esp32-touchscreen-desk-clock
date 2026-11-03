#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <DFRobot_GDL.h>
#include <DFRobot_Touch.h>
#include <WiFi.h>
#include <time.h>
#include <string.h>
#include "../wifi_credentials.h"

static constexpr uint8_t TFT_CS = 27;
static constexpr uint8_t TFT_RST = 26;
static constexpr uint8_t TFT_DC = 25;
static constexpr uint8_t TFT_BL = 32;
static constexpr uint8_t ACTIVE_BACKLIGHT_BRIGHTNESS = 255;
static constexpr uint8_t PEEK_BACKLIGHT_BRIGHTNESS = 64;
static constexpr uint8_t AMBIENT_BACKLIGHT_BRIGHTNESS = 8;
static constexpr uint8_t TOUCH_RST = 19;
static constexpr uint8_t TOUCH_INT = 33;
static constexpr unsigned long WIFI_CONNECT_TIMEOUT_MS = 30000;

DFRobot_ST7365P_320x480_HW_SPI screen(TFT_DC, TFT_CS, TFT_RST, TFT_BL);
DFRobot_Touch_GT911_IPS touch(0x5D, TOUCH_RST, TOUCH_INT);

const char *ntpServer = "pool.ntp.org";
const long gmtOffset_sec = -6 * 3600; // Central Standard Time (CST)
const int daylightOffset_sec = 3600; // Daylight Saving Time offset

static constexpr uint16_t MIN_TIMER_DURATION_MINUTES = 1;
static constexpr uint16_t MAX_TIMER_DURATION_MINUTES = 99;
uint16_t timerDurationMinutes = 25;
uint32_t remainingSeconds = 0;
unsigned long lastTickAt = 0;
bool timerPaused = false;

uint8_t backlightBrightness = ACTIVE_BACKLIGHT_BRIGHTNESS;

static constexpr unsigned long IDLE_TIMEOUT_MS = 30000;
static constexpr unsigned long PEEK_TIMEOUT_MS = 5000;

unsigned long lastInteractionAt = 0;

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
  Ambient,
  Peek,
};

enum class DeviceMode
{
  Ambient,
  Active,
  Peek,
};

DemoScreen screenBeforeIdle = DemoScreen::Home;
DeviceMode currentDeviceMode = DeviceMode::Active;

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
static constexpr Button RESTART_BUTTON = {32, 180, 200, 56};
static constexpr Button HOME_BUTTON = {248, 180, 200, 56};

//GeneralClock Buttons
static constexpr Button BACK_BUTTON = {16, 8, 80, 48};

//WiFi_Connected Buttons
static constexpr Button CONTINUE_BUTTON = {128, 200, 224, 48};
static constexpr Button RETRY_BUTTON = {128, 200, 224, 48};

DemoScreen currentScreen = DemoScreen::WiFi_Connecting;
unsigned long wifiConnectionStartedAt = 0;
bool timeSyncConfigured = false;
unsigned long lastClockCheckAt = 0;
char lastDisplayedTime[9] = "";
char lastDisplayedDate[11] = "";
int16_t lastDisplayedTimeCenterY = -1;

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
void drawModeStatus();

void setDeviceMode(DeviceMode mode)
{
  if (mode == currentDeviceMode)
  {
    return;
  }

  if (mode == DeviceMode::Ambient)
  {
    if (currentDeviceMode == DeviceMode::Active)
    {
      screenBeforeIdle = currentScreen;
    }
    currentScreen = DemoScreen::Ambient;
    backlightBrightness = AMBIENT_BACKLIGHT_BRIGHTNESS;
  }
  else if (mode == DeviceMode::Active)
  {
    currentScreen = screenBeforeIdle;
    backlightBrightness = ACTIVE_BACKLIGHT_BRIGHTNESS;
  }
  else if (mode == DeviceMode::Peek)
  {
    currentScreen = DemoScreen::Peek;
    backlightBrightness = PEEK_BACKLIGHT_BRIGHTNESS;
  }

  currentDeviceMode = mode;
  lastInteractionAt = millis();
  analogWrite(TFT_BL, backlightBrightness);
  drawCurrentScreen();
}

bool canEnterAmbientMode()
{
  return currentScreen == DemoScreen::Home ||
         currentScreen == DemoScreen::Clock ||
         currentScreen == DemoScreen::Running_Timer;
}

bool timerIsVisibleOrSaved()
{
  return currentScreen == DemoScreen::Running_Timer ||
         ((currentDeviceMode == DeviceMode::Ambient ||
           currentDeviceMode == DeviceMode::Peek) &&
          screenBeforeIdle == DemoScreen::Running_Timer);
}

void updateIdle()
{
  const unsigned long now = millis();
  if (currentDeviceMode == DeviceMode::Active &&
      canEnterAmbientMode() &&
      now - lastInteractionAt >= IDLE_TIMEOUT_MS)
  {
    setDeviceMode(DeviceMode::Ambient);
  }
  else if (currentDeviceMode == DeviceMode::Peek &&
           now - lastInteractionAt >= PEEK_TIMEOUT_MS)
  {
    setDeviceMode(DeviceMode::Ambient);
  }
}

void reportTimeUnavailable()
{
  static bool hasReported = false;
  static unsigned long lastReportedAt = 0;
  const unsigned long now = millis();
  if (!hasReported || now - lastReportedAt >= 30000)
  {
    Serial.println("Failed to obtain time");
    hasReported = true;
    lastReportedAt = now;
  }
}

void drawTimerDuration()
{
  screen.fillRect(120, 120, 240, 72, rgb565(245, 237, 222));
  char durationText[12];
  snprintf(durationText, sizeof(durationText), "%u min",
           static_cast<unsigned int>(timerDurationMinutes));
  screen.setTextSize(4);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(durationText, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor((screen.width() - textWidth) / 2 - textX,
                   128 + (MINUS_BUTTON.height - textHeight) / 2 - textY);
  screen.setTextColor(rgb565(61, 47, 42));
  screen.print(durationText);
}

void drawTimerValue()
{
  char timeText[12];
  snprintf(timeText, sizeof(timeText), "%02lu:%02lu",
           static_cast<unsigned long>(remainingSeconds / 60),
           static_cast<unsigned long>(remainingSeconds % 60));

  screen.setTextSize(5);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(timeText, 0, 0, &textX, &textY, &textWidth, &textHeight);
  const int16_t cursorX = (screen.width() - textWidth) / 2 - textX;
  const int16_t cursorY = 120;
  screen.fillRect(cursorX + textX - 2, cursorY + textY - 2,
                  textWidth + 4, textHeight + 4, rgb565(245, 237, 222));
  screen.setCursor(cursorX, cursorY);
  screen.setTextColor(rgb565(61, 47, 42));
  screen.print(timeText);
}

void startTimer()
{
  remainingSeconds = timerDurationMinutes * 60;
  lastTickAt = millis();
  timerPaused = false;
  currentScreen = DemoScreen::Running_Timer;
  drawCurrentScreen();
}

void updateTimer()
{
  if (!timerIsVisibleOrSaved() || timerPaused)
  {
    return;
  }

  const unsigned long now = millis();
  const unsigned long elapsedSeconds = (now - lastTickAt) / 1000;

  if (elapsedSeconds == 0)
  {
    return;
  }

  lastTickAt += elapsedSeconds * 1000;

  if (elapsedSeconds >= remainingSeconds)
  {
    remainingSeconds = 0;
  }
  else
  {
    remainingSeconds -= elapsedSeconds;
  }

  if (remainingSeconds == 0)
  {
    if (currentDeviceMode == DeviceMode::Active)
    {
      currentScreen = DemoScreen::Timer_Complete;
    }
    else
    {
      screenBeforeIdle = DemoScreen::Timer_Complete;
    }

    if (currentDeviceMode == DeviceMode::Active)
    {
      drawCurrentScreen();
    }
    else
    {
      drawModeStatus();
    }
    return;
  }

  if (currentDeviceMode == DeviceMode::Active)
  {
    drawTimerValue();
  }
  else
  {
    drawModeStatus();
  }
}

void printCurrentTimeAt(int16_t centerY, uint8_t textSize)
{
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 0))
  {
    reportTimeUnavailable();
    return;
  }

  char timeString[9]; // HH:MM AM/PM
  strftime(timeString, sizeof(timeString), "%I:%M %p", &timeinfo);
  if (strcmp(lastDisplayedTime, timeString) == 0 &&
      lastDisplayedTimeCenterY == centerY)
  {
    return;
  }

  screen.fillRect(0, centerY - 55, screen.width(), 110, rgb565(245, 237, 222));
  screen.setTextSize(textSize);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(timeString, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor(
      (screen.width() - textWidth) / 2 - textX,
      centerY - textHeight / 2 - textY);
  screen.setTextColor(rgb565(61, 47, 42));
  screen.print(timeString);
  snprintf(lastDisplayedTime, sizeof(lastDisplayedTime), "%s", timeString);
  lastDisplayedTimeCenterY = centerY;
}

void printCurrentTime()
{
  printCurrentTimeAt(screen.height() / 2, 5);
}

void printCurrentDate()
{
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 0))
  {
    reportTimeUnavailable();
    return;
  }

  char dateString[11]; // MM-DD-YY
  strftime(dateString, sizeof(dateString), "%m/%d/%y", &timeinfo);
  if (strcmp(lastDisplayedDate, dateString) == 0)
  {
    return;
  }

  screen.fillRect(0, 0, 150, 48, rgb565(245, 237, 222));
  screen.setTextSize(2);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(dateString, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor(16,16);
  screen.setTextColor(rgb565(61, 47, 42));
  screen.print(dateString);
  snprintf(lastDisplayedDate, sizeof(lastDisplayedDate), "%s", dateString);
}

void drawButton(const Button &button, const char *label)
{
  screen.fillRoundRect(button.x, button.y, button.width, button.height, 10, rgb565(168, 76, 54));
  screen.setTextColor(rgb565(255, 248, 235));
  screen.setTextSize(2);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(label, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor((button.width/2) + button.x - (textWidth / 2), (button.height/2) + button.y - (textHeight / 2));
  screen.print(label);
}

void drawCenteredText(const char *text, int16_t centerY, uint8_t textSize)
{
  screen.setTextSize(textSize);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(text, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor((screen.width() - textWidth) / 2 - textX,
                   centerY - textHeight / 2 - textY);
  screen.print(text);
}

void drawModeStatus()
{
  const bool isAmbient = currentDeviceMode == DeviceMode::Ambient;
  // Adjust the timer/status position and size here for the Ambient and Peek layouts.
  const int16_t centerY = isAmbient ? 270 : 260;
  const uint8_t textSize = isAmbient ? 2 : 4;
  char statusText[24];

  if (screenBeforeIdle == DemoScreen::Running_Timer)
  {
    snprintf(statusText, sizeof(statusText), "Timer %02lu:%02lu",
             static_cast<unsigned long>(remainingSeconds / 60),
             static_cast<unsigned long>(remainingSeconds % 60));
  }
  else if (screenBeforeIdle == DemoScreen::Timer_Complete)
  {
    snprintf(statusText, sizeof(statusText), "Timer complete");
  }
  else
  {
    snprintf(statusText, sizeof(statusText), "No timer running");
  }

  screen.fillRect(0, centerY - 40, screen.width(), 80, rgb565(245, 237, 222));
  screen.setTextColor(rgb565(61, 47, 42));
  drawCenteredText(statusText, centerY, textSize);
}

void drawModeScreen()
{
  const bool isAmbient = currentDeviceMode == DeviceMode::Ambient;
  // Keep the clock above the status text; tune these values to change the layout.
  printCurrentTimeAt(isAmbient ? 130 : 115, 4);
  drawModeStatus();
}

void updateClockDisplay()
{
  if (currentScreen == DemoScreen::Ambient || currentScreen == DemoScreen::Peek)
  {
    printCurrentTimeAt(currentScreen == DemoScreen::Ambient ? 130 : 115, 4);
    return;
  }

  if (currentScreen != DemoScreen::Home && currentScreen != DemoScreen::Clock)
  {
    return;
  }

  const unsigned long now = millis();
  if (now - lastClockCheckAt < 1000)
  {
    return;
  }

  lastClockCheckAt = now;
  printCurrentTime();
  if (currentScreen == DemoScreen::Home)
  {
    printCurrentDate();
  }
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
  lastDisplayedTime[0] = '\0';
  lastDisplayedDate[0] = '\0';
  lastDisplayedTimeCenterY = -1;
  screen.fillScreen(rgb565(245, 237, 222));
  screen.setTextWrap(false);
  screen.setTextColor(rgb565(61, 47, 42));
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
    drawTimerDuration();
    drawButton(START_BUTTON, "Start");
    return;
  }
  else if (currentScreen == DemoScreen::Running_Timer)
  {
    drawButton(CANCEL_BUTTON, "Cancel");
    drawButton(PAUSE_BUTTON, timerPaused ? "Resume" : "Pause");
    drawTimerValue();
    return;
  }
  else if (currentScreen == DemoScreen::Timer_Complete)
  {
    drawCenteredText("Timer Complete", 86, 3);
    drawCenteredText("Take a break!", 126, 3);
    drawButton(RESTART_BUTTON, "Restart");
    drawButton(HOME_BUTTON, "Go Home");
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
  else if (currentScreen == DemoScreen::Ambient)
  {
    drawModeScreen();
    return;
  }
  else if (currentScreen == DemoScreen::Peek)
  {
    drawModeScreen();
    return;
  }
}

void setup()
{
  Serial.begin(115200);
  delay(250);
  Serial.println("Desk clock firmware starting");
  Serial.println("SPI pins: SCK=18, MISO=13, MOSI=23, CS=27");
  Serial.println("Control pins: RST=26, DC=25, BL=32");
  Serial.println("Touch pins: SDA=21, SCL=22, RST=19, INT=33");

  SPI.begin(18, 13, 23, 27);
  Wire.begin(21, 22);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  pinMode(TOUCH_INT, INPUT_PULLUP);

  screen.begin();
  screen.setRotation(3);
  touch.setRotation(3);
  touch.begin();
  analogWrite(TFT_BL, backlightBrightness);

  Serial.println("Display and touch initialized.");

  startWiFiConnection();

  lastInteractionAt = millis();
}

void loop()
{
  updateWiFiConnection();
  updateTimer();
  updateClockDisplay();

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
    lastInteractionAt = millis();

    if (currentDeviceMode == DeviceMode::Ambient)
    {
      setDeviceMode(DeviceMode::Peek);
    }
    else if (currentDeviceMode == DeviceMode::Peek)
    {
      lastInteractionAt = millis();
    }
    else if (currentScreen == DemoScreen::Home)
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
        timerDurationMinutes = 25;
        drawTimerDuration();
        Serial.println("Focus button pressed");
      }
      else if (contains(SHORT_BREAK_BUTTON, touchX, touchY))
      {
        timerDurationMinutes = 5;
        drawTimerDuration();
        Serial.println("Short Break button pressed");
      }
      else if (contains(LONG_BREAK_BUTTON, touchX, touchY))
      {
        timerDurationMinutes = 15;
        drawTimerDuration();
        Serial.println("Long Break button pressed");
      }
      else if (contains(MINUS_BUTTON, touchX, touchY))
      {
        if (timerDurationMinutes > MIN_TIMER_DURATION_MINUTES)
        {
          --timerDurationMinutes;
          drawTimerDuration();
        }
        Serial.println("Minus button pressed");
      }
      else if (contains(PLUS_BUTTON, touchX, touchY))
      {
        if (timerDurationMinutes < MAX_TIMER_DURATION_MINUTES)
        {
          ++timerDurationMinutes;
          drawTimerDuration();
        }
        Serial.println("Plus button pressed");
      }
      else if (contains(START_BUTTON, touchX, touchY))
      {
        startTimer();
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
        timerPaused = !timerPaused;
        lastTickAt = millis();
        drawButton(PAUSE_BUTTON, timerPaused ? "Resume" : "Pause");
        Serial.println(timerPaused ? "Timer paused" : "Timer resumed");
      }
    }
    else if (currentScreen == DemoScreen::Timer_Complete)
    {
      if (contains(RESTART_BUTTON, touchX, touchY))
      {
        startTimer();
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

  updateIdle();

  wasTouched = isTouched;
  delay(20);
}

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <DFRobot_GDL.h>
#include <DFRobot_Touch.h>
#include <WiFi.h>
#include <time.h>
#include <string.h>
#include <math.h>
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
static constexpr uint8_t BUZZER_PIN = 4;
static constexpr unsigned long WIFI_CONNECT_TIMEOUT_MS = 30000;

class DeskClockDisplay : public DFRobot_ST7365P_320x480_HW_SPI
{
public:
  using DFRobot_ST7365P_320x480_HW_SPI::DFRobot_ST7365P_320x480_HW_SPI;

  void writeRGB666(uint8_t *pixels, uint32_t byteCount)
  {
    sendColor(pixels, byteCount);
  }
};

DeskClockDisplay screen(TFT_DC, TFT_CS, TFT_RST, TFT_BL);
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
bool buzzerReady = false;
bool timerAlarmRinging = false;
uint8_t timerAlarmToneStep = 0;
unsigned long timerAlarmToneStartedAt = 0;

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
static constexpr Button RESTART_BUTTON = {16, 180, 144, 56};
static constexpr Button DISMISS_ALARM_BUTTON = {168, 180, 144, 56};
static constexpr Button HOME_BUTTON = {320, 180, 144, 56};
static constexpr Button PEEK_DISMISS_ALARM_BUTTON = {168, 360, 144, 56};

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

bool setBuzzerTone(uint16_t frequency)
{
  if (!buzzerReady)
  {
    return false;
  }
  if (frequency == 0)
  {
    ledcWriteTone(BUZZER_PIN, 0);
    return true;
  }
  if (ledcWriteTone(BUZZER_PIN, frequency) == 0)
  {
    Serial.println("Failed to set timer buzzer tone");
    buzzerReady = false;
    timerAlarmRinging = false;
    return false;
  }
  return true;
}

void stopTimerAlarm()
{
  timerAlarmRinging = false;
  timerAlarmToneStep = 0;
  if (buzzerReady)
  {
    setBuzzerTone(0);
  }
}

void startTimerAlarm()
{
  if (!buzzerReady)
  {
    return;
  }
  timerAlarmRinging = true;
  timerAlarmToneStep = 0;
  timerAlarmToneStartedAt = millis();
  setBuzzerTone(880);
}

void updateTimerAlarm()
{
  static constexpr uint16_t TONE_FREQUENCIES[] = {880, 0, 1175, 0};
  static constexpr unsigned long TONE_DURATIONS_MS[] = {180, 120, 180, 700};
  if (!timerAlarmRinging)
  {
    return;
  }

  const unsigned long now = millis();
  if (now - timerAlarmToneStartedAt < TONE_DURATIONS_MS[timerAlarmToneStep])
  {
    return;
  }

  timerAlarmToneStep = (timerAlarmToneStep + 1) %
                       (sizeof(TONE_FREQUENCIES) / sizeof(TONE_FREQUENCIES[0]));
  timerAlarmToneStartedAt = now;
  setBuzzerTone(TONE_FREQUENCIES[timerAlarmToneStep]);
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
  stopTimerAlarm();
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
    startTimerAlarm();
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
    else if (currentDeviceMode == DeviceMode::Peek)
    {
      drawModeStatus();
    }
    return;
  }

  if (currentDeviceMode == DeviceMode::Active)
  {
    drawTimerValue();
  }
  else if (currentDeviceMode == DeviceMode::Peek)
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

static constexpr unsigned long EYE_BLINK_CLOSE_MS = 100;
static constexpr unsigned long EYE_BLINK_CLOSED_MS = 100;
static constexpr unsigned long EYE_BLINK_OPEN_MS = 120;
static constexpr uint8_t EYE_BLINK_CLOSING = 1;
static constexpr uint8_t EYE_BLINK_CLOSED = 2;
static constexpr uint8_t EYE_BLINK_OPENING = 3;
static constexpr long MIN_EYE_BLINK_INTERVAL_MS = 2000;
static constexpr long MAX_EYE_BLINK_INTERVAL_MS = 6000;
static constexpr long MIN_EYE_MOTION_INTERVAL_MS = 12000;
static constexpr long MAX_EYE_MOTION_INTERVAL_MS = 20000;
static constexpr unsigned long EYE_MOTION_DURATION_MS = 1400;
static constexpr int16_t MAX_EYE_OFFSET_X = 72;
static constexpr int16_t MAX_EYE_OFFSET_Y = 48;
const uint16_t EYE_COLOR = rgb565(193, 207, 180);
const uint16_t EYE_BACKGROUND_COLOR = rgb565(61, 47, 42);
static uint8_t eyeScanline[480 * 3];
bool eyesBlinking = false;
unsigned long eyeBlinkPhaseStartedAt = 0;
uint8_t eyeBlinkPhase = 0;
unsigned long nextEyeBlinkAt = 0;
bool eyeMotionActive = false;
unsigned long eyeMotionStartedAt = 0;
unsigned long nextEyeMotionAt = 0;
int8_t eyeMotionType = 0;
int8_t eyeMotionDirection = 1;
int16_t lastEyeHeight = 0;
int16_t lastEyeApertureHeight = 0;
int16_t lastEyeOffsetX = 0;
int16_t lastEyeOffsetY = 0;
bool hasEyeFrame = false;

unsigned long getNextEyeBlinkInterval()
{
  return static_cast<unsigned long>(
      random(MIN_EYE_BLINK_INTERVAL_MS, MAX_EYE_BLINK_INTERVAL_MS + 1));
}

unsigned long getNextEyeMotionInterval()
{
  return static_cast<unsigned long>(
      random(MIN_EYE_MOTION_INTERVAL_MS, MAX_EYE_MOTION_INTERVAL_MS + 1));
}

int16_t getEyeHalfWidth(int16_t yOffset, int16_t eyeShapeHeight,
                        int16_t eyeApertureHeight, int16_t eyeWidth)
{
  if (eyeApertureHeight <= 0 ||
      yOffset < -(eyeApertureHeight / 2) ||
      yOffset > eyeApertureHeight / 2)
  {
    return -1;
  }

  const float verticalRadius = (eyeShapeHeight - 1) / 2.0f;
  const float normalizedY = yOffset / verticalRadius;
  if (fabsf(normalizedY) > 1.0f)
  {
    return -1;
  }

  const float horizontalRadius = (eyeWidth - 1) / 2.0f;
  return static_cast<int16_t>(
      horizontalRadius * sqrtf(1.0f - normalizedY * normalizedY) + 0.5f);
}

void setEyePixelColor(uint8_t *pixel, uint16_t color)
{
  const uint8_t red = (color >> 11) & 0x1F;
  const uint8_t green = (color >> 5) & 0x3F;
  const uint8_t blue = color & 0x1F;
  pixel[0] = ((red << 1) | (red & 0x01)) << 2;
  pixel[1] = green << 2;
  pixel[2] = ((blue << 1) | (blue & 0x01)) << 2;
}

void drawModeEyes(int16_t eyeShapeHeight, int16_t eyeApertureHeight,
                  int16_t eyeOffsetX, int16_t eyeOffsetY)
{
  const int16_t eyeWidth = screen.width() / 5;
  const int16_t eyeGap = screen.width() / 8;
  const int16_t baseEyeX = (screen.width() - 2 * eyeWidth - eyeGap) / 2;
  const int16_t baseEyeY = screen.height() / 2;
  if (eyeShapeHeight < 3)
  {
    eyeShapeHeight = 3;
  }
  else if (eyeShapeHeight % 2 == 0)
  {
    --eyeShapeHeight;
  }
  if (hasEyeFrame && lastEyeHeight == eyeShapeHeight &&
      lastEyeApertureHeight == eyeApertureHeight &&
      lastEyeOffsetX == eyeOffsetX && lastEyeOffsetY == eyeOffsetY)
  {
    return;
  }

  const int16_t frameX = baseEyeX - MAX_EYE_OFFSET_X;
  const int16_t frameWidth = 2 * eyeWidth + eyeGap + 2 * MAX_EYE_OFFSET_X;
  const int16_t frameTop = baseEyeY - (screen.height() * 7 / 16) / 2 -
                           MAX_EYE_OFFSET_Y;
  const int16_t frameBottom = baseEyeY + (screen.height() * 7 / 16) / 2 +
                              MAX_EYE_OFFSET_Y;
  const int16_t frameHeight = frameBottom - frameTop;
  const int16_t eyeCenterY = baseEyeY + eyeOffsetY;
  const int16_t eyeCentersX[2] = {
      static_cast<int16_t>(baseEyeX + eyeWidth / 2 + eyeOffsetX),
      static_cast<int16_t>(baseEyeX + eyeWidth + eyeGap + eyeWidth / 2 + eyeOffsetX)};

  screen.setDisplayArea(frameX, frameTop, frameWidth, frameHeight);
  for (int16_t y = frameTop; y < frameBottom; ++y)
  {
    for (int16_t x = 0; x < frameWidth; ++x)
    {
      setEyePixelColor(&eyeScanline[x * 3], EYE_BACKGROUND_COLOR);
    }

    for (const int16_t centerX : eyeCentersX)
    {
      const int16_t halfWidth = getEyeHalfWidth(
          y - eyeCenterY, eyeShapeHeight, eyeApertureHeight, eyeWidth);
      if (halfWidth < 0)
      {
        continue;
      }

      const int16_t startX = centerX - halfWidth - frameX;
      const int16_t endX = centerX + halfWidth - frameX;
      for (int16_t x = startX; x <= endX; ++x)
      {
        setEyePixelColor(&eyeScanline[x * 3], EYE_COLOR);
      }
    }

    screen.writeRGB666(eyeScanline, static_cast<uint32_t>(frameWidth) * 3);
  }

  lastEyeHeight = eyeShapeHeight;
  lastEyeApertureHeight = eyeApertureHeight;
  lastEyeOffsetX = eyeOffsetX;
  lastEyeOffsetY = eyeOffsetY;
  hasEyeFrame = true;
}

void updateModeEyes()
{
  const unsigned long now = millis();
  if (nextEyeBlinkAt == 0)
  {
    nextEyeBlinkAt = now + getNextEyeBlinkInterval();
    nextEyeMotionAt = now + getNextEyeMotionInterval();
  }

  if (!eyeMotionActive && !eyesBlinking && now >= nextEyeMotionAt)
  {
    eyeMotionActive = true;
    eyeMotionStartedAt = now;
    eyeMotionType = random(0, 3);
    eyeMotionDirection = random(0, 2) == 0 ? -1 : 1;
  }

  if (eyeMotionActive && now - eyeMotionStartedAt >= EYE_MOTION_DURATION_MS)
  {
    eyeMotionActive = false;
    nextEyeMotionAt = now + getNextEyeMotionInterval();
  }

  if (!eyesBlinking && !eyeMotionActive && now >= nextEyeBlinkAt)
  {
    eyesBlinking = true;
    eyeBlinkPhase = EYE_BLINK_CLOSING;
    eyeBlinkPhaseStartedAt = now;
  }

  const int16_t openEyeHeight = screen.height() * 7 / 16 - 1;
  int16_t eyeShapeHeight = openEyeHeight;
  int16_t eyeApertureHeight = openEyeHeight;
  int16_t eyeOffsetX = 0;
  int16_t eyeOffsetY = 0;

  if (eyeMotionActive)
  {
    const float progress = static_cast<float>(now - eyeMotionStartedAt) /
                           EYE_MOTION_DURATION_MS;
    const float amount = sinf(progress * 3.14159265f);
    if (eyeMotionType == 0)
    {
      eyeOffsetX = static_cast<int16_t>(
          MAX_EYE_OFFSET_X * amount * eyeMotionDirection);
    }
    else if (eyeMotionType == 1)
    {
      eyeOffsetY = static_cast<int16_t>(
          MAX_EYE_OFFSET_Y * amount * eyeMotionDirection);
    }
    else
    {
      eyeShapeHeight -= static_cast<int16_t>(openEyeHeight * 0.6f * amount);
    }
  }

  if (eyesBlinking)
  {
    const unsigned long phaseElapsed = now - eyeBlinkPhaseStartedAt;
    if (eyeBlinkPhase == EYE_BLINK_CLOSING)
    {
      if (phaseElapsed >= EYE_BLINK_CLOSE_MS)
      {
        eyeBlinkPhase = EYE_BLINK_CLOSED;
        eyeBlinkPhaseStartedAt = now;
        eyeApertureHeight = 0;
      }
      else
      {
        const float progress = static_cast<float>(phaseElapsed) / EYE_BLINK_CLOSE_MS;
        eyeApertureHeight = openEyeHeight - static_cast<int16_t>(
            openEyeHeight * progress + 0.5f);
      }
    }
    else if (eyeBlinkPhase == EYE_BLINK_CLOSED)
    {
      eyeApertureHeight = 0;
      if (phaseElapsed >= EYE_BLINK_CLOSED_MS)
      {
        eyeBlinkPhase = EYE_BLINK_OPENING;
        eyeBlinkPhaseStartedAt = now;
      }
    }
    else
    {
      if (phaseElapsed >= EYE_BLINK_OPEN_MS)
      {
        eyesBlinking = false;
        eyeBlinkPhase = 0;
        nextEyeBlinkAt = now + getNextEyeBlinkInterval();
      }
      else
      {
        const float progress = static_cast<float>(phaseElapsed) / EYE_BLINK_OPEN_MS;
        eyeApertureHeight = static_cast<int16_t>(
            openEyeHeight * progress + 0.5f);
      }
    }
  }

  if (eyesBlinking)
  {
    eyeShapeHeight = openEyeHeight;
    eyeOffsetX = 0;
    eyeOffsetY = 0;
  }

  drawModeEyes(eyeShapeHeight, eyeApertureHeight, eyeOffsetX, eyeOffsetY);
}

void drawModeStatus()
{
  const int16_t centerY = 260;
  const uint8_t textSize = 4;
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
  if (currentDeviceMode == DeviceMode::Peek &&
      screenBeforeIdle == DemoScreen::Timer_Complete)
  {
    drawButton(PEEK_DISMISS_ALARM_BUTTON, "Stop Alarm");
  }
}

void drawModeScreen()
{
  if (currentDeviceMode == DeviceMode::Ambient)
  {
    screen.fillScreen(EYE_BACKGROUND_COLOR);
    eyesBlinking = false;
    eyeBlinkPhase = 0;
    eyeMotionActive = false;
    nextEyeBlinkAt = millis() + getNextEyeBlinkInterval();
    nextEyeMotionAt = millis() + getNextEyeMotionInterval();
    lastEyeHeight = 0;
    lastEyeApertureHeight = 0;
    lastEyeOffsetX = 0;
    lastEyeOffsetY = 0;
    hasEyeFrame = false;
    const int16_t eyeHeight = screen.height() * 7 / 16 - 1;
    drawModeEyes(eyeHeight, eyeHeight, 0, 0);
    return;
  }

  printCurrentTimeAt(115, 4);
  drawModeStatus();
}

void updateClockDisplay()
{
  if (currentScreen == DemoScreen::Ambient)
  {
    updateModeEyes();
    return;
  }

  if (currentScreen == DemoScreen::Peek)
  {
    printCurrentTimeAt(115, 4);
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
    drawButton(DISMISS_ALARM_BUTTON, "Stop Alarm");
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
  Serial.println("Timer buzzer pin: GPIO 4");

  SPI.begin(18, 13, 23, 27);
  Wire.begin(21, 22);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  pinMode(TOUCH_INT, INPUT_PULLUP);

  screen.begin();
  screen.setRotation(3);
  touch.setRotation(3);
  touch.begin();
  buzzerReady = ledcAttach(BUZZER_PIN, 880, 8);
  if (!buzzerReady)
  {
    Serial.println("Failed to initialize timer buzzer on GPIO 4");
  }
  else
  {
    ledcWriteTone(BUZZER_PIN, 0);
  }
  analogWrite(TFT_BL, backlightBrightness);

  Serial.println("Display and touch initialized.");

  startWiFiConnection();

  lastInteractionAt = millis();
}

void loop()
{
  updateWiFiConnection();
  updateTimer();
  updateTimerAlarm();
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
      if (screenBeforeIdle == DemoScreen::Timer_Complete &&
          contains(PEEK_DISMISS_ALARM_BUTTON, touchX, touchY))
      {
        stopTimerAlarm();
        setDeviceMode(DeviceMode::Active);
      }
      else
      {
        lastInteractionAt = millis();
      }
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
      else if (contains(DISMISS_ALARM_BUTTON, touchX, touchY))
      {
        stopTimerAlarm();
        Serial.println("Timer alarm dismissed");
      }
      else if (contains(HOME_BUTTON, touchX, touchY))
      {
        stopTimerAlarm();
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

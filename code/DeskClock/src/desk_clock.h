#pragma once

#include <Arduino.h>
#include <DFRobot_GDL.h>
#include <DFRobot_HumanPose.h>
#include <DFRobot_Touch.h>
#include <atomic>

static constexpr uint8_t TFT_CS = 27;
static constexpr uint8_t TFT_RST = 26;
static constexpr uint8_t TFT_DC = 25;
static constexpr uint8_t TFT_BL = 32;
static constexpr uint8_t ACTIVE_BACKLIGHT_BRIGHTNESS = 255;
static constexpr uint8_t PEEK_BACKLIGHT_BRIGHTNESS = 64;
static constexpr uint8_t DEFAULT_AMBIENT_BACKLIGHT_BRIGHTNESS = 32;
static constexpr uint8_t MIN_AMBIENT_BACKLIGHT_BRIGHTNESS = 8;
static constexpr uint8_t MAX_AMBIENT_BACKLIGHT_BRIGHTNESS = 128;
static constexpr uint8_t AMBIENT_BACKLIGHT_STEP = 8;
static constexpr uint8_t TOUCH_RST = 19;
static constexpr uint8_t TOUCH_INT = 33;
static constexpr uint8_t BUZZER_PIN = 4;
static constexpr uint8_t GESTURE_SENSOR_UART_RX_PIN = 16;
static constexpr uint8_t GESTURE_SENSOR_UART_TX_PIN = 17;
static constexpr uint8_t WAKE_GESTURE_ID = 1;
static constexpr uint8_t WAKE_GESTURE_MIN_SCORE = 85;
static constexpr unsigned long GESTURE_POLL_INTERVAL_MS = 250;
static constexpr unsigned long WIFI_CONNECT_TIMEOUT_MS = 30000;
static constexpr uint16_t DEFAULT_IDLE_TIMEOUT_SECONDS = 30;
static constexpr uint16_t MIN_IDLE_TIMEOUT_SECONDS = 15;
static constexpr uint16_t MAX_IDLE_TIMEOUT_SECONDS = 300;
static constexpr uint16_t IDLE_TIMEOUT_STEP_SECONDS = 15;
static constexpr uint16_t DEFAULT_PEEK_TIMEOUT_SECONDS = 5;
static constexpr uint16_t MIN_PEEK_TIMEOUT_SECONDS = 3;
static constexpr uint16_t MAX_PEEK_TIMEOUT_SECONDS = 15;
static constexpr uint16_t MIN_TIMER_DURATION_MINUTES = 1;
static constexpr uint16_t MAX_TIMER_DURATION_MINUTES = 99;

constexpr uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue)
{
  return ((red & 0xF8) << 8) |
         ((green & 0xFC) << 3) |
         (blue >> 3);
}

static constexpr uint16_t DARK_TEXT_COLOR = rgb565(61, 47, 42);

class DeskClockDisplay : public DFRobot_ST7365P_320x480_HW_SPI
{
public:
  using DFRobot_ST7365P_320x480_HW_SPI::DFRobot_ST7365P_320x480_HW_SPI;

  void writeRGB666(uint8_t *pixels, uint32_t byteCount)
  {
    sendColor(pixels, byteCount);
  }
};

class DeskClockTouch : public DFRobot_Touch_GT911_IPS
{
public:
  using DFRobot_Touch_GT911_IPS::DFRobot_Touch_GT911_IPS;

  String pointRemap(uint16_t &x, uint16_t &y, uint16_t width,
                    uint16_t height) override
  {
    if (direction != 1)
    {
      return DFRobot_Touch_GT911_IPS::pointRemap(x, y, width, height);
    }

    const uint16_t rawX = x;
    const uint16_t rawY = y;
    x = rawY;
    y = rawX;
    return "ok";
  }
};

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
  Settings,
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

static constexpr Button TIMER_BUTTON = {16, 264, 144, 48};
static constexpr Button SETTINGS_BUTTON = {168, 264, 144, 48};
static constexpr Button CLOCK_BUTTON = {320, 264, 144, 48};
static constexpr Button FOCUS_BUTTON = {16, 64, 144, 48};
static constexpr Button SHORT_BREAK_BUTTON = {168, 64, 144, 48};
static constexpr Button LONG_BREAK_BUTTON = {320, 64, 144, 48};
static constexpr Button MINUS_BUTTON = {64, 128, 56, 56};
static constexpr Button PLUS_BUTTON = {360, 128, 56, 56};
static constexpr Button START_BUTTON = {128, 200, 224, 48};
static constexpr Button PAUSE_BUTTON = {128, 258, 100, 48};
static constexpr Button CANCEL_BUTTON = {256, 258, 100, 48};
static constexpr Button RESTART_BUTTON = {16, 180, 144, 56};
static constexpr Button DISMISS_ALARM_BUTTON = {168, 180, 144, 56};
static constexpr Button HOME_BUTTON = {320, 180, 144, 56};
static constexpr Button PEEK_DISMISS_ALARM_BUTTON = {168, 250, 144, 48};
static constexpr Button BACK_BUTTON = {16, 8, 80, 48};
static constexpr int16_t SETTINGS_ROW_CENTERS[] = {88, 158, 228};
static constexpr Button SETTINGS_MINUS_BUTTONS[] = {
    {344, 64, 52, 48},
    {344, 134, 52, 48},
    {344, 204, 52, 48}};
static constexpr Button SETTINGS_PLUS_BUTTONS[] = {
    {408, 64, 52, 48},
    {408, 134, 52, 48},
    {408, 204, 52, 48}};
static constexpr Button CONTINUE_BUTTON = {128, 200, 224, 48};
static constexpr Button RETRY_BUTTON = {128, 200, 224, 48};

extern DeskClockDisplay screen;
extern DeskClockTouch touch;
extern DFRobot_HumanPose_UART humanPose;
extern std::atomic<bool> gestureSensorReady;
extern std::atomic<bool> gesturePollingEnabled;
extern std::atomic<bool> wakeGesturePending;

extern const char *ntpServer;
extern const long gmtOffset_sec;
extern const int daylightOffset_sec;

extern uint16_t timerDurationMinutes;
extern uint32_t remainingSeconds;
extern unsigned long lastTickAt;
extern bool timerPaused;
extern bool buzzerReady;

extern uint8_t backlightBrightness;
extern uint8_t ambientBacklightBrightness;
extern uint16_t idleTimeoutSeconds;
extern uint16_t peekTimeoutSeconds;
extern unsigned long lastInteractionAt;

extern DemoScreen screenBeforeIdle;
extern DeviceMode currentDeviceMode;
extern DemoScreen currentScreen;
extern unsigned long wifiConnectionStartedAt;
extern bool timeSyncConfigured;
extern unsigned long lastClockCheckAt;
extern char lastDisplayedTime[9];
extern char lastDisplayedDate[11];
extern int16_t lastDisplayedTimeCenterY;

bool contains(const Button &button, int16_t x, int16_t y);
bool setBuzzerTone(uint16_t frequency);
void stopTimerAlarm();
void startTimerAlarm();
void updateTimerAlarm();
void invalidateTimerProgressRing();
void drawTimerProgressRing();

void gestureSensorTask(void *parameter);
void setDeviceMode(DeviceMode mode);
bool canEnterAmbientMode();
bool timerIsVisibleOrSaved();
void loadClockSettings();
void saveAmbientBrightness();
void saveIdleTimeout();
void savePeekTimeout();
void updateIdle();

void reportTimeUnavailable();
void drawTimerDuration();
void drawTimerValue();
void drawPeekTimerValue();
void startTimer();
void updateTimer();

void printCurrentTimeAt(int16_t centerY, uint8_t textSize);
void printCurrentTime();
void printCurrentDate();
void drawButton(const Button &button, const char *label);
void drawCenteredText(const char *text, int16_t centerY, uint8_t textSize);

void updateModeEyes();
void drawModeStatus();
void drawModeScreen();

void updateClockDisplay();
void startWiFiConnection();
void updateWiFiConnection();
bool readFirstTouchPoint(int16_t &x, int16_t &y);
void drawCurrentScreen();
bool adjustClockSetting(int16_t touchX, int16_t touchY);

#include "desk_clock.h"
#include <WiFi.h>
#include <time.h>
#include "../wifi_credentials.h"

void updateClockDisplay()
{
  if (currentScreen == DemoScreen::Ambient)
  {
    updateModeEyes();
    return;
  }

  if (currentScreen == DemoScreen::Peek)
  {
    if (screenBeforeIdle == DemoScreen::Running_Timer)
    {
      printCurrentTimeAt(48, 3);
    }
    else if (screenBeforeIdle == DemoScreen::Timer_Complete)
    {
      printCurrentTimeAt(55, 3);
    }
    else
    {
      printCurrentTimeAt(115, 4);
    }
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

namespace
{
  void drawSettingValue(size_t index)
  {
    char value[12];
    if (index == 0)
    {
      snprintf(value, sizeof(value), "%u%%",
               static_cast<unsigned int>(
                   ambientBacklightBrightness * 100U / 255U));
    }
    else if (index == 1)
    {
      snprintf(value, sizeof(value), "%u s",
               static_cast<unsigned int>(idleTimeoutSeconds));
    }
    else
    {
      snprintf(value, sizeof(value), "%u s",
               static_cast<unsigned int>(peekTimeoutSeconds));
    }

    const int16_t centerY = SETTINGS_ROW_CENTERS[index];
    screen.fillRect(244, centerY - 20, 92, 40, rgb565(245, 237, 222));
    screen.setTextSize(2);
    screen.setTextColor(DARK_TEXT_COLOR);

    int16_t textX, textY;
    uint16_t textWidth, textHeight;
    screen.getTextBounds(value, 0, 0, &textX, &textY, &textWidth, &textHeight);
    screen.setCursor(290 - textWidth / 2 - textX,
                     centerY - textHeight / 2 - textY);
    screen.print(value);
  }
}

void drawCurrentScreen()
{
  invalidateTimerProgressRing();
  lastDisplayedTime[0] = '\0';
  lastDisplayedDate[0] = '\0';
  lastDisplayedTimeCenterY = -1;
  screen.fillScreen(rgb565(245, 237, 222));
  screen.setTextWrap(false);
  screen.setTextColor(DARK_TEXT_COLOR);
  screen.setTextSize(3);

  if (currentScreen == DemoScreen::Home)
  {
    drawButton(TIMER_BUTTON, "Timer");
    drawButton(SETTINGS_BUTTON, "Settings");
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
    drawTimerProgressRing();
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
  else if (currentScreen == DemoScreen::Settings)
  {
    drawButton(BACK_BUTTON, "Back");
    screen.setTextColor(DARK_TEXT_COLOR);
    drawCenteredText("Settings", 32, 3);

    static constexpr const char *SETTING_LABELS[] = {
        "Ambient brightness",
        "Idle to Ambient",
        "Peek duration"};

    for (size_t i = 0; i < 3; ++i)
    {
      const int16_t centerY = SETTINGS_ROW_CENTERS[i];
      screen.setTextSize(2);
      screen.setTextColor(DARK_TEXT_COLOR);
      screen.setCursor(16, centerY - 8);
      screen.print(SETTING_LABELS[i]);
      drawSettingValue(i);
      drawButton(SETTINGS_MINUS_BUTTONS[i], "-");
      drawButton(SETTINGS_PLUS_BUTTONS[i], "+");
    }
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

bool adjustClockSetting(int16_t touchX, int16_t touchY)
{
  for (size_t i = 0; i < 3; ++i)
  {
    const bool decrease = contains(SETTINGS_MINUS_BUTTONS[i], touchX, touchY);
    const bool increase = contains(SETTINGS_PLUS_BUTTONS[i], touchX, touchY);
    if (!decrease && !increase)
    {
      continue;
    }

    bool changed = false;
    if (i == 0)
    {
      if (decrease &&
          ambientBacklightBrightness > MIN_AMBIENT_BACKLIGHT_BRIGHTNESS)
      {
        ambientBacklightBrightness -= AMBIENT_BACKLIGHT_STEP;
        changed = true;
      }
      else if (increase &&
               ambientBacklightBrightness < MAX_AMBIENT_BACKLIGHT_BRIGHTNESS)
      {
        ambientBacklightBrightness += AMBIENT_BACKLIGHT_STEP;
        changed = true;
      }
      if (changed)
      {
        saveAmbientBrightness();
      }
    }
    else if (i == 1)
    {
      if (decrease && idleTimeoutSeconds > MIN_IDLE_TIMEOUT_SECONDS)
      {
        idleTimeoutSeconds -= IDLE_TIMEOUT_STEP_SECONDS;
        changed = true;
      }
      else if (increase && idleTimeoutSeconds < MAX_IDLE_TIMEOUT_SECONDS)
      {
        idleTimeoutSeconds += IDLE_TIMEOUT_STEP_SECONDS;
        changed = true;
      }
      if (changed)
      {
        saveIdleTimeout();
      }
    }
    else
    {
      if (decrease && peekTimeoutSeconds > MIN_PEEK_TIMEOUT_SECONDS)
      {
        --peekTimeoutSeconds;
        changed = true;
      }
      else if (increase && peekTimeoutSeconds < MAX_PEEK_TIMEOUT_SECONDS)
      {
        ++peekTimeoutSeconds;
        changed = true;
      }
      if (changed)
      {
        savePeekTimeout();
      }
    }

    if (changed)
    {
      drawSettingValue(i);
    }
    return true;
  }
  return false;
}

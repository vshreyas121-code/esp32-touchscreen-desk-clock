#include "desk_clock.h"
#include <Preferences.h>
#include <freertos/FreeRTOS.h>

namespace
{
  static constexpr uint8_t WAKE_GESTURE_CONFIRMATION_COUNT = 2;
  static constexpr unsigned long WAKE_GESTURE_CONFIRMATION_WINDOW_MS = 1000;

  Preferences preferences;
  bool preferencesReady = false;
}

void gestureSensorTask(void *parameter)
{
  (void)parameter;
  static unsigned long lastErrorLogAt = 0;
  static unsigned long lastStatusLogAt = 0;
  uint8_t wakeGestureConfirmations = 0;
  unsigned long lastWakeGestureAt = 0;
  while (true)
  {
    if (!gestureSensorReady.load() || !gesturePollingEnabled.load())
    {
      wakeGestureConfirmations = 0;
      vTaskDelay(pdMS_TO_TICKS(GESTURE_POLL_INTERVAL_MS));
      continue;
    }

    if (humanPose.getResult() == DFRobot_HumanPose::eOK)
    {
      bool foundTarget = false;
      bool foundWakeGesture = false;
      while (humanPose.availableResult())
      {
        Result *result = humanPose.popResult();
        if (!result)
        {
          continue;
        }

        foundTarget = true;
        Serial.print("SEN0670 target: ID ");
        Serial.print(result->id);
        Serial.print(", name ");
        Serial.print(result->name);
        Serial.print(", score ");
        Serial.println(result->score);

        if (result->id == WAKE_GESTURE_ID &&
            result->score >= WAKE_GESTURE_MIN_SCORE)
        {
          foundWakeGesture = true;
        }
      }

      const unsigned long now = millis();
      if (foundWakeGesture && gesturePollingEnabled.load())
      {
        if (wakeGestureConfirmations == 0 ||
            now - lastWakeGestureAt > WAKE_GESTURE_CONFIRMATION_WINDOW_MS)
        {
          wakeGestureConfirmations = 0;
        }
        lastWakeGestureAt = now;
        if (wakeGestureConfirmations < WAKE_GESTURE_CONFIRMATION_COUNT)
        {
          ++wakeGestureConfirmations;
        }
        if (wakeGestureConfirmations >= WAKE_GESTURE_CONFIRMATION_COUNT)
        {
          Serial.println("SEN0670 wake gesture confirmed");
          wakeGesturePending.store(true);
          wakeGestureConfirmations = 0;
        }
      }
      else
      {
        wakeGestureConfirmations = 0;
      }

      if (!foundTarget && now - lastStatusLogAt >= 10000)
      {
        Serial.println("SEN0670 responding; no gesture detected");
        lastStatusLogAt = now;
      }
    }
    else
    {
      wakeGestureConfirmations = 0;
      const unsigned long now = millis();
      if (now - lastErrorLogAt >= 5000)
      {
        Serial.println("Gesture sensor failed to return a result");
        lastErrorLogAt = now;
      }
    }

    vTaskDelay(pdMS_TO_TICKS(GESTURE_POLL_INTERVAL_MS));
  }
}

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
    backlightBrightness = ambientBacklightBrightness;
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
  gesturePollingEnabled.store(mode != DeviceMode::Active);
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

void loadClockSettings()
{
  preferencesReady = preferences.begin("deskclock", false);
  if (!preferencesReady)
  {
    Serial.println("Failed to open settings storage; using default settings");
    return;
  }

  const uint8_t savedBrightness = preferences.getUChar(
      "ambBright", DEFAULT_AMBIENT_BACKLIGHT_BRIGHTNESS);
  const uint16_t savedIdleSeconds = preferences.getUShort(
      "idleSec", DEFAULT_IDLE_TIMEOUT_SECONDS);
  const uint16_t savedPeekSeconds = preferences.getUShort(
      "peekSec", DEFAULT_PEEK_TIMEOUT_SECONDS);

  if (savedBrightness >= MIN_AMBIENT_BACKLIGHT_BRIGHTNESS &&
      savedBrightness <= MAX_AMBIENT_BACKLIGHT_BRIGHTNESS &&
      savedBrightness % AMBIENT_BACKLIGHT_STEP == 0)
  {
    ambientBacklightBrightness = savedBrightness;
  }
  else
  {
    Serial.println("Stored Ambient brightness is invalid; using default");
  }

  if (savedIdleSeconds >= MIN_IDLE_TIMEOUT_SECONDS &&
      savedIdleSeconds <= MAX_IDLE_TIMEOUT_SECONDS &&
      savedIdleSeconds % IDLE_TIMEOUT_STEP_SECONDS == 0)
  {
    idleTimeoutSeconds = savedIdleSeconds;
  }
  else
  {
    Serial.println("Stored idle timeout is invalid; using default");
  }

  if (savedPeekSeconds >= MIN_PEEK_TIMEOUT_SECONDS &&
      savedPeekSeconds <= MAX_PEEK_TIMEOUT_SECONDS)
  {
    peekTimeoutSeconds = savedPeekSeconds;
  }
  else
  {
    Serial.println("Stored Peek timeout is invalid; using default");
  }
}

void saveAmbientBrightness()
{
  if (preferencesReady &&
      preferences.putUChar("ambBright", ambientBacklightBrightness) == 0)
  {
    Serial.println("Failed to save Ambient brightness");
  }
}

void saveIdleTimeout()
{
  if (preferencesReady &&
      preferences.putUShort("idleSec", idleTimeoutSeconds) == 0)
  {
    Serial.println("Failed to save idle timeout");
  }
}

void savePeekTimeout()
{
  if (preferencesReady &&
      preferences.putUShort("peekSec", peekTimeoutSeconds) == 0)
  {
    Serial.println("Failed to save Peek timeout");
  }
}

void updateIdle()
{
  const unsigned long now = millis();
  if (currentDeviceMode == DeviceMode::Active &&
      canEnterAmbientMode() &&
      now - lastInteractionAt >=
          static_cast<unsigned long>(idleTimeoutSeconds) * 1000UL)
  {
    setDeviceMode(DeviceMode::Ambient);
  }
  else if (currentDeviceMode == DeviceMode::Peek &&
           now - lastInteractionAt >=
               static_cast<unsigned long>(peekTimeoutSeconds) * 1000UL)
  {
    setDeviceMode(DeviceMode::Ambient);
  }
}

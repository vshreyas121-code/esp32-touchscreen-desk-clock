#include "desk_clock.h"
#include <SPI.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>

namespace
{
  static constexpr unsigned long DOUBLE_TAP_WAKE_WINDOW_MS = 800;
}

void setup()
{
  Serial.begin(115200);
  delay(250);
  Serial.println("Desk clock firmware starting");
  Serial.println("SPI pins: SCK=18, MISO=13, MOSI=23, CS=27");
  Serial.println("Control pins: RST=26, DC=25, BL=32");
  Serial.println("Touch I2C pins: SDA=21, SCL=22, RST=19, INT=33");
  Serial.println("SEN0670 UART pins: C/R<-TX2 GPIO17, D/T->RX2 GPIO16");
  Serial.println("Timer buzzer pin: GPIO 4");

  loadClockSettings();
  SPI.begin(18, 13, 23, 27);
  Wire.begin(21, 22);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  pinMode(TOUCH_INT, INPUT_PULLUP);

  screen.begin();
  screen.setRotation(1);
  touch.setRotation(1);
  touch.begin();
  delay(3000);
  if (!humanPose.begin())
  {
    Serial.println("Failed to initialize SEN0670 gesture sensor");
  }
  else if (humanPose.setModelType(DFRobot_HumanPose::eHand) !=
           DFRobot_HumanPose::eOK)
  {
    Serial.println("Failed to select SEN0670 learned gesture model");
  }
  else
  {
    if (humanPose.setLearnSimilarity(WAKE_GESTURE_MIN_SCORE) !=
        DFRobot_HumanPose::eOK)
    {
      Serial.println("Failed to raise SEN0670 learned-gesture similarity threshold");
    }
    gestureSensorReady.store(true);
    if (humanPose.setKeypointOutput(false) != DFRobot_HumanPose::eOK)
    {
      Serial.println("Failed to disable SEN0670 keypoint output");
    }
    const BaseType_t taskCreated = xTaskCreatePinnedToCore(
        gestureSensorTask, "GestureSensor", 8192, nullptr, 1, nullptr, 0);
    if (taskCreated != pdPASS)
    {
      gestureSensorReady.store(false);
      Serial.println("Failed to start SEN0670 gesture polling task");
    }
    else
    {
      Serial.print("SEN0670 initialized: wake gesture requires score ");
      Serial.print(WAKE_GESTURE_MIN_SCORE);
      Serial.println(" and 2 consecutive detections");
    }
  }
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
  drawTimerProgressRing();
  updateTimerAlarm();
  updateClockDisplay();

  static bool wasTouched = false;
  static bool firstWakeTapPending = false;
  static unsigned long firstWakeTapAt = 0;
  int16_t touchX = 0;
  int16_t touchY = 0;
  const bool isTouched = readFirstTouchPoint(touchX, touchY);

  if (isTouched && !wasTouched)
  {
    const unsigned long touchAt = millis();
    Serial.print("Touch detected at: ");
    Serial.print(touchX);
    Serial.print(", ");
    Serial.println(touchY);
    lastInteractionAt = touchAt;

    if (currentDeviceMode == DeviceMode::Ambient)
    {
      firstWakeTapPending = true;
      firstWakeTapAt = touchAt;
      setDeviceMode(DeviceMode::Peek);
    }
    else if (currentDeviceMode == DeviceMode::Peek)
    {
      if (screenBeforeIdle == DemoScreen::Timer_Complete &&
          contains(PEEK_DISMISS_ALARM_BUTTON, touchX, touchY))
      {
        stopTimerAlarm();
        firstWakeTapPending = false;
        setDeviceMode(DeviceMode::Active);
      }
      else if (firstWakeTapPending &&
               touchAt - firstWakeTapAt <= DOUBLE_TAP_WAKE_WINDOW_MS)
      {
        firstWakeTapPending = false;
        Serial.println("Double tap detected; returning to Active mode");
        setDeviceMode(DeviceMode::Active);
      }
      else
      {
        firstWakeTapPending = true;
        firstWakeTapAt = touchAt;
        lastInteractionAt = touchAt;
      }
    }
    else if (currentScreen == DemoScreen::Home)
    {
      if (contains(TIMER_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Timer_Setup;
        drawCurrentScreen();
      }
      else if (contains(SETTINGS_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Settings;
        drawCurrentScreen();
      }
      else if (contains(CLOCK_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Clock;
        drawCurrentScreen();
      }
    }
    else if (currentScreen == DemoScreen::Settings)
    {
      if (contains(BACK_BUTTON, touchX, touchY))
      {
        currentScreen = DemoScreen::Home;
        drawCurrentScreen();
      }
      else
      {
        adjustClockSetting(touchX, touchY);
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

  if (wakeGesturePending.exchange(false) &&
      currentDeviceMode != DeviceMode::Active)
  {
    Serial.println("Wake gesture (ID 1) detected; returning to Active mode");
    setDeviceMode(DeviceMode::Active);
  }
  updateIdle();
  if (currentDeviceMode != DeviceMode::Peek)
  {
    firstWakeTapPending = false;
  }

  wasTouched = isTouched;
  delay(20);
}

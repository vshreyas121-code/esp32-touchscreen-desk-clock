#include "desk_clock.h"
#include <math.h>

namespace
{
  bool timerAlarmRinging = false;
  uint8_t timerAlarmToneStep = 0;
  unsigned long timerAlarmToneStartedAt = 0;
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

static constexpr uint16_t TIMER_RING_TRACK_COLOR = rgb565(207, 191, 169);
static constexpr uint16_t TIMER_RING_PROGRESS_COLOR = rgb565(77, 112, 143);
static constexpr int16_t TIMER_RING_HALF_THICKNESS = 4;

struct TimerRingState
{
  int16_t centerX = 0;
  int16_t centerY = 0;
  int16_t radius = 0;
  uint32_t durationMs = 0;
  int16_t endAngleHalfDegrees = -1;
};

TimerRingState timerRingState;

void invalidateTimerProgressRing()
{
  timerRingState.endAngleHalfDegrees = -1;
}

void drawTimerRingArc(int16_t centerX, int16_t centerY, int16_t radius,
                      float startDegrees, float endDegrees, uint16_t color)
{
  const float span = endDegrees - startDegrees;
  const int16_t segments = static_cast<int16_t>(ceilf(fabsf(span)));
  if (segments <= 0)
  {
    return;
  }

  for (int16_t ringOffset = -TIMER_RING_HALF_THICKNESS;
       ringOffset <= TIMER_RING_HALF_THICKNESS; ++ringOffset)
  {
    const int16_t lineRadius = radius + ringOffset;
    float previousRadians = (startDegrees - 90.0f) * 0.01745329252f;
    int16_t previousX = centerX + static_cast<int16_t>(
        lroundf(cosf(previousRadians) * lineRadius));
    int16_t previousY = centerY + static_cast<int16_t>(
        lroundf(sinf(previousRadians) * lineRadius));

    for (int16_t segment = 1; segment <= segments; ++segment)
    {
      const float degrees = startDegrees + span * segment / segments;
      const float radians = (degrees - 90.0f) * 0.01745329252f;
      const int16_t x = centerX + static_cast<int16_t>(
          lroundf(cosf(radians) * lineRadius));
      const int16_t y = centerY + static_cast<int16_t>(
          lroundf(sinf(radians) * lineRadius));
      screen.drawLine(previousX, previousY, x, y, color);
      previousX = x;
      previousY = y;
    }
  }
}

uint32_t getTimerRemainingMilliseconds()
{
  if (remainingSeconds == 0)
  {
    return 0;
  }

  uint32_t remainingMs = remainingSeconds * 1000UL;
  if (!timerPaused)
  {
    const uint32_t elapsedMs = millis() - lastTickAt;
    remainingMs -= min(remainingMs, elapsedMs);
  }
  return remainingMs;
}

void drawTimerProgressRing()
{
  const bool activeTimerScreen =
      currentDeviceMode == DeviceMode::Active &&
      currentScreen == DemoScreen::Running_Timer;
  const bool peekTimerScreen =
      currentDeviceMode == DeviceMode::Peek &&
      screenBeforeIdle == DemoScreen::Running_Timer;
  if (!activeTimerScreen && !peekTimerScreen)
  {
    return;
  }

  const int16_t centerX = screen.width() / 2;
  const int16_t centerY = activeTimerScreen ? 145 : 212;
  const int16_t radius = activeTimerScreen ? 98 : 80;
  const uint32_t durationMs =
      static_cast<uint32_t>(timerDurationMinutes) * 60UL * 1000UL;
  const uint32_t remainingMs = getTimerRemainingMilliseconds();
  const int16_t endAngleHalfDegrees = durationMs == 0
      ? 0
      : static_cast<int16_t>(
            (720UL * remainingMs + durationMs / 2) / durationMs);

  const bool redrawFullRing =
      timerRingState.endAngleHalfDegrees < 0 ||
      timerRingState.centerX != centerX ||
      timerRingState.centerY != centerY ||
      timerRingState.radius != radius ||
      timerRingState.durationMs != durationMs ||
      endAngleHalfDegrees > timerRingState.endAngleHalfDegrees;

  if (redrawFullRing)
  {
    for (int16_t offset = -TIMER_RING_HALF_THICKNESS;
         offset <= TIMER_RING_HALF_THICKNESS; ++offset)
    {
      screen.drawCircle(centerX, centerY, radius + offset,
                        TIMER_RING_TRACK_COLOR);
    }
    if (endAngleHalfDegrees > 0)
    {
      drawTimerRingArc(centerX, centerY, radius, 0.0f,
                       endAngleHalfDegrees * 0.5f,
                       TIMER_RING_PROGRESS_COLOR);
    }
  }
  else if (endAngleHalfDegrees < timerRingState.endAngleHalfDegrees)
  {
    drawTimerRingArc(centerX, centerY, radius,
                     endAngleHalfDegrees * 0.5f,
                     timerRingState.endAngleHalfDegrees * 0.5f,
                     TIMER_RING_TRACK_COLOR);
  }

  timerRingState.centerX = centerX;
  timerRingState.centerY = centerY;
  timerRingState.radius = radius;
  timerRingState.durationMs = durationMs;
  timerRingState.endAngleHalfDegrees = endAngleHalfDegrees;
}

void drawCurrentScreen();
void drawModeStatus();
void drawModeScreen();
void setDeviceMode(DeviceMode mode);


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
  screen.setTextColor(DARK_TEXT_COLOR);
  screen.print(durationText);
}

void drawTimerValueAt(int16_t centerY, uint8_t textSize)
{
  char timeText[12];
  snprintf(timeText, sizeof(timeText), "%02lu:%02lu",
           static_cast<unsigned long>(remainingSeconds / 60),
           static_cast<unsigned long>(remainingSeconds % 60));

  screen.setTextSize(textSize);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(timeText, 0, 0, &textX, &textY, &textWidth, &textHeight);
  const int16_t cursorX = (screen.width() - textWidth) / 2 - textX;
  const int16_t cursorY = centerY - textHeight / 2 - textY;
  screen.fillRect(cursorX + textX - 2, cursorY + textY - 2,
                  textWidth + 4, textHeight + 4, rgb565(245, 237, 222));
  screen.setCursor(cursorX, cursorY);
  screen.setTextColor(DARK_TEXT_COLOR);
  screen.print(timeText);
}

void drawTimerValue()
{
  drawTimerValueAt(145, 5);
}

void drawPeekTimerValue()
{
  drawTimerValueAt(212, 4);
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
    invalidateTimerProgressRing();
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
      drawCurrentScreen();
    }
    return;
  }

  if (currentDeviceMode == DeviceMode::Active)
  {
    drawTimerValue();
  }
  else if (currentDeviceMode == DeviceMode::Peek)
  {
    drawPeekTimerValue();
  }
}

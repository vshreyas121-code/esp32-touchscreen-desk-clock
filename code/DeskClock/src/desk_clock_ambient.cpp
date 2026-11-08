#include "desk_clock.h"
#include <math.h>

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
  const bool peekTimerComplete =
      currentDeviceMode == DeviceMode::Peek &&
      screenBeforeIdle == DemoScreen::Timer_Complete;
  const int16_t centerY = peekTimerComplete ? 178 : 260;
  const uint8_t textSize = peekTimerComplete ? 3 : 4;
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
  screen.setTextColor(DARK_TEXT_COLOR);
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

  if (currentDeviceMode == DeviceMode::Peek &&
      screenBeforeIdle == DemoScreen::Running_Timer)
  {
    printCurrentTimeAt(48, 3);
    drawTimerProgressRing();
    drawPeekTimerValue();
    return;
  }

  if (currentDeviceMode == DeviceMode::Peek &&
      screenBeforeIdle == DemoScreen::Timer_Complete)
  {
    printCurrentTimeAt(55, 3);
    drawModeStatus();
    return;
  }

  printCurrentTimeAt(115, 4);
  drawModeStatus();
}

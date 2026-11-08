#include "desk_clock.h"
#include <string.h>
#include <time.h>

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
  screen.setTextColor(DARK_TEXT_COLOR);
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
  screen.setTextColor(DARK_TEXT_COLOR);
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
  screen.setTextColor(DARK_TEXT_COLOR);
  screen.setTextSize(textSize);
  int16_t textX, textY;
  uint16_t textWidth, textHeight;
  screen.getTextBounds(text, 0, 0, &textX, &textY, &textWidth, &textHeight);
  screen.setCursor((screen.width() - textWidth) / 2 - textX,
                   centerY - textHeight / 2 - textY);
  screen.print(text);
}


bool contains(const Button &button, int16_t x, int16_t y)
{
  return x >= button.x && x < button.x + button.width &&
         y >= button.y && y < button.y + button.height;
}

#include <Arduino.h>
#include <SPI.h>
#include <DFRobot_GDL.h>
#include <DFRobot_Touch.h>

static constexpr uint8_t TFT_SCK = 18;
static constexpr uint8_t TFT_MISO = 13;
static constexpr uint8_t TFT_MOSI = 23;
static constexpr uint8_t TFT_CS = 27;
static constexpr uint8_t TFT_RST = 26;
static constexpr uint8_t TFT_DC = 25;
static constexpr uint8_t TFT_BL = 32;
static constexpr uint8_t TOUCH_RST = 19;
static constexpr uint8_t TOUCH_INT = 33;

DFRobot_ST7365P_320x480_HW_SPI screen(TFT_DC, TFT_CS, TFT_RST, TFT_BL);
DFRobot_Touch_GT911_IPS touch(0x5D, TOUCH_RST, TOUCH_INT);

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
  Second
};

static constexpr Button NEXT_BUTTON = {170, 210, 140, 64};
static constexpr Button BACK_BUTTON = {170, 210, 140, 64};

DemoScreen currentScreen = DemoScreen::Home;

bool contains(const Button &button, int16_t x, int16_t y)
{
  return x >= button.x && x < button.x + button.width &&
         y >= button.y && y < button.y + button.height;
}

void drawButton(const Button &button, const char *label)
{
  screen.fillRoundRect(button.x, button.y, button.width, button.height, 10, COLOR_RGB565_BLUE);
  screen.setTextColor(COLOR_RGB565_WHITE);
  screen.setTextSize(2);
  screen.setCursor(button.x + 38, button.y + 24);
  screen.print(label);
}

void drawCurrentScreen()
{
  screen.fillScreen(COLOR_RGB565_BLACK);
  screen.setTextWrap(false);
  screen.setTextColor(COLOR_RGB565_WHITE);
  screen.setTextSize(3);

  if (currentScreen == DemoScreen::Home)
  {
    screen.setCursor(170, 100);
    screen.print("Home");
    drawButton(NEXT_BUTTON, "Next");
    return;
  }

  screen.setCursor(140, 100);
  screen.print("Screen 2");
  drawButton(BACK_BUTTON, "Back");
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

void setup()
{
  Serial.begin(115200);
  delay(250);
  Serial.println();
  Serial.println("DFR1092 display test starting");
  Serial.println("SPI pins: SCK=18, MISO=13, MOSI=23, CS=27");
  Serial.println("Control pins: RST=26, DC=25, BL=32");
  Serial.println("Touch pins: SDA=21, SCL=22, RST=19, INT=33");

  SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, TFT_CS);
  Wire.begin(21, 22);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  pinMode(TOUCH_INT, INPUT_PULLUP);
  Serial.println("Backlight enabled");

  screen.begin();
  screen.setRotation(3);
  touch.setRotation(3);
  touch.begin();
  drawCurrentScreen();

  Serial.printf("Display initialized: %d x %d (landscape)\n", screen.width(), screen.height());
  Serial.println("Touch initialized; tap Next or Back to switch screens.");
  Serial.println("If the screen stays blank, check power, pin connections, and the display module identity.");
}

void loop()
{
  static bool wasTouched = false;
  int16_t touchX = 0;
  int16_t touchY = 0;
  const bool isTouched = readFirstTouchPoint(touchX, touchY);

  if (isTouched && !wasTouched)
  {
    Serial.printf("Touch coordinates: x=%d y=%d\n", touchX, touchY);

    if (currentScreen == DemoScreen::Home && contains(NEXT_BUTTON, touchX, touchY))
    {
      currentScreen = DemoScreen::Second;
      drawCurrentScreen();
      Serial.println("Button clicked: Next");
    }
    else if (currentScreen == DemoScreen::Second && contains(BACK_BUTTON, touchX, touchY))
    {
      currentScreen = DemoScreen::Home;
      drawCurrentScreen();
      Serial.println("Button clicked: Back");
    }
  }

  wasTouched = isTouched;
  delay(20);
}

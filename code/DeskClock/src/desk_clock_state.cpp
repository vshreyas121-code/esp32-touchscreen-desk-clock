#include "desk_clock.h"

DeskClockDisplay screen(TFT_DC, TFT_CS, TFT_RST, TFT_BL);
DFRobot_Touch_GT911_IPS touch(0x5D, TOUCH_RST, TOUCH_INT);
DFRobot_HumanPose_UART humanPose(&Serial1, 9600, GESTURE_SENSOR_UART_RX_PIN,
                                 GESTURE_SENSOR_UART_TX_PIN);
std::atomic<bool> gestureSensorReady(false);
std::atomic<bool> gesturePollingEnabled(false);
std::atomic<bool> wakeGesturePending(false);

const char *ntpServer = "pool.ntp.org";
const long gmtOffset_sec = -6 * 3600;
const int daylightOffset_sec = 3600;

uint16_t timerDurationMinutes = 25;
uint32_t remainingSeconds = 0;
unsigned long lastTickAt = 0;
bool timerPaused = false;
bool buzzerReady = false;

uint8_t backlightBrightness = ACTIVE_BACKLIGHT_BRIGHTNESS;
uint8_t ambientBacklightBrightness = DEFAULT_AMBIENT_BACKLIGHT_BRIGHTNESS;
uint16_t idleTimeoutSeconds = DEFAULT_IDLE_TIMEOUT_SECONDS;
uint16_t peekTimeoutSeconds = DEFAULT_PEEK_TIMEOUT_SECONDS;
unsigned long lastInteractionAt = 0;

DemoScreen screenBeforeIdle = DemoScreen::Home;
DeviceMode currentDeviceMode = DeviceMode::Active;
DemoScreen currentScreen = DemoScreen::WiFi_Connecting;
unsigned long wifiConnectionStartedAt = 0;
bool timeSyncConfigured = false;
unsigned long lastClockCheckAt = 0;
char lastDisplayedTime[9] = "";
char lastDisplayedDate[11] = "";
int16_t lastDisplayedTimeCenterY = -1;

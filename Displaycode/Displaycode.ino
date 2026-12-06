#include <TFT_eSPI.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <esp_bt.h>
#include "logo_gcode.h"
#include "flag_gcode.h"

#define BLE_SERVICE_UUID "77cc70e5-5896-4319-8f5f-8e9cfc387a91"
#define BLE_CHAR_UUID    "77cc70e5-5896-4319-8f5f-8e9cfc387a92"

// Display pins are defined in tft_setup.h
#define BL_PIN    4
#define TOUCH_IRQ 34

// Two drivers, step and direction only. EN is active low and goes to both drivers
#define TMC_EN    18

// Motor 1 is X, motor 2 is Y
#define AXIS_X 0
#define AXIS_Y 1
const int STEP_PIN[2] = { 19, 16 };
const int DIR_PIN[2]  = { 21, 17 };
const char AXIS_NAME[2] = { 'X', 'Y' };

// X has MS1 at 3.3 V and MS2 at ground, which is 32 microsteps. Y has MS1 at ground, which is 8
const int MICROSTEPS[2] = { 32, 8 };

// 200 full steps per turn, one turn moves 40 mm of belt. Y moved half of what it was told, so its count is doubled
const int CAL_COMMAND_MM = 10;
const int CAL_MEASURED_MM[2] = { 10, 5 };

long pulsesForMm(int axis, long mm) {

  return mm * (200L * MICROSTEPS[axis]) * CAL_COMMAND_MM
      / (40L * CAL_MEASURED_MM[axis]);
}
#define JOG_MM_PER_S  10
#define PATTERN_MM_PER_S  30

// X switch on GPIO 22, Y switch on GPIO 23. A hit reads low
const int LIMIT_PIN[2] = { 22, 23 };
// FWD seeks the switch, REV backs away from it
const bool HOME_FORWARD[2] = { true, true };
// Y only has about 147 mm to its switch
const int HOME_SEEK_MM[2] = { 260, 170 };
const int HOME_RELEASE_MM = 15;
#define HOME_SEEK_MM_S  10
#define HOME_CREEP_MM_S  2

// Millimeters away from the open switches. Nothing goes below 0 or past DRAW_FAR
const int DRAW_FAR[2] = { 193, 134 };
// Half of the app's drawing area on an A5 page, from the pen center. X is the 210 side, Y the 148 side
const int KEEP_HALF_MM[2] = { 105 - 8, 74 - 5 };
// Middle of the sheet, in mm from each closed switch
const int CENTER_FROM_TRIP_MM[2] = { 105 + 8, 74 - 5 };
// Homing stops this far off the trip point. That spot is zero
const int HOME_BACKOFF_MM = 3;
// Correction measured on the machine. Y is still on the model value until it is checked
const int CENTER_FIX_MM[2] = { -23, 0 };
const int HEX_CX = CENTER_FROM_TRIP_MM[0] - HOME_BACKOFF_MM + CENTER_FIX_MM[0];
const int HEX_CY = CENTER_FROM_TRIP_MM[1] - HOME_BACKOFF_MM + CENTER_FIX_MM[1];

volatile bool homeRequested = false;
bool homingNow = false;
volatile bool homeCancel = false;
bool posKnown = false;
long posSteps[2] = { 0, 0 };
bool penIsDown = false;
int limitShown = -1;

// Pen lift servo signal
#define SERVO_PIN 5

TFT_eSPI tft;
Preferences prefs;

#define SCREEN_W 240
#define SCREEN_H 320

#define BG_COLOR     0x1082
#define BUTTON_COLOR 0x2945
#define TEXT_COLOR   TFT_WHITE

bool pressedOnce = false;
bool fingerDown = false;
bool inTest = true;
bool inSettings = false;
bool inControl = false;
// Control pages: 0 menu, 1 move, 2 patterns and homing
int controlPage = 0;
bool tmcReady = false;
int stepChoice = 1;
bool blePopup = false;
volatile bool bleLinkOk = false;
volatile bool bleConnectRequest = false;
volatile bool bleDisconnected = false;
volatile bool bleAdvertising = false;
volatile bool bleNeedAdvertise = false;
bool bleLogoDrawn = false;
volatile uint16_t bleConnId = 0;
BLEServer* bleServer = nullptr;

// A hold stays down until the finger really lifts
#define Z_PRESS   350
#define Z_RELEASE 80

uint16_t calData[5] = { 300, 3300, 300, 3300, 0 };

void drawButton(int x, int y, int w, int h,
                const char* text, uint16_t color) {

  tft.fillRoundRect(x, y, w, h, 10, color);
  tft.drawRoundRect(x, y, w, h, 10, TFT_WHITE);

  tft.setTextColor(TEXT_COLOR, color);
  tft.setTextFont(1);
  tft.setTextSize(2);

  int textWidth = strlen(text) * 12;
  tft.setCursor(x + (w - textWidth) / 2, y + (h - 16) / 2);
  tft.print(text);
}

void drawCentered(const char* text, int y, uint16_t color) {

  tft.setTextColor(color, BG_COLOR);
  tft.setTextFont(1);
  tft.setTextSize(2);
  int x = (SCREEN_W - (int)strlen(text) * 12) / 2;
  tft.setCursor(x, y);
  tft.print(text);
}

void drawPowerButton() {

  const int cx = 18;
  const int cy = 18;
  tft.drawCircle(cx, cy, 12, TFT_WHITE);
  tft.fillRect(cx - 2, cy - 15, 5, 9, BG_COLOR);
  tft.drawFastVLine(cx, cy - 14, 8, TFT_WHITE);
}

void drawBluetoothLogo() {

  bleLogoDrawn = bleLinkOk;
  if (!bleLinkOk) return;

  // Small Bluetooth logo in the top right
  const int ox = 220;
  const int oy = 2;
  const uint16_t c = tft.color565(0, 140, 255);
  const int8_t mark[][2] = {
    {12, 5}, {8, 1}, {7, 1}, {7, 6}, {4, 3}, {3, 4}, {7, 8},
    {3, 12}, {4, 13}, {7, 10}, {7, 15}, {8, 15}, {12, 11}, {9, 8}, {12, 5}
  };
  for (int i = 0; i < 14; ++i) {
    tft.drawLine(ox + mark[i][0], oy + mark[i][1],
                 ox + mark[i + 1][0], oy + mark[i + 1][1], c);
  }
}

void backlightOn() {

  pinMode(BL_PIN, OUTPUT);
  digitalWrite(BL_PIN, LOW);
}

class BleServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* server) {
    bleConnId = server->getConnId();
    if (!bleLinkOk) bleConnectRequest = true;
    Serial.println("BLE connected");
  }

  void onConnect(BLEServer* server, esp_ble_gatts_cb_param_t* param) {
    if (!param) return;
    // 6 second timeout, so the link does not drop when the robot is far from the PC
    server->updateConnParams(param->connect.remote_bda, 24, 80, 0, 600);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_P9);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_CONN_HDL0, ESP_PWR_LVL_P9);
  }

  void onDisconnect(BLEServer* server) {
    bleLinkOk = false;
    bleConnectRequest = false;
    bleDisconnected = true;
    bleAdvertising = false;
    bleNeedAdvertise = true;
    Serial.println("BLE disconnected");
  }
};

// The drawing from the desktop app, kept here so PRINT can run it without the computer. "M100 S<count>" comes first
const int JOB_MAX = 9999;
enum { JOB_NONE = 0, JOB_RECEIVING, JOB_READY, JOB_PRINTING, JOB_DONE };
volatile int jobState = JOB_NONE;
GcodeCmd* jobCmds = nullptr;
volatile int jobTotal = 0;
volatile int jobStored = 0;
volatile int jobDone = 0;
volatile int jobPhase = 0;          // 0 homing, 1 drawing
char jobNote[28] = "";
bool jobNoteBad = false;
volatile int jobNoteSerial = 0;
int cancelBox[4] = { 20, 112, 244, 284 };   // x0, x1, y0, y1 of the CANCEL key
void jobPrepare();

void setJobNote(const char* text, bool bad) {
  strncpy(jobNote, text, sizeof(jobNote) - 1);
  jobNote[sizeof(jobNote) - 1] = 0;
  jobNoteBad = bad;
  ++jobNoteSerial;
}

void jobDiscard(const char* note) {
  if (jobState == JOB_PRINTING) return;
  jobState = JOB_NONE;
  free(jobCmds);
  jobCmds = nullptr;
  jobTotal = 0;
  jobStored = 0;
  jobDone = 0;
  setJobNote(note, true);
}

void jobBegin(int count) {
  if (jobState == JOB_PRINTING) return;
  jobDiscard("");
  if (count <= 0 || count > JOB_MAX) {
    setJobNote("Drawing too big", true);
    return;
  }
  jobCmds = (GcodeCmd*)malloc(sizeof(GcodeCmd) * (size_t)count);
  if (!jobCmds) {
    setJobNote("Out of memory", true);
    return;
  }
  jobTotal = count;
  jobStored = 0;
  jobDone = 0;
  jobState = JOB_RECEIVING;
  Serial.printf("Drawing of %d instructions coming\n", count);
}

void jobPush(int op, float x, float y) {
  if (jobState != JOB_RECEIVING || jobStored >= jobTotal) return;
  GcodeCmd c;
  c.op = (uint8_t)op;
  c.x = (int16_t)lroundf(x * 100.0f);
  c.y = (int16_t)lroundf(y * 100.0f);
  jobCmds[jobStored] = c;
  jobStored = jobStored + 1;
  if (jobStored >= jobTotal) jobPrepare();
}

char plotLine[128];
int plotLineLen = 0;
volatile bool plotDirty = false;
volatile bool plotHalted = false;
volatile bool plotReceiving = false;
volatile bool plotUiDirty = false;
volatile uint32_t plotLastByte = 0;
volatile bool plotPenDown = false;
volatile int plotMoves = 0;
float plotX = 0;
float plotY = 0;

void notePlot() {
  plotDirty = true;
}

void takePlotLine() {
  plotLine[plotLineLen] = 0;
  const char* s = plotLine;
  while (*s == ' ') ++s;
  if (*s == 0 || *s == ';') {
    plotLineLen = 0;
    return;
  }
  if (*s == 'M' || *s == 'm') {
    int code = atoi(s + 1);
    if (code == 100) {
      const char* ps = strchr(s, 'S');
      if (!ps) ps = strchr(s, 's');
      plotX = 0;
      plotY = 0;
      jobBegin(ps ? atoi(ps + 1) : 0);
    } else if (code == 0) {
      plotHalted = false;
      plotPenDown = false;
      plotMoves = 0;
      notePlot();
      Serial.println("PLOT START");
    } else if (code == 2) {
      plotHalted = true;
      plotPenDown = false;
      notePlot();
      Serial.println("CANCEL");
      // From the computer: stop a running print or drop a half received drawing
      if (jobState == JOB_PRINTING) homeCancel = true;
      else if (jobState == JOB_RECEIVING) jobDiscard("Cancelled");
    } else if (code == 5) {
      plotPenDown = false;
      notePlot();
      jobPush(GC_M5, 0, 0);
      Serial.println("PEN UP");
    } else if (code == 3 && !plotHalted) {
      plotPenDown = true;
      notePlot();
      jobPush(GC_M3, 0, 0);
      Serial.println("PEN DOWN");
    }
    plotLineLen = 0;
    return;
  }
  if (plotHalted || !(*s == 'G' || *s == 'g')) {
    plotLineLen = 0;
    return;
  }
  int code = atoi(s + 1);
  if (code == 28) {
    homeRequested = true;
    plotLineLen = 0;
    return;
  }
  if (code == 0 || code == 1) {
    const char* px = strchr(s, 'X');
    if (!px) px = strchr(s, 'x');
    const char* py = strchr(s, 'Y');
    if (!py) py = strchr(s, 'y');
    if (px) plotX = static_cast<float>(atof(px + 1));
    if (py) plotY = static_cast<float>(atof(py + 1));
    ++plotMoves;
    notePlot();
    jobPush(code == 0 ? GC_G0 : GC_G1, plotX, plotY);
  }
  plotLineLen = 0;
}

void takePlotBytes(const uint8_t* data, size_t length) {
  if (length > 0) {
    if (!plotReceiving) plotUiDirty = true;
    plotReceiving = true;
    plotLastByte = millis();
  }
  for (size_t i = 0; i < length; ++i) {
    char ch = static_cast<char>(data[i]);
    if (ch == '\n' || ch == '\r') {
      if (plotLineLen > 0) takePlotLine();
      else plotLineLen = 0;
    } else if (plotLineLen < static_cast<int>(sizeof(plotLine)) - 1) {
      plotLine[plotLineLen++] = ch;
    }
  }
}

class PlotCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    String value = characteristic->getValue();
    takePlotBytes(reinterpret_cast<const uint8_t*>(value.c_str()), value.length());
  }
};

PlotCallbacks plotCallbacks;
BLECharacteristic* blePlot = nullptr;

void cancelPlot() {
  plotHalted = true;
  plotPenDown = false;
  plotLineLen = 0;
  jobDiscard("Cancelled");
  if (plotReceiving) plotUiDirty = true;
  plotReceiving = false;
  Serial.println("CANCEL");
  if (blePlot && bleLinkOk) {
    blePlot->setValue("M2");
    blePlot->notify();
  }
  notePlot();
}

// One 28-byte advert: flags, the service UUID and the name. A scan response does not fit
bool publishAdvertisement() {
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  if (!advertising) return false;

  BLEAdvertisementData adv;
  adv.setFlags(ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT);
  adv.setCompleteServices(BLEUUID(BLE_SERVICE_UUID));
  adv.setName("Robot");

  advertising->setScanResponse(false);
  advertising->setMinInterval(0x20);
  advertising->setMaxInterval(0x40);
  if (!advertising->setAdvertisementData(adv)) return false;
  return advertising->start();
}

void serviceBle() {
  if (bleLinkOk || bleConnectRequest || !bleNeedAdvertise) return;
  static uint32_t nextTry = 0;
  uint32_t now = millis();
  if (now < nextTry) return;
  nextTry = now + 400;
  bleNeedAdvertise = false;
  bleAdvertising = publishAdvertisement();
  if (!bleAdvertising) bleNeedAdvertise = true;
}

void startBle() {

  BLEDevice::init("Drawing Robot");
  esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_P9);
  esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, ESP_PWR_LVL_P9);

  bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new BleServerCallbacks());
  BLEServer* server = bleServer;

  BLEService* service = server->createService(BLE_SERVICE_UUID);
  BLECharacteristic* data = service->createCharacteristic(
      BLE_CHAR_UUID,
      BLECharacteristic::PROPERTY_READ |
      BLECharacteristic::PROPERTY_WRITE |
      BLECharacteristic::PROPERTY_NOTIFY);
  data->addDescriptor(new BLE2902());
  data->setCallbacks(&plotCallbacks);
  blePlot = data;
  data->setValue("ready");
  service->start();

  bleNeedAdvertise = true;
  serviceBle();
  Serial.println(bleAdvertising ? "BLE advertising" : "BLE advert delayed");
}

void powerOff() {

  digitalWrite(TMC_EN, HIGH);
  digitalWrite(BL_PIN, HIGH);
  pinMode(TOUCH_IRQ, INPUT);
  BLEDevice::deinit(false);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)TOUCH_IRQ, 0);
  esp_deep_sleep_start();
}

void drawHome();
void drawSettings();
void drawControl();
void drawTestFrame();

void redrawCurrent() {

  if (inTest) drawTestFrame();
  else if (inSettings) drawSettings();
  else if (inControl) drawControl();
  else drawHome();
}

void drawConnectPopup() {

  tft.fillScreen(BG_COLOR);
  drawCentered("BLE CONNECT", 64, TFT_CYAN);
  drawCentered("Allow device?", 100, TFT_WHITE);
  drawButton(20, 156, 200, 52, "ALLOW", TFT_GREEN);
  drawButton(20, 220, 200, 52, "DENY", TFT_RED);
}

void handleConnectPopup(uint16_t x, uint16_t y) {

  if (x < 20 || x > 220) return;

  if (y >= 156 && y <= 208) {
    bleLinkOk = true;
    blePopup = false;
    waitForRelease();
    redrawCurrent();
  } else if (y >= 220 && y <= 272) {
    blePopup = false;
    waitForRelease();
    if (bleServer) bleServer->disconnect(bleConnId);
    redrawCurrent();
  }
}

// Home screen: a checklist that follows the job, with SETTINGS at the bottom
int homeSig = -1;
int homeShownStored = -1;
int homeShownDone = -1;
void drawCheckRow(int y, const char* text, bool done, bool current) {

  tft.fillRect(0, y, SCREEN_W, 20, BG_COLOR);
  if (done) {
    tft.fillRoundRect(12, y + 1, 16, 16, 3, TFT_GREEN);
    tft.drawLine(15, y + 9, 19, y + 13, TFT_BLACK);
    tft.drawLine(15, y + 10, 19, y + 14, TFT_BLACK);
    tft.drawLine(19, y + 13, 26, y + 5, TFT_BLACK);
    tft.drawLine(19, y + 14, 26, y + 6, TFT_BLACK);
  } else {
    tft.drawRoundRect(12, y + 1, 16, 16, 3, current ? TFT_WHITE : TFT_DARKGREY);
  }
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(done || current ? TFT_WHITE : TFT_DARKGREY, BG_COLOR);
  tft.setCursor(38, y + 1);
  tft.print(text);
}

void drawBar(int y, int value, int total, uint16_t color) {

  const int x = 10;
  const int w = 148;
  const int h = 14;
  tft.drawRect(x, y, w, h, TFT_WHITE);
  int fill = 0;
  if (total > 0) fill = (int)(((long)(w - 4) * value) / total);
  if (fill > w - 4) fill = w - 4;
  tft.fillRect(x + 2, y + 2, fill, h - 4, color);
  tft.fillRect(x + 2 + fill, y + 2, w - 4 - fill, h - 4, BG_COLOR);
  tft.fillRect(164, y - 2, 76, 18, BG_COLOR);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, BG_COLOR);
  tft.setCursor(164, y - 1);
  tft.printf("%d/%d", value, total);
}

// Only the bars and the counters, so it can be called often without flicker
void drawJobBars() {

  const int state = jobState;
  homeShownStored = jobStored;
  homeShownDone = jobDone;
  if (state >= JOB_RECEIVING) {
    drawBar(150, jobStored, jobTotal, state == JOB_RECEIVING ? TFT_CYAN : TFT_GREEN);
  }
  if (state != JOB_PRINTING) return;

  tft.fillRect(0, 170, SCREEN_W, 22, BG_COLOR);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextColor(TFT_WHITE, BG_COLOR);
  tft.setCursor(12, 173);
  tft.print(jobPhase == 0 ? "Homing" : "Printing");
  drawBar(198, jobDone, jobTotal, TFT_ORANGE);
}

void drawHome() {

  tft.fillScreen(BG_COLOR);

  drawCentered("Toms Terrific", 28, TFT_CYAN);
  drawCentered("Drawing Robot", 52, TFT_CYAN);

  const int state = jobState;
  const bool linked = bleLinkOk;
  const bool gotStart = state >= JOB_RECEIVING;
  const bool gotAll = state >= JOB_READY;
  drawCheckRow(80, "Waiting for computer", linked, !linked);
  drawCheckRow(102, "Waiting for drawing", gotStart, linked && !gotStart);
  drawCheckRow(124, "Receiving drawing", gotAll, gotStart && !gotAll);

  if (state != JOB_PRINTING && jobNote[0]) {
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextColor(jobNoteBad ? TFT_RED : TFT_GREEN, BG_COLOR);
    tft.setCursor(12, 173);
    tft.print(jobNote);
  }

  if (state == JOB_RECEIVING || state == JOB_PRINTING) {
    drawButton(20, 222, 200, 36, "CANCEL", TFT_RED);
  } else if (state == JOB_READY || state == JOB_DONE) {
    drawButton(20, 222, 200, 36, "PRINT", TFT_DARKGREEN);
  }

  // Footer
  drawButton(20, 268, 200, 40, "SETTINGS", BUTTON_COLOR);
  drawPowerButton();
  drawBluetoothLogo();
  drawJobBars();
  homeSig = state | (linked ? 8 : 0) | (jobNoteSerial << 4);
}

void drawSettings() {

  tft.fillScreen(BG_COLOR);

  drawCentered("SETTINGS", 36, TFT_CYAN);

  drawButton(20, 76, 200, 44, "RECAL", TFT_NAVY);
  drawButton(20, 128, 200, 44, "DEV TOOLS", BUTTON_COLOR);
  // Only shows while a link is up
  if (bleLinkOk) drawButton(20, 180, 200, 44, "DISCONNECT", TFT_RED);
  drawButton(20, 232, 200, 44, "BACK", BUTTON_COLOR);
  drawPowerButton();
  drawBluetoothLogo();
}

void drawControl() {

  tft.fillScreen(BG_COLOR);
  const char* title = controlPage == 1 ? "MOVE" : (controlPage == 2 ? "PATTERNS" : "DEV TOOLS");
  drawCentered(title, 28, TFT_CYAN);
  if (!tmcReady) drawCentered("NO DRIVER", 64, TFT_RED);
  else if (controlPage == 1) drawCentered("STEP mm", 64, TFT_WHITE);

  if (controlPage == 0) {
    drawButton(20, 84, 200, 48, "MOVE", BUTTON_COLOR);
    drawButton(20, 140, 200, 48, "PATTERNS", BUTTON_COLOR);
    // Both of these move the pen
    drawButton(20, 196, 92, 40, "LOWER", BUTTON_COLOR);
    drawButton(128, 196, 92, 40, "RAISE", BUTTON_COLOR);
    drawButton(20, 244, 200, 40, "BACK", BUTTON_COLOR);
  } else if (controlPage == 1) {
    const char* sizes[] = { "0.1", "1", "10" };
    for (int i = 0; i < 3; ++i) {
      drawButton(20 + i * 70, 80, 60, 36, sizes[i],
                 i == stepChoice ? TFT_NAVY : BUTTON_COLOR);
    }
    drawButton(20, 120, 92, 36, "X REV", BUTTON_COLOR);
    drawButton(128, 120, 92, 36, "X FWD", BUTTON_COLOR);
    drawButton(20, 160, 92, 36, "Y REV", BUTTON_COLOR);
    drawButton(128, 160, 92, 36, "Y FWD", BUTTON_COLOR);
    drawButton(20, 244, 200, 40, "BACK", BUTTON_COLOR);
  } else {
    drawButton(20, 84, 92, 40, "TEST", TFT_DARKGREEN);
    drawButton(128, 84, 92, 40, "FRAME", TFT_DARKGREEN);
    drawButton(20, 136, 200, 40, "CENTER", TFT_DARKGREEN);
    drawButton(20, 188, 92, 40, "LOGO", TFT_DARKGREEN);
    drawButton(128, 188, 92, 40, "FLAG", TFT_DARKGREEN);
    // HOME is also the CANCEL key while something is moving
    drawButton(20, 244, 92, 40, homingNow ? "CANCEL" : "HOME", homingNow ? TFT_RED : TFT_NAVY);
    drawButton(128, 244, 92, 40, "BACK", BUTTON_COLOR);
  }
  drawPowerButton();
}

void drawTestFrame() {

  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setTextFont(1);
  tft.setTextSize(2);
  tft.setCursor(36, 8);
  tft.print("TOUCH TEST");

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setCursor(16, 36);
  tft.print("Drag on screen");

  tft.setCursor(16, 64);
  tft.print("X:---  Y:---");

  drawButton(10, 262, 105, 46, "RECAL", TFT_NAVY);
  drawButton(125, 262, 105, 46, "DONE", BUTTON_COLOR);
  drawBluetoothLogo();
}

void showTouchPoint(uint16_t x, uint16_t y) {

  if (y >= 250) return;

  tft.fillCircle(x, y, 3, TFT_YELLOW);

  tft.fillRect(16, 64, 210, 20, TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextFont(1);
  tft.setTextSize(2);
  tft.setCursor(16, 64);
  tft.printf("X:%3u  Y:%3u", x, y);
}

void waitForRelease() {

  while (tft.getTouchRawZ() > Z_RELEASE) {
    delay(10);
  }
  fingerDown = false;
  pressedOnce = false;
}

void updateFinger() {

  uint16_t z = tft.getTouchRawZ();
  if (z >= Z_PRESS) fingerDown = true;
  else if (z <= Z_RELEASE) fingerDown = false;
}

void runCalibration() {

  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextFont(1);
  tft.setTextSize(2);
  tft.setCursor(18, 140);
  tft.print("Tap each corner");

  tft.calibrateTouch(calData, TFT_YELLOW, TFT_BLACK, 18);

  prefs.begin("touch", false);
  prefs.putBytes("cal", calData, sizeof(calData));
  prefs.putBool("ok", true);
  prefs.end();

  Serial.printf("Saved cal: %u %u %u %u %u\n",
                calData[0], calData[1], calData[2], calData[3], calData[4]);
  waitForRelease();
}

bool loadCalibration() {

  prefs.begin("touch", false);
  bool saved = prefs.getBool("ok", false);
  size_t got = prefs.getBytes("cal", calData, sizeof(calData));
  prefs.end();

  if (saved && got == sizeof(calData)) {
    tft.setTouch(calData);
    Serial.printf("Loaded cal: %u %u %u %u %u\n",
                  calData[0], calData[1], calData[2], calData[3], calData[4]);
    return true;
  }
  return false;
}

void startDriver() {

  pinMode(TMC_EN, OUTPUT);
  digitalWrite(TMC_EN, HIGH);
  for (int axis = 0; axis < 2; ++axis) {
    pinMode(STEP_PIN[axis], OUTPUT);
    digitalWrite(STEP_PIN[axis], LOW);
    pinMode(DIR_PIN[axis], OUTPUT);
    digitalWrite(DIR_PIN[axis], LOW);
    pinMode(LIMIT_PIN[axis], INPUT_PULLUP);
  }
  tmcReady = true;
  Serial.printf("Step/dir ready, X %d and Y %d microsteps, coils off\n",
                MICROSTEPS[AXIS_X], MICROSTEPS[AXIS_Y]);
}

// Turns the servo to an angle. 544 us is 0 degrees and 2400 us is 180, like the Arduino Servo library
float penNow = 15.0f;

void penAngle(float degrees) {

  penNow = degrees;
  const uint32_t pulseUs = 544 + (uint32_t)(degrees * (2400 - 544) / 180.0f + 0.5f);
  ledcWrite(SERVO_PIN, pulseUs * 65535UL / 20000);
}

// To 20, a short wait, then back to 15
void raisePen() {

  penAngle(20);
  delay(200);
  penAngle(15);
  penIsDown = false;
  Serial.println("Pen servo at 15");
}

// A ramp so the pen does not slam onto the paper: 40 steps of 10 ms
void lowerPen() {

  const float from = penNow;
  const int steps = 40;
  for (int i = 1; i <= steps; ++i) {
    const float t = (float)i / (float)steps;
    const float left = 1.0f - t;
    const float eased = 1.0f - left * left * left;
    penAngle(from * (1.0f - eased));
    delay(10);
  }
  penAngle(0);
  penIsDown = true;
  Serial.println("Pen servo at 0");
}

void startPen() {

  if (!ledcAttach(SERVO_PIN, 50, 16)) {
    Serial.println("Servo pin did not start");
    return;
  }
  raisePen();
}

void setup() {

  Serial.begin(115200);
  delay(200);
  Serial.println("Starting ESP32 TFT...");

  pinMode(TMC_EN, OUTPUT);
  digitalWrite(TMC_EN, HIGH);

  backlightOn();
  pinMode(TOUCH_IRQ, INPUT);

  tft.init();
  tft.setRotation(2);

  if (loadCalibration()) {
    inTest = false;
    inSettings = false;
    drawHome();
    Serial.println("Display ready");
  } else {
    runCalibration();
    drawTestFrame();
    Serial.println("Touch test ready");
  }

  startBle();
  startDriver();
  startPen();
}

void handleTest(uint16_t x, uint16_t y) {

  if (y >= 262 && y <= 308) {
    if (x >= 10 && x <= 115) {
      waitForRelease();
      runCalibration();
      drawTestFrame();
      return;
    }
    if (x >= 125 && x <= 230) {
      inTest = false;
      waitForRelease();
      if (inSettings) drawSettings();
      else drawHome();
      return;
    }
  }

  showTouchPoint(x, y);
  Serial.printf("Test X=%u Y=%u\n", x, y);
}

bool switchClosed(int axis) {

  return digitalRead(LIMIT_PIN[axis]) == LOW;
}

bool cancelHit() {

  if (homeCancel) return true;
  uint16_t x = 0;
  uint16_t y = 0;
  if (tft.getTouch(&x, &y) && x >= cancelBox[0] && x <= cancelBox[1] &&
      y >= cancelBox[2] && y <= cancelBox[3]) {
    homeCancel = true;
  }
  return homeCancel;
}

bool movingTowardSwitch(int axis, bool forward) {

  return forward == HOME_FORWARD[axis];
}

uint32_t stepPeriodUs(int axis, int mmPerS) {

  const uint32_t pulses = (uint32_t)pulsesForMm(axis, 1);
  return 1000000UL / (static_cast<uint32_t>(mmPerS) * (pulses ? pulses : 1));
}

// EN is active low. X sometimes drops out, so every move drives it low again
void enableDrivers() {

  pinMode(TMC_EN, OUTPUT);
  digitalWrite(TMC_EN, LOW);
}

// Last level written to each DIR pin. A new level needs 5 ms to settle
int dirLevel[2] = { -1, -1 };

void setDir(int axis, bool forward) {

  const int level = forward ? HIGH : LOW;
  if (dirLevel[axis] == level) return;
  digitalWrite(DIR_PIN[axis], level);
  dirLevel[axis] = level;
  delay(5);
}

// Stops early when stopOnSwitch is set and it runs into the switch
int stepAxis(int axis, bool forward, int steps, uint32_t periodUs, bool stopOnSwitch) {

  if (!tmcReady || steps <= 0) return 0;
  const bool watch = stopOnSwitch && movingTowardSwitch(axis, forward);
  if (watch && switchClosed(axis)) return 0;

  enableDrivers();
  setDir(axis, forward);
  // 20 us high. A long cable to the X driver can swallow a shorter pulse
  const uint32_t highUs = 20;
  const uint32_t interval = periodUs > highUs + 4 ? periodUs : highUs + 4;
  const uint32_t start = micros();
  int done = 0;
  for (int i = 0; i < steps; ++i) {
    if ((done & 255) == 0) digitalWrite(TMC_EN, LOW);
    if (homingNow && (done & 15) == 0 && cancelHit()) break;
    if (watch && switchClosed(axis)) break;
    digitalWrite(STEP_PIN[axis], HIGH);
    delayMicroseconds(highUs);
    digitalWrite(STEP_PIN[axis], LOW);
    const uint32_t due = start + (uint32_t)(done + 1) * interval;
    while ((int32_t)(due - micros()) > 0) {}
    ++done;
  }
  if (posKnown) {
    posSteps[axis] += (forward == HOME_FORWARD[axis]) ? -done : done;
  }
  return done;
}

void jogMotor(int axis, bool forward) {

  if (!tmcReady) return;
  // The buttons are 0.1, 1 and 10 mm
  const int tenthsOfMm = stepChoice == 0 ? 1 : (stepChoice == 1 ? 10 : 100);
  const int steps = (int)pulsesForMm(axis, tenthsOfMm) / 10;
  const int done = stepAxis(axis, forward, steps, stepPeriodUs(axis, JOG_MM_PER_S), true);
  Serial.printf("Jog %c %s %d steps\n", AXIS_NAME[axis], forward ? "FWD" : "REV", done);
}

void drawControlStatus(const char* text, uint16_t color) {

  tft.fillRect(8, 58, 224, 22, BG_COLOR);
  drawCentered(text, 64, color);
}

// Seek the switch, creep onto it, then back off until it opens. That edge is zero
bool homeAxis(int axis) {

  const bool toward = HOME_FORWARD[axis];
  const bool away = !toward;
  const uint32_t seekUs = stepPeriodUs(axis, HOME_SEEK_MM_S);
  const uint32_t creepUs = stepPeriodUs(axis, HOME_CREEP_MM_S);

  if (homeCancel) return false;
  if (switchClosed(axis)) {
    stepAxis(axis, away, (int)pulsesForMm(axis, HOME_RELEASE_MM), seekUs, false);
    if (homeCancel || switchClosed(axis)) return false;
  }

  stepAxis(axis, toward, (int)pulsesForMm(axis, HOME_SEEK_MM[axis]), seekUs, true);
  if (homeCancel || !switchClosed(axis)) return false;

  stepAxis(axis, away, (int)pulsesForMm(axis, 3), seekUs, false);
  if (homeCancel) return false;
  stepAxis(axis, toward, (int)pulsesForMm(axis, 8), creepUs, true);
  if (homeCancel || !switchClosed(axis)) return false;

  stepAxis(axis, away, (int)pulsesForMm(axis, HOME_BACKOFF_MM), creepUs, false);
  const bool ok = !homeCancel && !switchClosed(axis);
  if (ok) posSteps[axis] = 0;
  return ok;
}

bool homeBoth() {

  posKnown = false;
  homingNow = true;
  homeCancel = false;
  if (inControl) {
    drawControl();
    drawControlStatus("HOMING", TFT_CYAN);
  }
  raisePen();
  const bool xOk = !homeCancel && homeAxis(AXIS_X);
  const bool yOk = xOk && !homeCancel && homeAxis(AXIS_Y);
  homingNow = false;
  posKnown = xOk && yOk;
  if (inControl) drawControl();
  Serial.printf("Home X %s, Y %s%s\n", xOk ? "ok" : "missed", yOk ? "ok" : "missed",
                homeCancel ? " cancelled" : "");
  return xOk && yOk;
}

// Millimeters away from the switch, as steps. Never past the far limit
long stepsForMm(int axis, float mm) {

  if (mm < 0) mm = 0;
  if (mm > DRAW_FAR[axis]) mm = DRAW_FAR[axis];
  return lroundf(mm * (200.0f * MICROSTEPS[axis]) * CAL_COMMAND_MM
                 / (40.0f * CAL_MEASURED_MM[axis]));
}

// A straight line to a point, in steps from zero. Both motors step in the same loop (Bresenham)
bool moveLineSteps(long tx, long ty) {

  if (homeCancel || !posKnown || !tmcReady) return false;
  const long target[2] = { tx, ty };
  long count[2];
  bool away[2];
  bool forward[2];
  bool watch[2];
  for (int a = 0; a < 2; ++a) {
    const long delta = target[a] - posSteps[a];
    away[a] = delta > 0;
    count[a] = delta < 0 ? -delta : delta;
    forward[a] = away[a] ? !HOME_FORWARD[a] : HOME_FORWARD[a];
    watch[a] = count[a] > 0 && movingTowardSwitch(a, forward[a]);
  }
  const long major = count[0] > count[1] ? count[0] : count[1];
  if (major == 0) return true;

  const float mmX = (float)count[0] / (float)pulsesForMm(AXIS_X, 1);
  const float mmY = (float)count[1] / (float)pulsesForMm(AXIS_Y, 1);
  const float lengthMm = sqrtf(mmX * mmX + mmY * mmY);
  const uint32_t highUs = 20;
  uint32_t interval = (uint32_t)(lengthMm * 1000000.0f / PATTERN_MM_PER_S / (float)major);
  if (interval < highUs + 4) interval = highUs + 4;

  enableDrivers();
  for (int a = 0; a < 2; ++a) {
    if (count[a] > 0) setDir(a, forward[a]);
  }

  long err[2] = { major / 2, major / 2 };
  long done[2] = { 0, 0 };
  const uint32_t start = micros();
  long i = 0;
  bool blocked = false;
  for (; i < major; ++i) {
    if ((i & 255) == 0) digitalWrite(TMC_EN, LOW);
    if (homingNow && (i & 15) == 0 && cancelHit()) break;
    bool step[2] = { false, false };
    for (int a = 0; a < 2; ++a) {
      err[a] += count[a];
      if (err[a] >= major) {
        err[a] -= major;
        step[a] = true;
        if (watch[a] && switchClosed(a)) blocked = true;
      }
    }
    if (blocked) break;
    if (step[0]) digitalWrite(STEP_PIN[0], HIGH);
    if (step[1]) digitalWrite(STEP_PIN[1], HIGH);
    delayMicroseconds(highUs);
    digitalWrite(STEP_PIN[0], LOW);
    digitalWrite(STEP_PIN[1], LOW);
    if (step[0]) ++done[0];
    if (step[1]) ++done[1];
    const uint32_t due = start + (uint32_t)(i + 1) * interval;
    while ((int32_t)(due - micros()) > 0) {}
  }
  for (int a = 0; a < 2; ++a) {
    posSteps[a] += away[a] ? done[a] : -done[a];
  }
  return !homeCancel && !blocked && i == major;
}

// The middle of the hex socket, in steps from zero
long centerSteps(int axis) {

  return pulsesForMm(axis, axis == AXIS_X ? HEX_CX : HEX_CY);
}

bool goCenter() {

  if (penIsDown) raisePen();
  return moveLineSteps(centerSteps(AXIS_X), centerSteps(AXIS_Y));
}

// Straight line to a point in millimeters, with the pen up or down
bool moveToMm(float xMm, float yMm, bool down) {

  if (homeCancel) return false;
  if (down != penIsDown) {
    if (down) {
      lowerPen();
      delay(50);
    } else {
      raisePen();
    }
  }
  return moveLineSteps(stepsForMm(AXIS_X, xMm), stepsForMm(AXIS_Y, yMm));
}

bool moveTo(int xMm, int yMm, bool down) {

  return moveToMm((float)xMm, (float)yMm, down);
}

// A circle of 72 short straight lines. Radius in millimeters
bool drawCircle(float cx, float cy, float radiusMm) {

  const int segments = 72;
  for (int i = 0; i <= segments; ++i) {
    const float angle = 2.0f * PI * (float)(i % segments) / (float)segments;
    if (!moveToMm(cx + radiusMm * cosf(angle), cy + radiusMm * sinf(angle), i != 0)) {
      return false;
    }
  }
  return true;
}

// Test pattern: a cross with two circles on the sheet center, a ruler and a rectangle next to it
bool drawTest() {

  // The cross is exactly on the hex center
  const int cx = HEX_CX;
  const int cy = HEX_CY;
  if (!moveTo(cx - 10, cy, false)) return false;
  if (!moveTo(cx + 10, cy, true)) return false;
  if (!moveTo(cx, cy - 10, false)) return false;
  if (!moveTo(cx, cy + 10, true)) return false;

  // 10 mm * cos 45 degrees is 7.07 mm, so the diagonals end on the circle
  const float d = 7.07f;
  if (!moveToMm(cx - d, cy - d, false)) return false;
  if (!moveToMm(cx + d, cy + d, true)) return false;
  if (!moveToMm(cx - d, cy + d, false)) return false;
  if (!moveToMm(cx + d, cy - d, true)) return false;

  if (!drawCircle(cx, cy, 10.0f)) return false;
  if (!drawCircle(cx, cy, 5.0f)) return false;

  // Corner sits under the cross. Y lines run across, X lines run toward the motor
  const int cornerX = cx - 18;
  const int cornerY = cy;
  const int len[4] = { 5, 10, 15, 20 };
  for (int i = 0; i < 4; ++i) {
    const int x = cornerX - i * 4;
    if (!moveTo(x, cornerY, false)) return false;
    if (!moveTo(x, cornerY + len[i], true)) return false;
  }
  for (int i = 0; i < 4; ++i) {
    const int y = cornerY - i * 4;
    if (!moveTo(cornerX, y, false)) return false;
    if (!moveTo(cornerX - len[i], y, true)) return false;
  }

  const int top = cornerX - 20 - 6;
  const int bottom = top - 15;
  const int left = cy - 12;
  const int right = left + 25;
  if (!moveTo(top, left, false)) return false;
  if (!moveTo(top, right, true)) return false;
  if (!moveTo(bottom, right, true)) return false;
  if (!moveTo(bottom, left, true)) return false;
  return moveTo(top, left, true);
}

// The edge of the app's drawing area. A side past a limit is drawn at the limit
bool drawFrame() {

  const float x0 = (float)(HEX_CX - KEEP_HALF_MM[AXIS_X]);
  const float x1 = (float)(HEX_CX + KEEP_HALF_MM[AXIS_X]);
  const float y0 = (float)(HEX_CY - KEEP_HALF_MM[AXIS_Y]);
  const float y1 = (float)(HEX_CY + KEEP_HALF_MM[AXIS_Y]);
  Serial.printf("Frame wanted X %.0f to %.0f, Y %.0f to %.0f, limits 0 to %d and %d\n",
                x0, x1, y0, y1, DRAW_FAR[AXIS_X], DRAW_FAR[AXIS_Y]);
  if (!moveToMm(x0, y0, false)) return false;
  if (!moveToMm(x1, y0, true)) return false;
  if (!moveToMm(x1, y1, true)) return false;
  if (!moveToMm(x0, y1, true)) return false;
  return moveToMm(x0, y0, true);
}

// G-code to machine. The page middle goes to the pen center, page up is X away from its switch, page right is Y away from its switch
const float PAGE_MID_X = 74.0f;
const float PAGE_MID_Y = 105.0f;
const float PAGE_UP_TO_X = 1.0f;
const float PAGE_RIGHT_TO_Y = 1.0f;

void pageToMachine(float pageX, float pageY, float& machineX, float& machineY) {

  machineX = HEX_CX + PAGE_UP_TO_X * (pageY - PAGE_MID_Y);
  machineY = HEX_CY + PAGE_RIGHT_TO_Y * (pageX - PAGE_MID_X);
}

// One G-code word. G0 and G1 are straight moves, M3 and M5 move the pen
bool runGcode(const GcodeCmd& c) {

  if (homeCancel) return false;
  if (c.op == GC_M5) {
    if (penIsDown) raisePen();
    return true;
  }
  if (c.op == GC_M3) {
    if (!penIsDown) {
      lowerPen();
      delay(50);
    }
    return true;
  }
  float x = 0;
  float y = 0;
  pageToMachine(c.x / 100.0f, c.y / 100.0f, x, y);
  return moveLineSteps(stepsForMm(AXIS_X, x), stepsForMm(AXIS_Y, y));
}

// True if every move in the table is inside the reachable area
bool gcodeFits(const GcodeCmd* table, int count) {

  for (int i = 0; i < count; ++i) {
    if (table[i].op > GC_G1) continue;
    float x = 0;
    float y = 0;
    pageToMachine(table[i].x / 100.0f, table[i].y / 100.0f, x, y);
    if (x < 0 || y < 0 || x > DRAW_FAR[AXIS_X] || y > DRAW_FAR[AXIS_Y]) {
      Serial.printf("G-code move %d is outside: X %.1f Y %.1f\n", i, x, y);
      return false;
    }
  }
  return true;
}

// Everything has arrived, offer PRINT. Points past the limit are pulled back by stepsForMm
void jobPrepare() {

  jobDone = 0;
  setJobNote("", false);
  jobState = JOB_READY;
  Serial.printf("Drawing is here: %d instructions\n", (int)jobTotal);
}

bool drawGcode(const GcodeCmd* table, int count) {

  if (!gcodeFits(table, count)) return false;
  for (int i = 0; i < count; ++i) {
    if (!runGcode(table[i])) return false;
  }
  return true;
}

// Runs the stored drawing, one instruction at a time
bool runJob() {

  uint32_t lastDraw = 0;
  for (int i = 0; i < jobTotal; ++i) {
    if (!runGcode(jobCmds[i])) return false;
    jobDone = i + 1;
    if (millis() - lastDraw > 300) {
      lastDraw = millis();
      drawJobBars();
    }
  }
  return true;
}

// PRINT: home, run the stored drawing, park, and show how it went
void printJob() {

  if (jobState != JOB_READY && jobState != JOB_DONE) return;
  if (!tmcReady) {
    setJobNote("No driver", true);
    drawHome();
    return;
  }
  jobState = JOB_PRINTING;
  jobPhase = 0;
  jobDone = 0;
  setJobNote("", false);
  cancelBox[0] = 20;
  cancelBox[1] = 220;
  cancelBox[2] = 222;
  cancelBox[3] = 258;
  drawHome();

  const uint32_t began = millis();
  enableDrivers();
  const bool homed = homeBoth();
  bool ok = false;
  if (homed && !homeCancel) {
    jobPhase = 1;
    homingNow = true;
    homeCancel = false;
    raisePen();
    drawJobBars();
    ok = runJob();
    if (ok && !homeCancel) {
      if (penIsDown) raisePen();
      ok = moveLineSteps(stepsForMm(AXIS_X, 0), centerSteps(AXIS_Y));
    }
  }
  if (penIsDown) raisePen();
  homingNow = false;
  digitalWrite(TMC_EN, HIGH);
  cancelBox[0] = 20;
  cancelBox[1] = 112;
  cancelBox[2] = 244;
  cancelBox[3] = 284;

  if (homeCancel) setJobNote("Cancelled", true);
  else if (!homed) setJobNote("Homing missed", true);
  else if (!ok) setJobNote("Stopped", true);
  else setJobNote("Printed", false);
  homeCancel = false;
  jobState = ok ? JOB_DONE : JOB_READY;
  Serial.printf("Print %s after %lu s\n",
                ok ? "done" : "stopped", (unsigned long)((millis() - began) / 1000));
  drawHome();
}

void finishMotion(bool ok) {

  if (penIsDown) raisePen();
  homingNow = false;
  if (!inControl) return;
  drawControl();
  if (homeCancel) drawControlStatus("CANCELLED", TFT_RED);
  else drawControlStatus(ok ? "DREW" : "STOPPED", ok ? TFT_GREEN : TFT_RED);
  limitShown = (switchClosed(AXIS_X) ? 1 : 0) | (switchClosed(AXIS_Y) ? 2 : 0);
}

void runPattern(int which) {

  if (!tmcReady) {
    drawControlStatus("NO DRIVER", TFT_RED);
    return;
  }
  // Home every time, so a lost step does not carry into the next run
  enableDrivers();
  const bool homed = homeBoth();
  if (!homed || homeCancel) {
    showHomeResult(homed);
    return;
  }
  const char* names[] = { "TEST", "FRAME", "CENTER", "LOGO", "FLAG" };
  const char* name = names[which];
  homingNow = true;
  homeCancel = false;
  if (inControl) {
    drawControl();
    drawControlStatus(name, TFT_CYAN);
  }
  raisePen();
  bool ok = false;
  if (which == 0) ok = drawTest();
  else if (which == 1) ok = drawFrame();
  else if (which == 2) ok = goCenter();
  else if (which == 3) ok = drawGcode(LOGO_GCODE, LOGO_GCODE_COUNT);
  else ok = drawGcode(FLAG_GCODE, FLAG_GCODE_COUNT);
  // Park when done: Y to the middle and X to its home end
  if (ok && !homeCancel && which != 2) {
    if (penIsDown) raisePen();
    ok = moveLineSteps(stepsForMm(AXIS_X, 0), centerSteps(AXIS_Y));
  }
  Serial.printf("Pattern %s %s\n", name,
                homeCancel ? "cancelled" : (ok ? "done" : "stopped"));
  finishMotion(ok);
}

void showHomeResult(bool ok) {

  if (!inControl) return;
  if (homeCancel) drawControlStatus("CANCELLED", TFT_RED);
  else drawControlStatus(ok ? "HOMED" : "MISSED", ok ? TFT_GREEN : TFT_RED);
  limitShown = (switchClosed(AXIS_X) ? 1 : 0) | (switchClosed(AXIS_Y) ? 2 : 0);
}

void serviceHomeRequest() {

  if (!homeRequested) return;
  homeRequested = false;
  if (!tmcReady) return;
  const bool leaveOff = !inControl;
  digitalWrite(TMC_EN, LOW);
  if (inControl) drawControlStatus("HOMING", TFT_CYAN);
  showHomeResult(homeBoth());
  if (leaveOff) digitalWrite(TMC_EN, HIGH);
}

void serviceLimits() {

  if (!inControl || blePopup) {
    limitShown = -1;
    return;
  }
  const int now = (switchClosed(AXIS_X) ? 1 : 0) | (switchClosed(AXIS_Y) ? 2 : 0);
  if (now == limitShown) return;
  limitShown = now;
  char text[20];
  snprintf(text, sizeof(text), "X %s  Y %s", (now & 1) ? "HIT" : "---", (now & 2) ? "HIT" : "---");
  drawControlStatus(text, now ? TFT_YELLOW : TFT_WHITE);
}

void handleUI(uint16_t x, uint16_t y) {

  Serial.printf("Touch: X=%u Y=%u\n", x, y);

  if (x <= 36 && y <= 36) {
    waitForRelease();
    powerOff();
  }

  if (x < 20 || x > 220) return;

  if (inControl) {
    if (controlPage == 0) {
      if (y >= 84 && y <= 132) {
        controlPage = 1;
        waitForRelease();
        drawControl();
      } else if (y >= 140 && y <= 188) {
        controlPage = 2;
        waitForRelease();
        drawControl();
      } else if (y >= 196 && y <= 236 && x <= 112) {
        waitForRelease();
        lowerPen();
      } else if (y >= 196 && y <= 236 && x >= 128) {
        waitForRelease();
        raisePen();
      } else if (y >= 244 && y <= 284) {
        // Back to SETTINGS
        inControl = false;
        inSettings = true;
        digitalWrite(TMC_EN, HIGH);
        waitForRelease();
        drawSettings();
      }
    } else if (controlPage == 1) {
      if (y >= 80 && y <= 116) {
        int picked = -1;
        if (x >= 20 && x <= 80) picked = 0;
        else if (x >= 90 && x <= 150) picked = 1;
        else if (x >= 160 && x <= 220) picked = 2;
        if (picked >= 0 && picked != stepChoice) {
          stepChoice = picked;
          waitForRelease();
          drawControl();
        }
      } else if (y >= 120 && y <= 156 && (x <= 112 || x >= 128)) {
        waitForRelease();
        jogMotor(AXIS_X, x >= 128);
      } else if (y >= 160 && y <= 196 && (x <= 112 || x >= 128)) {
        waitForRelease();
        jogMotor(AXIS_Y, x >= 128);
      } else if (y >= 244 && y <= 284) {
        controlPage = 0;
        waitForRelease();
        drawControl();
      }
    } else {
      if (y >= 84 && y <= 124 && (x <= 112 || x >= 128)) {
        waitForRelease();
        runPattern(x >= 128 ? 1 : 0);
      } else if (y >= 136 && y <= 176) {
        waitForRelease();
        runPattern(2);
      } else if (y >= 188 && y <= 228 && (x <= 112 || x >= 128)) {
        waitForRelease();
        runPattern(x >= 128 ? 4 : 3);
      } else if (y >= 244 && y <= 284 && x <= 112) {
        waitForRelease();
        drawControlStatus("HOMING", TFT_CYAN);
        showHomeResult(homeBoth());
      } else if (y >= 244 && y <= 284 && x >= 128) {
        controlPage = 0;
        waitForRelease();
        drawControl();
      }
    }
    return;
  }

  if (!inSettings) {
    if (y >= 268 && y <= 308) {
      inSettings = true;
      waitForRelease();
      drawSettings();
    } else if (y >= 222 && y <= 258) {
      const int state = jobState;
      if (state == JOB_RECEIVING) {
        waitForRelease();
        cancelPlot();
        drawHome();
      } else if (state == JOB_READY || state == JOB_DONE) {
        waitForRelease();
        printJob();
      }
    }
    return;
  }

  if (y >= 76 && y <= 120) {
    waitForRelease();
    inTest = true;
    runCalibration();
    drawTestFrame();
  } else if (y >= 128 && y <= 172) {
    inSettings = false;
    inControl = true;
    controlPage = 0;
    if (tmcReady) digitalWrite(TMC_EN, LOW);
    waitForRelease();
    drawControl();
  } else if (y >= 180 && y <= 224 && bleLinkOk) {
    waitForRelease();
    bleLinkOk = false;
    bleConnectRequest = false;
    if (bleServer && bleServer->getConnectedCount() > 0) {
      bleServer->disconnect(bleConnId);
    }
    drawSettings();
  } else if (y >= 232 && y <= 276) {
    inSettings = false;
    waitForRelease();
    drawHome();
  }
}

// Keeps the home screen in step with the drawing that is arriving
void serviceJob() {

  if (plotReceiving && millis() - plotLastByte > 800) {
    plotReceiving = false;
    plotUiDirty = true;
  }
  // The stream stopped early, so drop the drawing and say so
  if (jobState == JOB_RECEIVING && !plotReceiving) {
    Serial.printf("Drawing stopped at %d of %d\n", (int)jobStored, (int)jobTotal);
    jobDiscard("Incomplete, send again");
  }
  if (blePopup || inTest || inSettings || inControl) return;

  static uint32_t lastBars = 0;
  const int sig = jobState | (bleLinkOk ? 8 : 0) | (jobNoteSerial << 4);
  if (sig != homeSig) {
    drawHome();
    lastBars = millis();
  } else if (millis() - lastBars > 120 &&
             (jobStored != homeShownStored || jobDone != homeShownDone)) {
    lastBars = millis();
    drawJobBars();
  }
}

void loop() {

  serviceBle();
  serviceHomeRequest();
  serviceLimits();
  serviceJob();
  plotDirty = false;

  if (bleDisconnected) {
    bleDisconnected = false;
    if (blePopup || bleLogoDrawn) {
      blePopup = false;
      redrawCurrent();
    }
  }

  if (bleConnectRequest && !bleLinkOk && !blePopup) {
    bleConnectRequest = false;
    blePopup = true;
    pressedOnce = false;
    drawConnectPopup();
  }

  updateFinger();
 
  if (!fingerDown) {
    pressedOnce = false;
    return;
  }

  uint16_t x = 0;
  uint16_t y = 0;
  if (!tft.getTouch(&x, &y)) return;

  // Buttons act once per press. The test line keeps following the finger
  if (!pressedOnce) {
    pressedOnce = true;
    if (blePopup) handleConnectPopup(x, y);
    else if (inTest) handleTest(x, y);
    else handleUI(x, y);
    return;
  }

  if (inTest && !blePopup) showTouchPoint(x, y);
}

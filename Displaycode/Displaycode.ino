#include <TFT_eSPI.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <esp_bt.h>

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

// Driver 1 has MS1 at 3.3 V, which is 32 microsteps. Driver 2 has both at ground, which is 8
const int MICROSTEPS[2] = { 32, 8 };

// 200 full steps per turn, one turn moves 40 mm of belt
const int PULSES_PER_MM[2] = { 200 * MICROSTEPS[0] / 40, 200 * MICROSTEPS[1] / 40 };
#define JOG_MM_PER_S  10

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
    if (code == 0) {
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
    } else if (code == 5) {
      plotPenDown = false;
      notePlot();
      Serial.println("PEN UP");
    } else if (code == 3 && !plotHalted) {
      plotPenDown = true;
      notePlot();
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
  if (code == 0 || code == 1) {
    const char* px = strchr(s, 'X');
    if (!px) px = strchr(s, 'x');
    const char* py = strchr(s, 'Y');
    if (!py) py = strchr(s, 'y');
    if (px) plotX = static_cast<float>(atof(px + 1));
    if (py) plotY = static_cast<float>(atof(py + 1));
    ++plotMoves;
    notePlot();
    Serial.printf("%s X%.2f Y%.2f\n", code == 0 ? "G0" : "G1", plotX, plotY);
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

void showPlotStatus() {
  const bool down = plotPenDown;
  const int moves = plotMoves;
  const bool halted = plotHalted;
  tft.fillRect(8, 286, 224, 26, BG_COLOR);
  tft.setTextColor(halted ? TFT_RED : (down ? TFT_YELLOW : TFT_WHITE), BG_COLOR);
  tft.setTextFont(1);
  tft.setTextSize(2);
  tft.setCursor(8, 292);
  if (halted) tft.print("CANCELLED");
  else tft.printf("%s %d", down ? "PEN DOWN" : "PEN UP", moves);
}

void cancelPlot() {
  plotHalted = true;
  plotPenDown = false;
  plotLineLen = 0;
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

void drawHome() {

  tft.fillScreen(BG_COLOR);

  drawCentered("Toms Terrific", 28, TFT_CYAN);
  drawCentered("Drawing Robot", 52, TFT_CYAN);

  tft.drawFastHLine(16, 84, 208, TFT_CYAN);

  drawButton(20, 100, 200, 48, "SETTINGS", BUTTON_COLOR);
  drawButton(20, 156, 200, 48, "CONTROL", BUTTON_COLOR);
  if (plotReceiving) drawButton(20, 212, 200, 48, "CANCEL", TFT_RED);
  drawPowerButton();
  drawBluetoothLogo();
}

void drawSettings() {

  tft.fillScreen(BG_COLOR);

  drawCentered("SETTINGS", 36, TFT_CYAN);
  tft.drawFastHLine(16, 68, 208, TFT_CYAN);

  drawButton(20, 76, 200, 44, "RECAL", TFT_NAVY);
  drawButton(20, 128, 200, 44, "DISCONNECT", TFT_RED);
  // Both of these move the pen
  drawButton(20, 180, 92, 44, "LOWER", BUTTON_COLOR);
  drawButton(128, 180, 92, 44, "RAISE", BUTTON_COLOR);
  drawButton(20, 232, 200, 44, "BACK", BUTTON_COLOR);
  drawPowerButton();
  drawBluetoothLogo();
}

void drawControl() {

  tft.fillScreen(BG_COLOR);
  drawCentered("CONTROL", 28, TFT_CYAN);
  tft.drawFastHLine(16, 56, 208, TFT_CYAN);
  drawCentered(tmcReady ? "STEP mm" : "NO DRIVER", 64, tmcReady ? TFT_WHITE : TFT_RED);

  const char* sizes[] = { "0.1", "1", "10" };
  for (int i = 0; i < 3; ++i) {
    drawButton(20 + i * 70, 86, 60, 40, sizes[i],
               i == stepChoice ? TFT_NAVY : BUTTON_COLOR);
  }
  drawButton(20, 134, 92, 44, "X REV", BUTTON_COLOR);
  drawButton(128, 134, 92, 44, "X FWD", BUTTON_COLOR);
  drawButton(20, 186, 92, 44, "Y REV", BUTTON_COLOR);
  drawButton(128, 186, 92, 44, "Y FWD", BUTTON_COLOR);
  drawButton(20, 238, 200, 40, "BACK", BUTTON_COLOR);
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
  }
  tmcReady = true;
  Serial.printf("Step/dir ready, X %d and Y %d microsteps, coils off\n",
                MICROSTEPS[AXIS_X], MICROSTEPS[AXIS_Y]);
}

// Turns the servo to an angle. 544 us is 0 degrees and 2400 us is 180, like the Arduino Servo library
void penAngle(int degrees) {

  const uint32_t pulseUs = 544 + (uint32_t)degrees * (2400 - 544) / 180;
  ledcWrite(SERVO_PIN, pulseUs * 65535UL / 20000);
}

// To 20, a short wait, then back to 15
void raisePen() {

  penAngle(20);
  delay(200);
  penAngle(15);
  Serial.println("Pen servo at 15");
}

void lowerPen() {

  penAngle(0);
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

void jogMotor(int axis, bool forward) {

  if (!tmcReady) return;
  // The buttons are 0.1, 1 and 10 mm
  const int tenthsOfMm = stepChoice == 0 ? 1 : (stepChoice == 1 ? 10 : 100);
  const int steps = tenthsOfMm * PULSES_PER_MM[axis] / 10;
  // 10 mm/s is slow enough to start without a ramp
  const uint32_t periodUs = 1000000UL / (JOG_MM_PER_S * PULSES_PER_MM[axis]);
  digitalWrite(DIR_PIN[axis], forward ? HIGH : LOW);
  delay(5);
  for (int i = 0; i < steps; ++i) {
    digitalWrite(STEP_PIN[axis], HIGH);
    delayMicroseconds(20);
    digitalWrite(STEP_PIN[axis], LOW);
    delayMicroseconds(periodUs - 20);
  }
  Serial.printf("Jog %c %s %d steps\n", AXIS_NAME[axis], forward ? "FWD" : "REV", steps);
}

void handleUI(uint16_t x, uint16_t y) {

  Serial.printf("Touch: X=%u Y=%u\n", x, y);

  if (x <= 36 && y <= 36) {
    waitForRelease();
    powerOff();
  }

  if (x < 20 || x > 220) return;

  if (inControl) {
    if (y >= 86 && y <= 126) {
      int picked = -1;
      if (x >= 20 && x <= 80) picked = 0;
      else if (x >= 90 && x <= 150) picked = 1;
      else if (x >= 160 && x <= 220) picked = 2;
      if (picked >= 0 && picked != stepChoice) {
        stepChoice = picked;
        waitForRelease();
        drawControl();
      }
    } else if (y >= 134 && y <= 230 && (x <= 112 || x >= 128)) {
      // X row is 134 to 178, Y row is 186 to 230. REV is left, FWD is right
      int axis = -1;
      if (y <= 178) axis = AXIS_X;
      else if (y >= 186) axis = AXIS_Y;
      if (axis >= 0) {
        waitForRelease();
        jogMotor(axis, x >= 128);
      }
    } else if (y >= 238 && y <= 278) {
      inControl = false;
      digitalWrite(TMC_EN, HIGH);
      waitForRelease();
      drawHome();
    }
    return;
  }

  if (!inSettings) {
    if (y >= 100 && y <= 148) {
      inSettings = true;
      waitForRelease();
      drawSettings();
    } else if (y >= 156 && y <= 204) {
      inControl = true;
      if (tmcReady) digitalWrite(TMC_EN, LOW);
      waitForRelease();
      drawControl();
    } else if (plotReceiving && y >= 212 && y <= 260) {
      waitForRelease();
      cancelPlot();
      plotUiDirty = false;
      drawHome();
      showPlotStatus();
    }
    return;
  }

  if (y >= 76 && y <= 120) {
    waitForRelease();
    inTest = true;
    runCalibration();
    drawTestFrame();
  } else if (y >= 128 && y <= 172) {
    waitForRelease();
    bleLinkOk = false;
    bleConnectRequest = false;
    if (bleServer && bleServer->getConnectedCount() > 0) {
      bleServer->disconnect(bleConnId);
    }
    drawSettings();
  } else if (y >= 180 && y <= 224 && x <= 112) {
    waitForRelease();
    lowerPen();
  } else if (y >= 180 && y <= 224 && x >= 128) {
    waitForRelease();
    raisePen();
  } else if (y >= 232 && y <= 276) {
    inSettings = false;
    waitForRelease();
    drawHome();
  }
}

void servicePlotButton() {
  if (plotReceiving && millis() - plotLastByte > 800) {
    plotReceiving = false;
    plotUiDirty = true;
  }
  if (!plotUiDirty || blePopup || inTest || inSettings || inControl) return;
  plotUiDirty = false;
  drawHome();
  if (plotMoves || plotHalted || plotPenDown) showPlotStatus();
}

void loop() {

  serviceBle();
  servicePlotButton();

  if (plotDirty && !blePopup && !inTest) {
    plotDirty = false;
    showPlotStatus();
  }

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

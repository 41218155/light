#include <BLEDevice.h>
#include "config.h"
#if ENABLE_OLED
#include <Wire.h>
#include <U8g2lib.h>
#if OLED_SH1106
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, SCL_PIN, SDA_PIN);
#else
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, SCL_PIN, SDA_PIN);
#endif
#endif

enum Light : uint8_t { RED, GREEN, YELLOW };
Light light = RED;
uint8_t durations[] = {10, 20, 3};
bool automatic = true;
bool running = false;
uint32_t phaseStart = 0;
uint32_t lastDisplay = 0;
unsigned int playingHz = 0;
SemaphoreHandle_t stateLock;
uint8_t lastCommandOK = 1;

void showLamp() {
  const int pins[] = {RED_PIN, GREEN_PIN, YELLOW_PIN};
  for (int pin : pins) digitalWrite(pin, LED_ACTIVE_HIGH ? LOW : HIGH);
  digitalWrite(pins[light], LED_ACTIVE_HIGH ? HIGH : LOW);
}

void resetPhase(Light next, uint32_t now) {
  light = next;
  phaseStart = now;
  showLamp();
}

uint8_t remaining(uint32_t now) {
  if (!automatic || !running) return 0;
  const uint32_t total = durations[light] * 1000UL;
  const uint32_t elapsed = now - phaseStart;
  return elapsed >= total ? 0 : (total - elapsed + 999) / 1000;
}

void updateSignal(uint32_t now) {
  while (automatic && running && now - phaseStart >= durations[light] * 1000UL) {
    const uint32_t nextStart = phaseStart + durations[light] * 1000UL;
    resetPhase(light == RED ? GREEN : light == GREEN ? YELLOW : RED, nextStart);
  }
  unsigned int hz = 0;
  if (automatic && running && light == GREEN) {
    const uint32_t beat = (now - phaseStart) % 1000;
    if (remaining(now) > 10) {
      if (beat < 140) hz = 660;
    } else if (beat < 100 || (beat >= 220 && beat < 320)) {
      hz = 1320;
    }
  }
  if (hz != playingHz) {
    ledcWriteTone(BUZZER_PIN, hz);
    playingHz = hz;
  }
}

bool applyCommand(const uint8_t *data, size_t size, uint32_t now) {
  if (!size) return false;
  switch (data[0]) {
    case 1: case 2:
      if (size != 1) return false;
      running = data[0] == 1;
      break;
    case 3:
      if (size != 2 || data[1] > 1) return false;
      automatic = data[1] == 1;
      break;
    case 4:
      if (size != 2 || data[1] > YELLOW || automatic || !running) return false;
      resetPhase(static_cast<Light>(data[1]), now);
      return true;
    case 5:
      if (size != 4) return false;
      for (size_t i = 1; i < 4; ++i) if (data[i] < 1 || data[i] > 120) return false;
      memcpy(durations, data + 1, sizeof(durations));
      break;
    default: return false;
  }
  resetPhase(RED, now);
  return true;
}

class SignalCommands : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *value) override {
    xSemaphoreTake(stateLock, portMAX_DELAY);
    const uint32_t now = millis();
    updateSignal(now);
    lastCommandOK = applyCommand(value->getData(), value->getLength(), now);
    updateSignal(now);
    xSemaphoreGive(stateLock);
  }
};
class SignalStatus : public BLECharacteristicCallbacks {
  void onRead(BLECharacteristic *value) override {
    xSemaphoreTake(stateLock, portMAX_DELAY);
    const uint32_t now = millis();
    updateSignal(now);
    uint8_t snapshot[] = {1, automatic, running, light, remaining(now),
                                durations[RED], durations[GREEN], durations[YELLOW], lastCommandOK};
    value->setValue(snapshot, sizeof(snapshot));
    xSemaphoreGive(stateLock);
  }
};

void displayStatus(uint32_t now) {
#if ENABLE_OLED
  const char *names[] = {"red", "green", "yellow"};
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(0, 12, "TRAFFIC LAB");
  oled.drawStr(0, 26, !running ? "STOP / RED" : automatic ? "AUTO" : "MANUAL / HOLD");
  oled.drawStr(0, 40, names[light]);
  if (automatic && running) {
    char count[4];
    snprintf(count, sizeof(count), "%u", remaining(now));
    oled.setFont(u8g2_font_logisoso24_tf);
    oled.drawStr(78, 44, count);
  }
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(0, 62, "BLE: Traffic-Lab");
  oled.sendBuffer();
#endif
}

void setup() {
  Serial.begin(115200);
  for (int pin : {RED_PIN, GREEN_PIN, YELLOW_PIN}) pinMode(pin, OUTPUT);
  showLamp();
  if (!ledcAttach(BUZZER_PIN, 660, 8)) Serial.println("Buzzer initialization failed");
  ledcWrite(BUZZER_PIN, 0);
#if ENABLE_OLED
  Wire.begin(SDA_PIN, SCL_PIN);
  oled.setI2CAddress(OLED_ADDRESS << 1);
  oled.begin();
#endif
  stateLock = xSemaphoreCreateMutex();
  if (!stateLock || !BLEDevice::init("Traffic-Lab")) {
    Serial.println("BLE initialization failed");
    return;
  }
  BLEServer *server = BLEDevice::createServer();
  server->advertiseOnDisconnect(true);
  BLEService *service = server->createService(SERVICE_UUID);
  static SignalCommands commands;
  static SignalStatus status;
  service->createCharacteristic(COMMAND_UUID, BLECharacteristic::PROPERTY_WRITE)->setCallbacks(&commands);
  service->createCharacteristic(STATUS_UUID, BLECharacteristic::PROPERTY_READ)->setCallbacks(&status);
  service->start();
  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setScanResponse(true);
  advertising->setMinPreferred(0x06);
  advertising->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
  Serial.println("BLE ready: Traffic-Lab");
}

void loop() {
  if (stateLock) {
    xSemaphoreTake(stateLock, portMAX_DELAY);
    const uint32_t now = millis();
    updateSignal(now);
    if (now - lastDisplay >= 200) {
      displayStatus(now);
      lastDisplay = now;
    }
    xSemaphoreGive(stateLock);
  }
  delay(2);
}

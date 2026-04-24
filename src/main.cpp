#include "Arduino.h"
#include "BLEDevice.h"
#include "BLEServer.h"
#include "BLEUtils.h"
#include "BLE2902.h"
#include "pot_module.h"

// ── BLE UUID (Nordic UART Service — стандартный, любой терминал) ──
#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_RX_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_TX_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

#define LED_PIN 8   // встроенный светодиод ESP32-C3

// ── Глобальные объекты BLE ────────────────────────────────
BLEServer*         pServer   = nullptr;
BLECharacteristic* pTxChar   = nullptr;   // TX — отправка клиенту
bool deviceConnected          = false;
bool prevConnected             = false;
uint32_t connectTime           = 0;        // момент подключения (мс)
bool greetingSent              = false;    // отправлено ли приветствие

// ── Параметры последней команды (сохраняются после D1) ───
int  lastSteps1   = 0;
int  lastSteps2   = 0;
int  lastDuration = 200;

// ── Таймер D1 (неблокирующий) ─────────────────────────────
bool     d1Active   = false;
uint32_t d1Start    = 0;
int      d1Duration = 0;

// Вызывать в loop() — включает/выключает D1 без delay()
void d1Tick() {
  if (d1Active && (millis() - d1Start >= (uint32_t)d1Duration)) {
    digitalWrite(1, LOW);
    d1Active = false;
  }
}

// Запустить импульс D1
void d1Trigger(int duration_ms) {
  d1Duration = duration_ms;
  d1Start    = millis();
  d1Active   = true;
  digitalWrite(1, HIGH);
}

// ── Отправка строки клиенту по BLE TX ────────────────────
void bleSend(const String& msg) {
  if (deviceConnected && pTxChar) {
    pTxChar->setValue(msg.c_str());
    pTxChar->notify();
  }
}

// ── Разбор команды "$8 11 500" и применение настроек ─────
// Формат: $<steps1> <steps2> <duration_ms>
void handleCommand(const String& raw) {
  if (!raw.startsWith("$")) return;

  String body = raw.substring(1);   // убираем '$'
  body.trim();

  // Разбор трёх чисел через sscanf
  int s1 = 0, s2 = 0, dur = 200;
  int parsed = sscanf(body.c_str(), "%d %d %d", &s1, &s2, &dur);
  if (parsed < 3) {
    bleSend("ERR: need $<steps1> <steps2> <duration>");
    return;
  }

  // Ограничения диапазонов
  s1  = constrain(s1,  0, 32);
  s2  = constrain(s2,  0, 32);
  dur = constrain(dur, 200, 4000);

  // Сохраняем параметры
  lastSteps1   = s1;
  lastSteps2   = s2;
  lastDuration = dur;

  // Подтверждение клиенту
  String ack = "++ $" + String(s1) + " " + String(s2) + " " + String(dur);
  bleSend(ack);

  // Применяем позиции потенциометров
  pot_set(s1, s2);

  d1Trigger(dur);   // ← неблокирующий импульс D1
}

// ── Колбэк: события подключения/отключения ───────────────
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    deviceConnected = true;
    connectTime     = millis();
    greetingSent    = false;
    digitalWrite(LED_PIN, HIGH);   // светодиод горит постоянно
  }
  void onDisconnect(BLEServer* s) override {
    deviceConnected = false;
    greetingSent    = false;
    digitalWrite(LED_PIN, LOW);
    // Перезапуск рекламы, чтобы снова принимать подключения
    BLEDevice::startAdvertising();
  }
};

// ── Колбэк: входящие данные от клиента (RX) ──────────────
class RxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pChar) override {
    String msg = pChar->getValue().c_str();
    msg.trim();
    if (msg.length() == 0) return;

    if (msg.startsWith("$")) {
      // Это команда управления потенциометрами
      handleCommand(msg);
    } else {
      // Эхо: возвращаем сообщение с префиксом "++"
      bleSend("++" + msg);
    }
  }
};

// ── Настройка BLE-сервера ─────────────────────────────────
void setupBLE() {
  BLEDevice::init("esp32cMus");                          // имя устройства
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCallbacks());

  BLEService* pService = pServer->createService(SERVICE_UUID);

  // TX-характеристика: сервер → клиент (notify)
  pTxChar = pService->createCharacteristic(
    CHARACTERISTIC_TX_UUID,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  pTxChar->addDescriptor(new BLE2902());
// RX-характеристика: клиент → сервер (write)
BLECharacteristic* pRxChar = pService->createCharacteristic(
  CHARACTERISTIC_RX_UUID,
  BLECharacteristic::PROPERTY_WRITE |
  BLECharacteristic::PROPERTY_WRITE_NR   // write without response — быстрее
);
pRxChar->setCallbacks(new RxCallbacks());

pService->start();

// Реклама BLE
BLEAdvertising* pAdv = BLEDevice::getAdvertising();
pAdv->addServiceUUID(SERVICE_UUID);
pAdv->setScanResponse(true);
pAdv->setMinPreferred(0x06);   // помогает iOS быстрее найти устройство
BLEDevice::startAdvertising();
}

// ── setup ─────────────────────────────────────────────────
void setup() {
pinMode(LED_PIN, OUTPUT);
digitalWrite(LED_PIN, LOW);

pot_init();   // инициализация и сброс потенциометров
setupBLE();
}

// ── Переменные мигания светодиода ─────────────────────────
uint32_t ledPrev   = 0;
bool     ledState  = false;

// ── loop ──────────────────────────────────────────────────
void loop() {
uint32_t now = millis();

d1Tick();   // ← проверяем таймер D1 каждый цикл

if (deviceConnected) {
  // Светодиод горит постоянно — управляется в колбэках
  // Отправляем приветствие через 1000 мс после подключения
  if (!greetingSent && (now - connectTime >= 1000)) {
    bleSend("Connect - OK");
    greetingSent = true;
  }
} else {
  // Мигание 300 мс (HIGH 300 / LOW 300)
  if (now - ledPrev >= 300) {
    ledPrev  = now;
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState ? HIGH : LOW);
  }
}
}  
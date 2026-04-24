#include "pot_module.h"
#include "Arduino.h"

// ── Пины ────────────────────────────────────────────────
#define PIN_UD  4
#define PIN_CS1 2
#define PIN_CS2 3
#define PIN_OUT 1   // D1 — управление внешним устройством

// ── Один импульс на чип (up=true → инкремент) ───────────
static void pulse(uint8_t cs, bool up) {
  digitalWrite(PIN_UD, up ? HIGH : LOW);
  delayMicroseconds(2);
  digitalWrite(cs, LOW);
  delayMicroseconds(5);
  digitalWrite(PIN_UD, up ? LOW : HIGH);
  delayMicroseconds(5);
  digitalWrite(PIN_UD, up ? HIGH : LOW);
  delayMicroseconds(5);
  digitalWrite(cs, HIGH);
  delayMicroseconds(5);
}

// ── Сброс обоих потенциометров в 0 ──────────────────────
void pot_reset_both() {
  for (int i = 0; i < 64; i++) {
    pulse(PIN_CS1, false);
    pulse(PIN_CS2, false);
    delayMicroseconds(100);
  }
}

// ── Установка позиций — последовательно, один за другим ──
void pot_set(int steps1, int steps2) {

  // Сначала полностью сбрасываем и выставляем потенциометр 1
  for (int i = 0; i < 64; i++) {
    pulse(PIN_CS1, false);
    delayMicroseconds(100);
  }
  for (int s = 0; s < steps1; s++) {
    for (int i = 0; i < 2; i++) {
      pulse(PIN_CS1, true);
      delayMicroseconds(100);
    }
  }

  // Затем полностью сбрасываем и выставляем потенциометр 2
  for (int i = 0; i < 64; i++) {
    pulse(PIN_CS2, false);
    delayMicroseconds(100);
  }
  for (int s = 0; s < steps2; s++) {
    for (int i = 0; i < 2; i++) {
      pulse(PIN_CS2, true);
      delayMicroseconds(100);
    }
  }
}

// ── Инициализация пинов ──────────────────────────────────
void pot_init() {
  pinMode(PIN_UD,  OUTPUT); digitalWrite(PIN_UD,  HIGH);
  pinMode(PIN_CS1, OUTPUT); digitalWrite(PIN_CS1, HIGH);
  pinMode(PIN_CS2, OUTPUT); digitalWrite(PIN_CS2, HIGH);
  pinMode(PIN_OUT, OUTPUT); digitalWrite(PIN_OUT, LOW);
  delay(50);
  pot_reset_both();
}
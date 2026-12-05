#if defined(BOARD_CROWPANEL21)

#include "hardware/crowpanel21_io.h"

#include <Arduino.h>
#include <Wire.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "config.h"

namespace crowpanel {

namespace {

constexpr unsigned long kKnobDebounceMs = 30;
constexpr uint32_t kSampleMs = 2;
/** Read the knob switch every N encoder samples (I2C is slower than GPIO). */
constexpr uint8_t kSwitchEverySamples = 5;

SemaphoreHandle_t s_i2c_mutex = nullptr;
bool s_io_ready = false;
/** PCF8574 output latch; power-on default is all high. */
uint8_t s_pcf_state = 0xFF;

portMUX_TYPE s_input_mux = portMUX_INITIALIZER_UNLOCKED;
volatile bool s_knob_down = false;
volatile bool s_tap_pending = false;
volatile int s_steps = 0;
TaskHandle_t s_input_task = nullptr;

class I2cLock {
 public:
  I2cLock() {
    if (s_i2c_mutex != nullptr) {
      xSemaphoreTake(s_i2c_mutex, portMAX_DELAY);
    }
  }
  ~I2cLock() {
    if (s_i2c_mutex != nullptr) {
      xSemaphoreGive(s_i2c_mutex);
    }
  }
};

bool pcfWrite(uint8_t value) {
  Wire.beginTransmission(config::kPcf8574Addr);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool pcfRead(uint8_t* value) {
  if (Wire.requestFrom(config::kPcf8574Addr, static_cast<uint8_t>(1)) != 1) {
    return false;
  }
  *value = static_cast<uint8_t>(Wire.read());
  return true;
}

/** Same detection as the factory firmware: on each rising edge of A, B tells
 *  the direction (B != A → counter-clockwise). */
void sampleEncoder(int* prev_a, uint32_t* rotation_seq) {
  const int a = digitalRead(config::kEncoderPinA);
  if (a != *prev_a && a == HIGH) {
    const bool ccw = digitalRead(config::kEncoderPinB) != a;
    int dir = ccw ? -1 : 1;
    if (config::kEncoderReverse) {
      dir = -dir;
    }
    portENTER_CRITICAL(&s_input_mux);
    s_steps += dir;
    portEXIT_CRITICAL(&s_input_mux);
    ++(*rotation_seq);
  }
  *prev_a = a;
}

void inputTask(void*) {
  int prev_a = digitalRead(config::kEncoderPinA);
  uint32_t rotation_seq = 0;
  uint32_t rotation_seq_at_press = 0;
  bool raw_released = true;
  bool stable_released = true;
  unsigned long raw_changed_ms = millis();
  unsigned long pressed_ms = 0;
  uint8_t sample_count = 0;

  for (;;) {
    sampleEncoder(&prev_a, &rotation_seq);

    if (++sample_count >= kSwitchEverySamples) {
      sample_count = 0;
      bool level_high = true;
      if (readPcfBit(config::kPcfBitKnobSwitch, &level_high)) {
        const unsigned long now = millis();
        if (level_high != raw_released) {
          raw_released = level_high;
          raw_changed_ms = now;
        } else if (raw_released != stable_released &&
                   now - raw_changed_ms >= kKnobDebounceMs) {
          stable_released = raw_released;
          if (!stable_released) {
            pressed_ms = now;
            rotation_seq_at_press = rotation_seq;
            s_knob_down = true;
          } else {
            s_knob_down = false;
            const unsigned long held = now - pressed_ms;
            // Turning while pressed is encoder contact noise, not a click.
            if (held >= config::kBootTapMinMs &&
                held < config::kBootResetHoldMs &&
                rotation_seq == rotation_seq_at_press) {
              portENTER_CRITICAL(&s_input_mux);
              s_tap_pending = true;
              portEXIT_CRITICAL(&s_input_mux);
            }
          }
        }
      }
    }

    vTaskDelay(pdMS_TO_TICKS(kSampleMs));
  }
}

}  // namespace

void ioInit() {
  if (s_io_ready) {
    return;
  }
  s_i2c_mutex = xSemaphoreCreateMutex();
  Wire.begin(config::kI2cSda, config::kI2cScl);
  {
    const I2cLock lock;
    s_pcf_state = 0xFF;
    if (!pcfWrite(s_pcf_state)) {
      Serial.println("crowpanel: PCF8574 not responding");
    }
  }
  s_io_ready = true;
}

bool setPcfBit(uint8_t bit, bool high) {
  const I2cLock lock;
  if (high) {
    s_pcf_state |= static_cast<uint8_t>(1u << bit);
  } else {
    s_pcf_state &= static_cast<uint8_t>(~(1u << bit));
  }
  return pcfWrite(s_pcf_state);
}

bool readPcfBit(uint8_t bit, bool* high) {
  uint8_t value = 0;
  {
    const I2cLock lock;
    if (!pcfRead(&value)) {
      return false;
    }
  }
  *high = (value & (1u << bit)) != 0;
  return true;
}

void inputStart() {
  if (s_input_task != nullptr) {
    return;
  }
  ioInit();
  pinMode(config::kEncoderPinA, INPUT);
  pinMode(config::kEncoderPinB, INPUT);
  xTaskCreatePinnedToCore(inputTask, "knob", 3072, nullptr, 2, &s_input_task, 1);
}

bool knobPressed() { return s_knob_down; }

bool knobConsumeTap() {
  portENTER_CRITICAL(&s_input_mux);
  const bool tap = s_tap_pending;
  s_tap_pending = false;
  portEXIT_CRITICAL(&s_input_mux);
  return tap;
}

int knobConsumeSteps() {
  portENTER_CRITICAL(&s_input_mux);
  const int steps = s_steps;
  s_steps = 0;
  portEXIT_CRITICAL(&s_input_mux);
  return steps;
}

}  // namespace crowpanel

#endif  // BOARD_CROWPANEL21

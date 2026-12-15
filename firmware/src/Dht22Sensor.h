#pragma once

#include <Arduino.h>

class Dht22Sensor
{
public:
  static Dht22Sensor &instance()
  {
    static Dht22Sensor sensor;
    return sensor;
  }

  void begin(uint8_t pin)
  {
    pin_ = pin;
    valid_ = false;
    initialized_ = true;
    pinMode(pin_, INPUT_PULLUP);
    // Allow DHT22 ~2s power-on stabilization before first read.
    lastAttemptAt_ = millis() - (kReadIntervalMs - 2000UL);
    Serial.printf("[DHT22] configured on GPIO %u (idle=%d)\n",
                  static_cast<unsigned>(pin_), digitalRead(pin_));
  }

  void update()
  {
    if (!initialized_) {
      return;
    }
    const unsigned long now = millis();
    if (now - lastAttemptAt_ < kReadIntervalMs) {
      return;
    }
    lastAttemptAt_ = now;

    int16_t tempTenths = 0;
    int16_t humiTenths = 0;
    const char *errStage = nullptr;
    if (readOnce(tempTenths, humiTenths, errStage)) {
      const bool changed = !valid_ || tempTenths != tempTenths_ || humiTenths != humiTenths_;
      tempTenths_ = tempTenths;
      humiTenths_ = humiTenths;
      lastSuccessAt_ = now;
      valid_ = true;
      if (changed) {
        Serial.printf("[DHT22] %.1f C, %.1f%%\n", tempTenths_ / 10.0f, humiTenths_ / 10.0f);
      }
    } else {
      if (now - lastErrLogAt_ >= 10000UL) {
        lastErrLogAt_ = now;
        Serial.printf("[DHT22] read failed on GPIO %u (%s, level=%d)\n",
                      static_cast<unsigned>(pin_), errStage ? errStage : "unknown", digitalRead(pin_));
      }
      if (valid_ && now - lastSuccessAt_ >= kStaleAfterMs) {
        valid_ = false;
      }
    }
  }

  bool valid() const { return valid_; }
  uint8_t pin() const { return pin_; }
  int16_t tempTenths() const { return tempTenths_; }
  int16_t humiTenths() const { return humiTenths_; }

private:
  static constexpr unsigned long kReadIntervalMs = 5000UL;
  static constexpr unsigned long kStaleAfterMs = 30000UL;
  static constexpr uint32_t kEdgeTimeoutUs = 250U;

  uint32_t expectPulse(int level) const
  {
    const uint32_t start = static_cast<uint32_t>(micros());
    while (digitalRead(pin_) == level) {
      if (static_cast<uint32_t>(micros()) - start > kEdgeTimeoutUs) {
        return 0;
      }
    }
    const uint32_t elapsed = static_cast<uint32_t>(micros()) - start;
    return elapsed == 0 ? 1U : elapsed;
  }

  bool readOnce(int16_t &outTempTenths, int16_t &outHumiTenths, const char *&errStage) const
  {
    uint8_t data[5] = {0, 0, 0, 0, 0};

    // Ensure idle high before start pulse.
    pinMode(pin_, INPUT_PULLUP);
    delayMicroseconds(250);

    // Start signal: pull low >= 1.2ms so DHT22 wakes cleanly.
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    delayMicroseconds(1500);

    bool ok = true;
    errStage = nullptr;
    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    portENTER_CRITICAL(&mux);

    // Release bus to pull-up HIGH and wait for sensor to pull LOW (20-40us).
    pinMode(pin_, INPUT_PULLUP);
    delayMicroseconds(4);

    if (expectPulse(HIGH) == 0) {
      ok = false;
      errStage = "no_response_high";
    } else if (expectPulse(LOW) == 0) {
      ok = false;
      errStage = "ack_low_timeout";
    } else if (expectPulse(HIGH) == 0) {
      ok = false;
      errStage = "ack_high_timeout";
    }

    // Read 40 bits: ~50us LOW followed by ~26-28us HIGH (0) or ~70us HIGH (1).
    for (int i = 0; ok && i < 40; ++i) {
      const uint32_t lowUs = expectPulse(LOW);
      const uint32_t highUs = expectPulse(HIGH);
      if (lowUs == 0 || highUs == 0) {
        ok = false;
        errStage = "bit_timeout";
        break;
      }
      data[i / 8] <<= 1;
      if (highUs > lowUs) {
        data[i / 8] |= 1;
      }
    }

    portEXIT_CRITICAL(&mux);

    if (!ok) {
      return false;
    }

    const uint8_t checksum = static_cast<uint8_t>((data[0] + data[1] + data[2] + data[3]) & 0xFF);
    if (checksum != data[4]) {
      errStage = "checksum";
      return false;
    }

    const uint16_t rawHumi = (static_cast<uint16_t>(data[0]) << 8) | data[1];
    const uint16_t rawTemp = (static_cast<uint16_t>(data[2] & 0x7F) << 8) | data[3];
    if (rawHumi <= 1000 && rawTemp <= 850) {
      // Standard DHT22 / AM2302 0.1-unit encoding
      outHumiTenths = static_cast<int16_t>(rawHumi);
      outTempTenths = (data[2] & 0x80) ? -static_cast<int16_t>(rawTemp) : static_cast<int16_t>(rawTemp);
      return true;
    }

    // Fallback for DHT11 integer encoding if attached
    if (data[0] <= 100 && data[2] <= 80) {
      outHumiTenths = static_cast<int16_t>(data[0]) * 10 + static_cast<int16_t>(data[1] % 10);
      outTempTenths = static_cast<int16_t>(data[2]) * 10 + static_cast<int16_t>(data[3] % 10);
      return true;
    }

    errStage = "range";
    return false;
  }

  uint8_t pin_ = 21;
  bool initialized_ = false;
  bool valid_ = false;
  int16_t tempTenths_ = 0;
  int16_t humiTenths_ = 0;
  unsigned long lastAttemptAt_ = 0;
  unsigned long lastSuccessAt_ = 0;
  unsigned long lastErrLogAt_ = 0;
};

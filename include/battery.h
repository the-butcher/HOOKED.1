#pragma once

#include <Arduino.h>
#include <Wire.h>

/**
 * minimal reader for the MAX17048 battery gauge built into the board
 */
const uint8_t BATTERY_ADDRESS = 0x36;
const uint8_t BATTERY_REG_VOLTAGE = 0x02;  // 78.125 uV per bit
const uint8_t BATTERY_REG_PERCENT = 0x04;  // 1/256 % per bit
const uint8_t BATTERY_REG____RATE = 0x16;  // signed, 0.208 % per hour per bit
const float BATTERY_CHARGING_RATE = 1.0;   // % per hour, above this it counts as charging

struct battery_t {
    bool isValid;
    float voltage;
    float percent;
    float rate;  // % per hour, positive while charging

    uint8_t shownPercent() const { return constrain(lroundf(percent), 0L, 100L); }
    bool isCharging() const { return rate > BATTERY_CHARGING_RATE; }
};

inline bool readBatteryRegister(uint8_t reg, uint16_t& value) {
    Wire.beginTransmission(BATTERY_ADDRESS);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(BATTERY_ADDRESS, (uint8_t)2) != 2) {
        return false;
    }
    value = Wire.read() << 8;
    value |= Wire.read();
    return true;
}

inline battery_t readBattery() {
    uint16_t voltage, percent, rate;
    if (!readBatteryRegister(BATTERY_REG_VOLTAGE, voltage) || !readBatteryRegister(BATTERY_REG_PERCENT, percent) || !readBatteryRegister(BATTERY_REG____RATE, rate)) {
        return { false, 0, 0, 0 };
    }
    return { true, voltage * 78.125f / 1000000, percent / 256.0f, (int16_t)rate * 0.208f };
}

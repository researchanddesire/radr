#ifndef BATTERY_H
#define BATTERY_H

#include <Arduino.h>

#include <Adafruit_MAX1704X.h>

#include "batteryWatch.h"

extern Adafruit_MAX17048 batteryService;

bool initBattery();

// Reads the gauge, and says what the person has to be told now. Call it every
// BatteryWatch::kLookEveryMs, always from the same task. Everything below
// returns what it read last.
BatteryNotice updateBatteryStatus(bool onComputer);

// False while the gauge does not answer: the percentage reads 0 then.
bool isBatteryKnown();
uint8_t getBatteryPercent();
float getBatteryVoltage();
// It is about to give out (BatteryWatch::empty).
bool isBatteryEmpty();

extern float lastChargeRate;  // in volts per second

bool isCharging();

#endif  // BATTERY_H

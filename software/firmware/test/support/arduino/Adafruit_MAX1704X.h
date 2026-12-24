#pragma once

#include "fakeSensorBus.h"

class Adafruit_MAX17048 {
  public:
    bool begin() { return fake_sensor_bus::read(1) > 0; }
    float cellPercent() { return fake_sensor_bus::read(1); }
    float cellVoltage() { return fake_sensor_bus::read(1); }
};

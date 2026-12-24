#pragma once

#include "fakeSensorBus.h"

#define IMU_SUCCESS 0

class LSM6DS3 {
  public:
    explicit LSM6DS3(int) {}
    int begin() { return IMU_SUCCESS; }
    float readFloatAccelX() { return fake_sensor_bus::read(2); }
    float readFloatAccelY() { return fake_sensor_bus::read(2); }
    float readFloatAccelZ() { return fake_sensor_bus::read(2); }
    float readFloatGyroX() { return fake_sensor_bus::read(2); }
    float readFloatGyroY() { return fake_sensor_bus::read(2); }
    float readFloatGyroZ() { return fake_sensor_bus::read(2); }
    float readTempC() { return fake_sensor_bus::read(2); }
};

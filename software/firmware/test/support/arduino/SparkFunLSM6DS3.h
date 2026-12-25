#pragma once

#include "fakeSensorBus.h"

#define IMU_SUCCESS 0
#define LSM6DS3_ACC_GYRO_CTRL1_XL 0x10
#define LSM6DS3_ACC_GYRO_CTRL2_G 0x11

class LSM6DS3 {
  public:
    explicit LSM6DS3(int) {}
    int begin() {
        accelerometer = gyroscope = 0x40;
        return IMU_SUCCESS;
    }
    int writeRegister(int address, int value) {
        fake_sensor_bus::read(2);
        (address == LSM6DS3_ACC_GYRO_CTRL1_XL ? accelerometer : gyroscope) =
            value;
        return IMU_SUCCESS;
    }
    float readFloatAccelX() { return fake_sensor_bus::read(2); }
    float readFloatAccelY() { return fake_sensor_bus::read(2); }
    float readFloatAccelZ() { return fake_sensor_bus::read(2); }
    float readFloatGyroX() { return fake_sensor_bus::read(2); }
    float readFloatGyroY() { return fake_sensor_bus::read(2); }
    float readFloatGyroZ() { return fake_sensor_bus::read(2); }
    float readTempC() { return fake_sensor_bus::read(2); }

    // Their control registers: how often they measure, or 0.
    int accelerometer = 0;
    int gyroscope = 0;
};

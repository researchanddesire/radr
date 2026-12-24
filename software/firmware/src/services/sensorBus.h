#ifndef SENSOR_BUS_H
#define SENSOR_BUS_H

#include <mutex>

// The battery gauge and the motion sensor share one I2C bus, and two tasks
// read them: the battery icon and Bluetooth. Wire locks one message at a time,
// but gives its lock back before the sensor library fetches the bytes of the
// answer. A reading by the other task in between replaced them, and one number
// was wrong once. So a reading holds this from its first message to its last
// byte. Nothing else uses the bus once the remote has started.
inline std::mutex &sensorBus() {
    static std::mutex bus;
    return bus;
}

#endif  // SENSOR_BUS_H

#pragma once

#include <atomic>
#include <chrono>
#include <thread>

// The I2C bus as the two sensors of the remote see it: Wire gives its lock back
// once the answer has arrived, and the library fetches the bytes afterwards. An
// answer that comes in between replaces the one that waits there.
namespace fake_sensor_bus {

inline std::atomic<int> answer{0};    // whose bytes wait in Wire
inline std::atomic<int> wrong{0};     // readings that fetched other bytes
inline std::atomic<int> readings{0};  // all readings

inline float read(int sensor) {
    answer = sensor;
    std::this_thread::sleep_for(std::chrono::microseconds(20));
    if (answer != sensor) ++wrong;
    ++readings;
    return 50.0f;
}

}  // namespace fake_sensor_bus

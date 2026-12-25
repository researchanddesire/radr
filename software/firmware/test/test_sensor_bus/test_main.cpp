#include <unity.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

inline unsigned long millis() { return 1000; }

// The charger's pin (battery.cpp).
constexpr int LOW = 0, HIGH = 1, INPUT_PULLUP = 5;
inline void pinMode(int, int) {}
inline int digitalRead(int) { return HIGH; }

// The two files that read a sensor, as the firmware has them, over a bus that
// mixes up the answers of two readings at once (support/arduino).
#include "services/battery.cpp"
#include "services/imu.cpp"

void setUp() {}
void tearDown() {}

// The battery's task and Bluetooth's, side by side as in the firmware.
// Without the lock around each reading this finds wrong bytes within the first
// few readings.
void test_two_tasks_never_read_each_others_bytes() {
    TEST_ASSERT_TRUE(initIMUService());
    std::atomic<bool> stop{false};
    std::thread battery([&] {
        initBattery();
        while (!stop) updateBatteryStatus();
    });
    std::thread bluetooth([&] {
        while (!stop) updateIMUReadings();
    });
    while (fake_sensor_bus::readings < 2000) std::this_thread::yield();
    stop = true;
    battery.join();
    bluetooth.join();
    TEST_ASSERT_EQUAL(0, fake_sensor_bus::wrong.load());
}

// Another file that talked to a sensor or to Wire would go past the lock.
void test_nothing_else_reads_a_sensor() {
    namespace fs = std::filesystem;
    fs::path src = "src";
    if (!fs::exists(src / "services" / "imu.cpp"))
        src = fs::path(__FILE__).parent_path() / ".." / ".." / "src";
    int files = 0;
    for (const auto &entry : fs::recursive_directory_iterator(src)) {
        const std::string extension = entry.path().extension().string();
        if (extension != ".cpp" && extension != ".h" && extension != ".hpp")
            continue;
        ++files;
        const std::string name = entry.path().filename().string();
        std::ifstream file(entry.path());
        const std::string text{std::istreambuf_iterator<char>(file),
                               std::istreambuf_iterator<char>()};
        const auto uses = [&](const char *word) {
            return text.find(word) != std::string::npos;
        };
        // memory.cpp starts the bus before any task reads a sensor.
        TEST_ASSERT_TRUE_MESSAGE(!uses("Wire.") || name == "memory.cpp",
                                 name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(
            !uses("batteryService.") || name == "battery.cpp", name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(!uses("imuInstance.") || name == "imu.cpp",
                                 name.c_str());
    }
    TEST_ASSERT_TRUE(files > 100);
}

// Before the sleep (services/sleepStart.cpp).
void test_the_motion_sensor_can_be_switched_off() {
    TEST_ASSERT_TRUE(initIMUService());
    stopIMU();
    TEST_ASSERT_EQUAL(0, imuInstance.accelerometer);
    TEST_ASSERT_EQUAL(0, imuInstance.gyroscope);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_two_tasks_never_read_each_others_bytes);
    RUN_TEST(test_nothing_else_reads_a_sensor);
    RUN_TEST(test_the_motion_sensor_can_be_switched_off);
    return UNITY_END();
}

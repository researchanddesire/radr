#include <unity.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

inline unsigned long millis() { return 1000; }

// The two files that read a sensor, as the firmware has them, over a bus that
// mixes up the answers of two readings at once (support/arduino).
#include "services/battery.cpp"
#include "services/imu.cpp"

void setUp() {}
void tearDown() {}

// The battery icon and Bluetooth on their own tasks. Without the lock around
// each reading this finds wrong bytes within the first few readings.
void test_two_tasks_never_read_each_others_bytes() {
    TEST_ASSERT_TRUE(initIMUService());
    std::atomic<bool> stop{false};
    std::vector<std::thread> tasks;
    for (int i = 0; i < 2; ++i) {
        tasks.emplace_back([&] {
            while (!stop) updateBatteryStatus();
        });
        tasks.emplace_back([&] {
            while (!stop) updateIMUReadings();
        });
    }
    tasks.emplace_back([&] {
        while (!stop) initBattery();
    });
    while (fake_sensor_bus::readings < 2000) std::this_thread::yield();
    stop = true;
    for (std::thread &task : tasks) task.join();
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

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_two_tasks_never_read_each_others_bytes);
    RUN_TEST(test_nothing_else_reads_a_sensor);
    return UNITY_END();
}

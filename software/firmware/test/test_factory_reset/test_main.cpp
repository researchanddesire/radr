#include <unity.h>

#include <string>
#include <vector>

#include "tasks/factoryResetSteps.h"

// What Settings > Factory Reset leaves on a remote, whatever goes wrong on the
// way (tasks/factoryResetSteps.h, researchanddesire/rad-app#3132).

namespace {

using factory_reset::Result;

// A remote that somebody has used. Its settings hold everything that the real
// settings partition does, in one text.
struct Remote {
    std::string settings = "proof wifi keys name";
    std::string coreDump = "wifi";
    bool bluetooth = true, wifi = true;

    // The step that does not work, or during which the battery runs out.
    std::string breaksAt;
    bool batteryRunsOut = false;
    std::vector<std::string> steps;

    struct PowerLost {};

    bool step(const std::string &name) {
        steps.push_back(name);
        if (name != breaksAt) return true;
        if (batteryRunsOut) throw PowerLost();
        return false;
    }
    bool endBluetooth() {
        if (!step("bluetooth")) return false;
        bluetooth = false;
        return true;
    }
    bool endWifi() {
        if (!step("wifi")) return false;
        wifi = false;
        return true;
    }
    std::string firmwareProof() {
        return settings.find("proof") != std::string::npos ? "proof" : "";
    }
    void keepFirmwareProof(const std::string &proof) { settings += proof; }
    bool eraseCoreDump() {
        if (!step("core dump")) return false;
        coreDump.clear();
        return true;
    }
    bool eraseSettings() {
        if (!step("settings")) return false;
        settings.clear();
        // A radio that still runs writes back what it knows.
        if (bluetooth) settings += " keys";
        if (wifi) settings += " wifi";
        return true;
    }

    bool knowsItsOwner() const {
        for (const char *trace : {"wifi", "keys", "name"}) {
            if (settings.find(trace) != std::string::npos) return true;
        }
        return !coreDump.empty();
    }
};

const char *const kSteps[] = {"bluetooth", "wifi", "core dump", "settings"};

}  // namespace

void setUp() {}
void tearDown() {}

void test_only_the_proof_of_the_firmware_is_left() {
    Remote remote;
    TEST_ASSERT_TRUE(factory_reset::run(remote) == Result::Erased);
    TEST_ASSERT_FALSE(remote.knowsItsOwner());
    TEST_ASSERT_EQUAL_STRING("proof", remote.settings.c_str());
    TEST_ASSERT_EQUAL(4, remote.steps.size());
}

void test_it_says_so_when_a_step_does_not_work() {
    for (const char *step : kSteps) {
        Remote remote;
        remote.breaksAt = step;
        TEST_ASSERT_TRUE_MESSAGE(factory_reset::run(remote) == Result::Failed,
                                 step);
        // Nothing after it is tried: a radio may still run.
        TEST_ASSERT_EQUAL_STRING(step, remote.steps.back().c_str());
    }
}

void test_a_remote_that_lost_power_does_not_look_erased() {
    for (const char *step : kSteps) {
        Remote remote;
        remote.breaksAt = step;
        remote.batteryRunsOut = true;
        try {
            factory_reset::run(remote);
        } catch (const Remote::PowerLost &) {
        }
        TEST_ASSERT_TRUE_MESSAGE(
            remote.settings.find("wifi") != std::string::npos, step);
    }
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_only_the_proof_of_the_firmware_is_left);
    RUN_TEST(test_it_says_so_when_a_step_does_not_work);
    RUN_TEST(test_a_remote_that_lost_power_does_not_look_erased);
    return UNITY_END();
}

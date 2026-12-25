#include <unity.h>

#include "suites.h"

// The DG-LAB Coyote 3.0 (devices/dglab): how strong it plays, what goes over
// Bluetooth, and that it stops.

void setUp() {}
void tearDown() {}

int main(int, char **) {
    UNITY_BEGIN();
    safetySuite();
    protocolSuite();
    waveformSuite();
    linkSuite();
    playerSuite();
    standInSuite();
    return UNITY_END();
}

#pragma once

// The firmware is built here as a development build that plays a Coyote. Every
// file of this test starts with this one, so that all of them see the same
// classes.
#define RADR_COYOTE
#define VERSIONDEV

// First: once Arduino.h is there, ArduinoJson wants more of it.
#include <ArduinoJson.h>

#include <Arduino.h>

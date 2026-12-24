#ifndef BUTTPLUGIO_UTILS_HPP
#define BUTTPLUGIO_UTILS_HPP

#pragma once

#include <Arduino.h>

#include <ArduinoJson.h>
#include <LittleFS.h>

/// @brief Allocator for the large Buttplug registry and protocol documents.
///
/// ArduinoJson builds a document from many small allocations, which the
/// default allocator takes from internal RAM. A parsed protocol file needs
/// tens of kilobytes, more than RADR has left once Wi-Fi and BLE are running,
/// so these documents live in PSRAM (falling back to internal RAM without it).
ArduinoJson::Allocator* buttplugJsonAllocator();

/// @brief Reads and parses a JSON file from LittleFS
/// @param filename The filename to read
/// @param doc The JsonDocument to populate. Create it with
///            buttplugJsonAllocator() for registry and protocol files.
/// @param wanted The parts of the file to keep (ArduinoJson's filter)
/// @return true if successful, false otherwise
bool readJsonFile(const char* filename, JsonDocument& doc,
                  const JsonDocument& wanted);

#endif  // BUTTPLUGIO_UTILS_HPP

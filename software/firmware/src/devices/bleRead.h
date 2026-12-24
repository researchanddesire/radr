#pragma once

#include <NimBLEDevice.h>

#include <string>

// Reads the whole value of a characteristic; empty when that failed. Not for
// the BLE task: it waits for the answer.
//
// Use this and not readValue() for a characteristic whose notifications the
// remote takes. readValue() also stores the value in the characteristic, on the
// task that reads, while the BLE task stores each notification there. Nothing
// keeps the two apart, so one can free the memory that the other writes to.
std::string readRemoteValue(const NimBLERemoteCharacteristic &from);

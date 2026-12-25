#pragma once

#include <ArduinoJson.h>
#include <unity.h>

#include <fstream>
#include <string>

// The protocol file about Lovense toys that the remote ships. The tests run
// from the project directory; the path next to this file is the fallback.
namespace lovense_file {

inline const JsonDocument &shipped() {
    static JsonDocument doc;
    if (!doc.isNull()) return doc;
    const std::string relative = "data/protocols/lovense.json";
    std::ifstream file(relative);
    if (!file.good()) {
        std::string here = __FILE__;
        here = here.substr(0, here.find_last_of("/\\"));
        file.open(here + "/../../" + relative);
    }
    TEST_ASSERT_TRUE(deserializeJson(doc, file) == DeserializationError::Ok);
    return doc;
}

}  // namespace lovense_file

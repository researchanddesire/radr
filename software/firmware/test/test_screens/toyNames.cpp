// Apart from the other files here, because the display library defines ARDUINO:
// ArduinoJson would look for all of Arduino then.
#include "toyNames.h"

#include "devices/lovense/protocolFile.h"
#include "lovenseFile.h"

std::vector<std::string> toyNames() {
    const JsonDocument &file = lovense_file::shipped();
    std::vector<std::string> names;
    for (JsonVariantConst model : file["configurations"].as<JsonArrayConst>()) {
        names.push_back(
            lovense::modelName(file, model["identifier"][0] | ""));
    }
    return names;
}

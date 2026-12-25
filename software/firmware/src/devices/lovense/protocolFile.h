#ifndef LOVENSE_PROTOCOL_FILE_H
#define LOVENSE_PROTOCOL_FILE_H

#include <ArduinoJson.h>

#include <cstring>
#include <string>

// What Buttplug's file about the Lovense toys (data/protocols/lovense.json)
// says about one of them. Pure, covered natively by test/test_toy_control
// against the shipped file.
namespace lovense {

// The two characteristics of a toy: it takes commands on `tx` and answers on
// `rx`. Both are empty for a service that is not a toy's.
struct Channel {
    std::string tx;
    std::string rx;
};

// Every model has a service number of its own, and they follow one rule:
// 5a300001-0023-4bd4-bbd5-a6920e4c5653 takes commands on 5a300002-... and
// answers on 5a300003-... A model newer than the file is driven by the rule.
inline Channel channelByRule(const char *service) {
    constexpr std::size_t kLength = 36;
    constexpr std::size_t kLastDigit = 7;  // of the first group
    constexpr std::size_t kFamilyStart = 13;
    if (std::strlen(service) != kLength || service[kLastDigit] != '1' ||
        std::strcmp(service + kFamilyStart, "-4bd4-bbd5-a6920e4c5653") != 0) {
        return {};
    }
    Channel channel{service, service};
    channel.tx[kLastDigit] = '2';
    channel.rx[kLastDigit] = '3';
    return channel;
}

// `service` in full and in lower case, as the file writes it.
inline Channel channelOf(JsonVariantConst file, const char *service) {
    const JsonVariantConst listed =
        file["communication"][0]["btle"]["services"][service];
    if (listed["tx"].is<const char *>() && listed["rx"].is<const char *>()) {
        return {listed["tx"].as<const char *>(),
                listed["rx"].as<const char *>()};
    }
    return channelByRule(service);
}

// "Lovense Lush" for the device type a toy answered (lovenseReply.h), "" for
// one the file does not know. Remarks in the file, "(Firmware update needed)",
// are left out.
inline std::string modelName(JsonVariantConst file, const char *type) {
    for (JsonVariantConst model : file["configurations"].as<JsonArrayConst>()) {
        for (JsonVariantConst known : model["identifier"].as<JsonArrayConst>()) {
            if (known != type) continue;
            const std::string name = model["name"] | "";
            return name.substr(0, name.find(" ("));
        }
    }
    return "";
}

// The parts of the file that the two functions above read. The rest of it is
// not kept in memory.
inline void keepServices(JsonDocument &filter) {
    filter["communication"][0]["btle"]["services"] = true;
}
inline void keepModels(JsonDocument &filter) {
    filter["configurations"][0]["identifier"] = true;
    filter["configurations"][0]["name"] = true;
}

}  // namespace lovense

#endif  // LOVENSE_PROTOCOL_FILE_H

// Apart from the other files here, because the display library defines ARDUINO:
// ArduinoJson would look for all of Arduino then.
#include "settingTexts.h"

#include "ossm_rad_ble_logic.h"

using namespace ossm_rad_ble;

std::vector<SettingText> settingTexts() {
    std::vector<SettingText> texts;
    for (int index = 0; index < kFieldCount; ++index) {
        const float least = fromEncoder(index, kFields[index].encoderMin);
        const float most = fromEncoder(index, kFields[index].encoderMax);
        texts.push_back({kFields[index].label, formatValue(index, least),
                         formatValue(index, most),
                         formatChange(index, most, most)});
    }
    return texts;
}

std::vector<std::string> settingProblems() {
    std::vector<std::string> problems;
    for (const GeometryError error :
         {GeometryError::NotPositive, GeometryError::NotWholeNumber,
          GeometryError::StepsPerMmTooLow, GeometryError::StepRateTooHigh,
          GeometryError::StrokeTooShort, GeometryError::WouldOverflow}) {
        problems.push_back(geometryErrorMessage(error));
    }
    return problems;
}

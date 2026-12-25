#ifndef VERSION_ROW_H
#define VERSION_ROW_H

#include <cstring>
#include <string>

#include "structs/Menus.h"

// The last row of Settings: the firmware's version, and under it, while the
// row is selected, the board and the kind of build. Support asks customers
// and testers for them (researchanddesire/rad-app#3701). The row opens
// nothing. Without hardware, so test_screens can draw it.
namespace version_row {

// `track` and `build` are the build's FIRMWARE_TRACK and FIRMWARE_BUILD_SHA.
inline std::string buildName(const char *track, const char *build) {
    constexpr size_t kShortBuild = 8;
    // Not built by a workflow: somebody's own build, whatever the track.
    if (std::strcmp(build, "unknown") == 0) return "local build";
    // Every release has a number of its own, and stays the same build while it
    // moves from the testers to all customers.
    if (std::strcmp(track, "main") == 0) return "release build";
    // The others carry the number of a release that they are not.
    return std::string(track) + " build " +
           std::string(build).substr(0, kShortBuild);
}

inline MenuItem make(const char *version, const char *model, const char *track,
                     const char *build) {
    return {.id = MenuItemE::VERSION_INFO,
            .name = std::string("Version ") + version,
            .description =
                std::string("Board ") + model + ", " + buildName(track, build)};
}

}  // namespace version_row

#endif  // VERSION_ROW_H

#include <cctype>
#include <cstring>

#include "constants/Colors.h"
#include "constants/Strings.h"
#include "pages/TextPages.h"
#include "screens.h"
#include "services/setupPortalPolicy.h"
#include "ui/textPage.h"

// Every text page, drawn as the remote draws it.

namespace {

std::string pageName(int index) {
    std::string name = "text-" + std::to_string(index / 10) +
                       std::to_string(index % 10) + "-";
    for (const char *c = textPages[index]->title; *c != '\0'; ++c) {
        name += std::isalnum(static_cast<unsigned char>(*c))
                    ? static_cast<char>(std::tolower(*c))
                    : '-';
    }
    return name;
}

}  // namespace

void test_every_text_page_fits_the_screen() {
    for (int index = 0; index < textPageCount; ++index) {
        Screen screen;
        ui::textPage(screen, *textPages[index], "");
        screen.save(pageName(index).c_str());
        assertClean(screen, pageName(index));
    }
}

// While an OSSM homes, the middle button of every page stops it. The page says
// so as long as it does, and then what it said before.
void test_stop_comes_and_goes_with_a_homing() {
    for (int index = 0; index < textPageCount; ++index) {
        const TextPage &page = *textPages[index];
        const std::string name = pageName(index);
        Screen homing;
        ui::textPage(homing, page, "", true);
        assertClean(homing, name + "-homing");
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", homing.smallText().c_str(),
                                         name.c_str());

        Screen screen;
        ui::textPage(screen, page, "");
        Screen quiet;
        ui::textPage(quiet, page, "");
        const auto looksLike = [&](Screen &other) {
            for (int y = 0; y < Display::HEIGHT; ++y) {
                for (int x = 0; x < Display::WIDTH; ++x) {
                    if (screen.getPixel(x, y) != other.getPixel(x, y))
                        return false;
                }
            }
            return true;
        };
        ui::textPageButtons(screen, page, true);
        TEST_ASSERT_TRUE_MESSAGE(looksLike(homing), name.c_str());
        // Nothing stops a stop.
        if (strcmp(page.middleButtonText, STOP_STRING) != 0) {
            TEST_ASSERT_EQUAL_MESSAGE(&page == &stoppingPage, looksLike(quiet),
                                      name.c_str());
        }
        ui::textPageButtons(screen, page, false);
        TEST_ASSERT_TRUE_MESSAGE(looksLike(quiet), name.c_str());
    }
}

// rad-app#3540: "Share Wi-Fi" fell back to the built-in font, a third of the
// height of "Back" beside it.
void test_no_button_label_falls_back_to_the_small_font() {
    for (int index = 0; index < textPageCount; ++index) {
        Screen screen;
        ui::textPage(screen, *textPages[index], "");
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", screen.smallText().c_str(),
                                         pageName(index).c_str());
    }
}

// The longest text ends above the buttons, which start at row 210.
void test_text_ends_above_the_buttons() {
    for (int index = 0; index < textPageCount; ++index) {
        Screen screen;
        TextPage page = *textPages[index];
        page.leftButtonText = page.middleButtonText = page.rightButtonText = "";
        ui::textPage(screen, page, "");
        const Screen::Rows rows =
            screen.textRows(0, 0, Display::WIDTH, Display::HEIGHT);
        TEST_ASSERT_LESS_THAN_MESSAGE(208, rows.bottom,
                                      pageName(index).c_str());
    }
}

// rad-app#3543: a failed update says what happened, what to do and that the
// remote is about to restart, with one Restart button.
void test_update_failed_says_what_to_do_next() {
    for (int index = 1; index <= static_cast<int>(kLastUpdateFailure);
         ++index) {
        const char *text = updateFailureText(static_cast<UpdateFailure>(index));
        const std::string name = "update-failed-" + std::to_string(index);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(text, "ry again"), name.c_str());
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(text, "restarts in 10 seconds"),
                                     name.c_str());
        Screen screen;
        ui::textPage(screen, updateFailedPage, text);
        screen.save(name.c_str());
        assertClean(screen, name);
    }
    TEST_ASSERT_EQUAL_STRING("", updateFailedPage.leftButtonText);
    TEST_ASSERT_EQUAL_STRING("Restart", updateFailedPage.rightButtonText);
}

// The Wi-Fi setup pages put the network's password and QR code in when they
// open. The widest letters a password can have still fit beside the code.
void test_wifi_setup_pages_fit_beside_the_code() {
    const struct {
        const char *name;
        const char *title;
        const char *lead;
    } pages[] = {{"wifi-setup", WIFI_SETTINGS_TITLE, WIFI_SETTINGS_DESCRIPTION},
                 {"update-wifi", UPDATE_NAME, UPDATE_WIFI_DESCRIPTION}};
    for (const auto &setup : pages) {
        const std::string password(setupPortal::PASSWORD_LENGTH, 'w');
        char code[96];
        TEST_ASSERT_TRUE(
            setupPortal::wifiQrValue(code, sizeof(code), password.c_str()));
        const std::string text = setup.lead + password;
        const TextPage page = {
            .title = setup.title,
            .description = text.c_str(),
            .qrValue = code,
            .leftButtonText = GO_BACK,
        };
        Screen screen;
        ui::textPage(screen, page, "");
        screen.save(setup.name);
        assertClean(screen, setup.name);
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(password), setup.name);
    }
}

// rad-app#3878: a network that the remote could not join. The page says why, in
// the place of the password and beside the same code.
void test_a_network_that_was_not_joined_says_why() {
    const struct {
        const char *name;
        WifiJoin::Outcome outcome;
        const char *word;
    } failures[] = {
        {"wifi-wrong-password", WifiJoin::Outcome::WrongPassword, "password"},
        {"wifi-not-found", WifiJoin::Outcome::NotFound, "router"},
        {"wifi-not-joined", WifiJoin::Outcome::NotJoined, "password"},
    };
    char code[96];
    TEST_ASSERT_TRUE(setupPortal::wifiQrValue(code, sizeof(code),
                                              "abcdefghjk"));
    for (const auto &failure : failures) {
        const TextPage page = {
            .title = wifiJoinTitle(failure.outcome),
            .description = wifiJoinText(failure.outcome),
            .qrValue = code,
            .leftButtonText = GO_BACK,
        };
        TEST_ASSERT_NOT_EQUAL_MESSAGE('\0', page.title[0], failure.name);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(page.description, failure.word),
                                     failure.name);
        Screen screen;
        ui::textPage(screen, page, "");
        screen.save(failure.name);
        assertClean(screen, failure.name);
    }
    for (const auto outcome :
         {WifiJoin::Outcome::None, WifiJoin::Outcome::Joined}) {
        TEST_ASSERT_EQUAL_STRING("", wifiJoinTitle(outcome));
        TEST_ASSERT_EQUAL_STRING("", wifiJoinText(outcome));
    }
}

void test_the_joining_page_names_the_network() {
    // A name has up to 32 letters, and any of them can be missing in the
    // screen's fonts: then the page goes without the name.
    const std::string widest(32, 'W');
    const struct {
        const char *name;
        std::string network;
        const char *text;
    } networks[] = {
        {"wifi-joining", "Home Network 2.4",
         "Joining Home Network 2.4. This can take half a minute."},
        {"wifi-joining-widest", widest, nullptr},
        {"wifi-joining-unnamed", "Caf\xC3\xA9", "This can take half a minute."},
        {"wifi-joining-control", "a\nb", "This can take half a minute."},
        {"wifi-joining-gone", "", "This can take half a minute."},
    };
    for (const auto &network : networks) {
        const WifiJoiningText joining =
            wifiJoiningText(network.network.c_str());
        if (network.text != nullptr) {
            TEST_ASSERT_EQUAL_STRING(network.text, joining.text);
        } else {
            TEST_ASSERT_NOT_NULL(strstr(joining.text, widest.c_str()));
            TEST_ASSERT_NOT_NULL(strstr(joining.text, "half a minute."));
        }
        Screen screen;
        ui::textPage(screen, wifiJoiningPage, joining.text);
        screen.save(network.name);
        assertClean(screen, network.name);
    }
}

// rad-app#3539: a press on Share Wi-Fi says what became of it, and the page
// offers to go on with the pairing or the update check.
void test_share_wifi_says_what_happened() {
    for (int index = 0; index <= static_cast<int>(kLastWifiShare); ++index) {
        const WifiShare result = static_cast<WifiShare>(index);
        const TextPage &page = result == WifiShare::Sent ? ossmWifiSentPage
                                                         : ossmWifiNotSentPage;
        const std::string name = "wifi-share-" + std::to_string(index);
        TEST_ASSERT_NOT_EQUAL_MESSAGE('\0', wifiShareText(result)[0],
                                      name.c_str());
        Screen screen;
        ui::textPage(screen, page, wifiShareText(result));
        screen.save(name.c_str());
        assertClean(screen, name);
        TEST_ASSERT_EQUAL_STRING("Try Again", page.rightButtonText);
    }
}

// A page that cannot say "stopped" is red, so that it is not taken for the one
// that can (rad-app#2897).
void test_a_device_that_may_still_move_turns_the_page_red() {
    int alarms = 0;
    for (int index = 0; index < textPageCount; ++index) {
        const TextPage &page = *textPages[index];
        Screen screen;
        ui::textPage(screen, page, "");
        int red = 0;
        for (int y = 40; y < 75; ++y) {
            for (int x = 0; x < Display::WIDTH; ++x) {
                red += screen.getPixel(x, y) == Colors::red;
            }
        }
        TEST_ASSERT_EQUAL_MESSAGE(page.alarm, red > 100, page.title);
        const uint16_t button = screen.getPixel(Display::WIDTH / 2 - 40,
                                                Display::HEIGHT - 4);
        TEST_ASSERT_EQUAL_MESSAGE(page.alarm && page.middleButtonText[0] != '\0',
                                  button == Colors::stopFill, page.title);
        alarms += page.alarm;
    }
    TEST_ASSERT_EQUAL(5, alarms);
}

// The code that a phone or computer asks for, with the widest digits.
void test_the_code_for_a_phone_is_large() {
    for (const char *code : {"123 456", "000 000", "111 111", "888 888"}) {
        Screen screen;
        ui::textPage(screen, blePairingCodePage, "");
        const Screen::Rows text =
            screen.textRows(0, 0, Display::WIDTH, 120);
        ui::textPageCode(screen, code);
        const std::string name =
            std::string("text-phone-code-") + code[0] + code[4];
        screen.save(name.c_str());
        assertClean(screen, name);
        TEST_ASSERT_TRUE_MESSAGE(screen.wrote(code), code);
        const Screen::Rows digits =
            screen.textRows(0, text.bottom + 2, Display::WIDTH, 208);
        TEST_ASSERT_GREATER_OR_EQUAL_MESSAGE(30, digits.bottom - digits.top,
                                             code);
    }
}

// A text found out while the page shows takes the place of the description,
// without a trace of it.
void test_a_status_replaces_the_text_before_it() {
    Screen screen;
    ui::textPage(screen, ossmLinkPairPage, "");
    ui::textPageStatus(screen, "One line.");
    Screen fresh;
    ui::textPage(fresh, ossmLinkPairPage, "One line.");
    for (int y = 0; y < Display::HEIGHT; ++y) {
        for (int x = 0; x < Display::WIDTH; ++x) {
            TEST_ASSERT_EQUAL_HEX16(fresh.getPixel(x, y),
                                    screen.getPixel(x, y));
        }
    }
}

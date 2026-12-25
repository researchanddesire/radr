#include <unity.h>

#include <cstdint>
#include <cstring>
#include <string>

#include <qrcode.h>

#include "pages/qrCapacity.h"
#include "pages/qrLayout.h"
#include "services/setupPortalPolicy.h"

using qr_capacity::byteCapacity;
using qr_capacity::DRAWN_ECC;
using qr_capacity::LARGEST_VERSION;
using qr_capacity::fits;
using qr_capacity::versionFor;

void setUp() {}
void tearDown() {}

namespace {

std::string text(std::size_t length, char fill = 'a') {
    return std::string(length, fill);
}

// The pairing page's QR URL: RAD_SERVER + "?ossm=" + code.
std::string pairingUrl(const char *server, const std::string &code) {
    return std::string(server) + "?ossm=" + code;
}

// Encodes into a buffer filled with a marker. `guardIntact` is false when
// anything past the symbol changed, or, for refused text, anything at all
// (a refusal leaves the caller's buffer as it was).
int8_t encode(const std::string &value, uint8_t version, uint8_t ecc,
              bool &guardIntact) {
    constexpr std::size_t kGuard = 512;
    static uint8_t buffer[4096 + kGuard];
    const std::size_t symbolBytes =
        version >= 1 && version <= 40 ? qrcode_getBufferSize(version) : 0;
    std::memset(buffer, 0xA5, sizeof(buffer));
    QRCode qrcode;
    const int8_t result =
        qrcode_initText(&qrcode, buffer, version, ecc, value.c_str());
    const std::size_t from = result == 0 ? symbolBytes : 0;
    guardIntact = true;
    for (std::size_t i = from; i < symbolBytes + kGuard; ++i) {
        if (buffer[i] != 0xA5) guardIntact = false;
    }
    return result;
}

}  // namespace

void test_byte_capacity_matches_the_specification() {
    // Bytes per symbol at levels low, medium, quartile and high.
    const std::size_t expected[10][4] = {
        {17, 14, 11, 7},     {32, 26, 20, 14},    {53, 42, 32, 24},
        {78, 62, 46, 34},    {106, 84, 60, 44},   {134, 106, 74, 58},
        {154, 122, 86, 64},  {192, 152, 108, 84}, {230, 180, 130, 98},
        {271, 213, 151, 119},
    };
    for (uint8_t version = 1; version <= 10; ++version) {
        for (uint8_t ecc = 0; ecc < 4; ++ecc) {
            TEST_ASSERT_EQUAL_UINT32(expected[version - 1][ecc],
                                     byteCapacity(version, ecc));
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0, byteCapacity(0, 0));
    TEST_ASSERT_EQUAL_UINT32(0, byteCapacity(11, 0));
    TEST_ASSERT_EQUAL_UINT32(0, byteCapacity(7, 4));
}

void test_the_largest_symbol_holds_122_bytes() {
    // ui::qrCode draws up to version 7 at the library's level 1, medium.
    TEST_ASSERT_EQUAL(7, LARGEST_VERSION);
    TEST_ASSERT_EQUAL(ECC_MEDIUM, DRAWN_ECC);
    TEST_ASSERT_EQUAL_UINT32(122, byteCapacity(LARGEST_VERSION, DRAWN_ECC));
    TEST_ASSERT_TRUE(fits(0, LARGEST_VERSION, DRAWN_ECC));
    TEST_ASSERT_TRUE(fits(122, LARGEST_VERSION, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(123, LARGEST_VERSION, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(600, LARGEST_VERSION, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(1, 0, DRAWN_ECC));
    TEST_ASSERT_FALSE(fits(1, LARGEST_VERSION, 4));
}

// The fewer modules, the larger they are on the page.
void test_the_smallest_symbol_that_holds_the_text_is_drawn() {
    TEST_ASSERT_EQUAL(1, versionFor(0, DRAWN_ECC));
    TEST_ASSERT_EQUAL(1, versionFor(14, DRAWN_ECC));
    TEST_ASSERT_EQUAL(2, versionFor(15, DRAWN_ECC));
    TEST_ASSERT_EQUAL(3, versionFor(42, DRAWN_ECC));
    TEST_ASSERT_EQUAL(4, versionFor(43, DRAWN_ECC));
    TEST_ASSERT_EQUAL(7, versionFor(122, DRAWN_ECC));
    TEST_ASSERT_EQUAL(0, versionFor(123, DRAWN_ECC));
    // The link of the pairing page, with the six characters a code has.
    const std::string link =
        pairingUrl("https://dashboard.researchanddesire.com", "A3F9XC");
    TEST_ASSERT_EQUAL(3, versionFor(link.size(), ECC_LOW));
}

void test_the_remotes_qr_texts_fit() {
    // The help page link, the setup network and the pairing link with the
    // longest code an OSSM may report, on every server.
    TEST_ASSERT_TRUE(fits(std::strlen("HTTPS://DOCS.RESEARCHANDDESIRE.COM/OSSM"),
                          LARGEST_VERSION, DRAWN_ECC));
    char wifi[64];
    TEST_ASSERT_TRUE(setupPortal::wifiQrValue(wifi, sizeof(wifi), "abcdefghjk"));
    TEST_ASSERT_TRUE(fits(std::strlen(wifi), LARGEST_VERSION, DRAWN_ECC));
    const std::string longestCode(12, 'X');
    for (const char *server :
         {"https://dashboard.researchanddesire.com",
          "https://staging.researchanddesire.com", "http://localhost:3000"}) {
        const std::string url = pairingUrl(server, longestCode);
        TEST_ASSERT_TRUE_MESSAGE(fits(url.size(), LARGEST_VERSION, DRAWN_ECC),
                                 url.c_str());
    }
}

void test_library_encodes_text_that_fits() {
    bool guardIntact = false;
    for (uint8_t ecc = 0; ecc < 4; ++ecc) {
        const std::size_t capacity = byteCapacity(LARGEST_VERSION, ecc);
        for (std::size_t length = 0; length <= capacity; ++length) {
            TEST_ASSERT_EQUAL(0, encode(text(length), LARGEST_VERSION, ecc, guardIntact));
            TEST_ASSERT_TRUE(guardIntact);
        }
    }
    // Digits and capitals pack tighter than bytes.
    TEST_ASSERT_EQUAL(0, encode(text(200, '7'), LARGEST_VERSION, ECC_MEDIUM, guardIntact));
    TEST_ASSERT_EQUAL(0, encode(text(150, 'A'), LARGEST_VERSION, ECC_MEDIUM, guardIntact));
}

void test_library_refuses_text_that_does_not_fit() {
    bool guardIntact = false;
    for (uint8_t ecc = 0; ecc < 4; ++ecc) {
        const std::size_t capacity = byteCapacity(LARGEST_VERSION, ecc);
        for (const std::size_t length :
             {capacity + 1, capacity + 2, std::size_t(155), std::size_t(195),
              std::size_t(300), std::size_t(512), std::size_t(2000)}) {
            if (length <= capacity) continue;
            TEST_ASSERT_EQUAL(-1, encode(text(length), LARGEST_VERSION, ecc, guardIntact));
            TEST_ASSERT_TRUE(guardIntact);
        }
    }
    // The pairing link with a code of a few hundred characters.
    const std::string url =
        pairingUrl("https://dashboard.researchanddesire.com", text(400, 'A'));
    TEST_ASSERT_EQUAL(-1, encode(url, LARGEST_VERSION, ECC_MEDIUM, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(-1, encode(text(500, '7'), LARGEST_VERSION, ECC_MEDIUM, guardIntact));
    TEST_ASSERT_EQUAL(-1, encode(text(300, 'A'), LARGEST_VERSION, ECC_MEDIUM, guardIntact));
}

void test_library_refuses_unknown_versions_and_levels() {
    bool guardIntact = false;
    TEST_ASSERT_EQUAL(-1, encode("A", 0, ECC_LOW, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(-1, encode("A", 41, ECC_LOW, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(-1, encode("A", 3, 4, guardIntact));
    TEST_ASSERT_TRUE(guardIntact);
    TEST_ASSERT_EQUAL(0, encode("A", 1, ECC_HIGH, guardIntact));
    TEST_ASSERT_EQUAL(0, encode("A", 40, ECC_LOW, guardIntact));
}

void test_library_draws_finder_patterns() {
    static uint8_t buffer[512];
    QRCode qrcode;
    const std::string url =
        pairingUrl("https://dashboard.researchanddesire.com", "A3F9XC");
    TEST_ASSERT_EQUAL(0, qrcode_initText(&qrcode, buffer, LARGEST_VERSION,
                                         DRAWN_ECC, url.c_str()));
    TEST_ASSERT_EQUAL(45, qrcode.size);
    // Top-left finder: dark ring, light ring, dark centre.
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 0, 0));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 6, 6));
    TEST_ASSERT_FALSE(qrcode_getModule(&qrcode, 1, 1));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 3, 3));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 44, 0));
    TEST_ASSERT_TRUE(qrcode_getModule(&qrcode, 0, 44));
}

// --- Layout: dark modules on a light square with a 4-module quiet zone ---

namespace {

constexpr int16_t kScreenWidth = 320;
constexpr int16_t kScreenHeight = 240;
constexpr uint16_t kPageBlack = 0x0000;
constexpr uint16_t kLight = 0xFFFF;
constexpr uint16_t kDark = 0x0001;  // told apart from the untouched page

// A box beside the text of a page (ui/textPage.cpp): the square's right edge
// 12 px in from the screen's, its top 12 px above the first text baseline
// (descY), its bottom 6 px above the buttons at y 210.
qr_layout::Placement pagePlacement(int16_t descY, int16_t modules = 45) {
    const int16_t right = kScreenWidth - 12;
    const int16_t top = descY - 12;
    const int16_t maxHeight = (kScreenHeight - 30) - 6 - top;
    return qr_layout::place(modules, right, top, right, maxHeight);
}

struct Screen {
    uint16_t px[kScreenHeight][kScreenWidth];
    int fills = 0;
    bool outOfBounds = false;

    Screen() {
        for (auto &row : px)
            for (auto &p : row) p = kPageBlack;
    }

    void fill(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
        ++fills;
        for (int16_t j = y; j < y + h; ++j) {
            for (int16_t i = x; i < x + w; ++i) {
                if (i < 0 || j < 0 || i >= kScreenWidth || j >= kScreenHeight) {
                    outOfBounds = true;
                    continue;
                }
                px[j][i] = color;
            }
        }
    }
};

// Draws `value` as ui::qrCode does its largest symbol, into `screen`.
qr_layout::Placement drawCode(Screen &screen, QRCode &qrcode,
                              uint8_t *buffer, const std::string &value,
                              int16_t descY) {
    TEST_ASSERT_EQUAL(0, qrcode_initText(&qrcode, buffer, LARGEST_VERSION,
                                         DRAWN_ECC, value.c_str()));
    const qr_layout::Placement p = pagePlacement(descY, qrcode.size);
    qr_layout::draw(
        p, qrcode.size,
        [&qrcode](int16_t x, int16_t y) {
            return qrcode_getModule(&qrcode, x, y);
        },
        [&screen](int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
            screen.fill(x, y, w, h, c);
        },
        kLight, kDark);
    return p;
}

}  // namespace

void test_layout_leaves_a_quiet_zone_of_four_modules() {
    TEST_ASSERT_EQUAL(4, qr_layout::QUIET_ZONE_MODULES);
    TEST_ASSERT_EQUAL(53, qr_layout::fieldModules(45));
    // A 106 px box holds version 7 at 2 px per module: 45 + 2 * 4 modules.
    const qr_layout::Placement p = qr_layout::place(45, 308, 96, 308, 106);
    TEST_ASSERT_EQUAL(2, p.scale);
    TEST_ASSERT_EQUAL(106, p.fieldSize);
    TEST_ASSERT_EQUAL(202, p.fieldX);
    TEST_ASSERT_EQUAL(96, p.fieldY);
    TEST_ASSERT_EQUAL(210, p.symbolX);
    TEST_ASSERT_EQUAL(104, p.symbolY);
    // One pixel less and it drops to 1 px per module rather than spill over.
    TEST_ASSERT_EQUAL(1, qr_layout::place(45, 308, 96, 308, 105).scale);
    TEST_ASSERT_EQUAL(1, qr_layout::place(45, 308, 96, 105, 300).scale);
    TEST_ASSERT_EQUAL(3, qr_layout::place(45, 308, 0, 308, 159).scale);
}

// The pairing page's box: 5 px per module, with a quiet zone of three.
void test_a_page_can_ask_for_another_quiet_zone() {
    TEST_ASSERT_EQUAL(35, qr_layout::fieldModules(29, 3));
    const qr_layout::Placement p = qr_layout::place(29, 316, 33, 316, 175, 3);
    TEST_ASSERT_EQUAL(5, p.scale);
    TEST_ASSERT_EQUAL(175, p.fieldSize);
    TEST_ASSERT_EQUAL(15, p.symbolX - p.fieldX);
    TEST_ASSERT_EQUAL(4, qr_layout::place(29, 316, 33, 316, 175).scale);
}

void test_layout_never_drops_below_one_pixel_per_module() {
    TEST_ASSERT_EQUAL(1, qr_layout::scaleFor(45, 10, 10));
    TEST_ASSERT_EQUAL(1, qr_layout::scaleFor(45, 0, 200));
    TEST_ASSERT_EQUAL(1, qr_layout::scaleFor(45, 200, -5));
}

void test_pages_draw_the_largest_symbol_inside_the_screen() {
    // Titles with and without descenders put the first text baseline
    // between about y 100 and 106 (WiFi Settings: 106, measured on the
    // remote's framebuffer); a few pixels either way still fit.
    for (int16_t descY = 96; descY <= 110; ++descY) {
        const qr_layout::Placement p = pagePlacement(descY);
        TEST_ASSERT_EQUAL(2, p.scale);
        TEST_ASSERT_TRUE(p.fieldX >= 0);
        TEST_ASSERT_EQUAL(kScreenWidth - 12, p.fieldX + p.fieldSize);
        TEST_ASSERT_TRUE(p.fieldY > 30 + 18);  // below the status bar and title gap
        TEST_ASSERT_TRUE(p.fieldY + p.fieldSize <= kScreenHeight - 30);
    }
}

void test_drawn_code_is_dark_on_light_with_a_quiet_zone() {
    static uint8_t buffer[512];
    static Screen screen;
    QRCode qrcode;
    const qr_layout::Placement p = drawCode(
        screen, qrcode, buffer, "WIFI:T:WPA;S:RADR Setup;P:abcdefghjk;;", 106);
    TEST_ASSERT_FALSE(screen.outOfBounds);
    const int16_t symbolEnd = p.symbolX + qrcode.size * p.scale;
    const int16_t symbolBottom = p.symbolY + qrcode.size * p.scale;
    for (int16_t y = 0; y < kScreenHeight; ++y) {
        for (int16_t x = 0; x < kScreenWidth; ++x) {
            const uint16_t got = screen.px[y][x];
            const bool inField = x >= p.fieldX && x < p.fieldX + p.fieldSize &&
                                 y >= p.fieldY && y < p.fieldY + p.fieldSize;
            const bool inSymbol = x >= p.symbolX && x < symbolEnd &&
                                  y >= p.symbolY && y < symbolBottom;
            if (!inField) {
                TEST_ASSERT_EQUAL_HEX16(kPageBlack, got);  // page untouched
            } else if (!inSymbol) {
                TEST_ASSERT_EQUAL_HEX16(kLight, got);  // quiet zone
            } else {
                const bool dark = qrcode_getModule(
                    &qrcode, (x - p.symbolX) / p.scale, (y - p.symbolY) / p.scale);
                TEST_ASSERT_EQUAL_HEX16(dark ? kDark : kLight, got);
            }
        }
    }
    // Quiet zone of at least 4 modules on every side of the symbol.
    TEST_ASSERT_TRUE(p.symbolX - p.fieldX >= 4 * p.scale);
    TEST_ASSERT_TRUE(p.fieldX + p.fieldSize - symbolEnd >= 4 * p.scale);
    TEST_ASSERT_TRUE(p.symbolY - p.fieldY >= 4 * p.scale);
    TEST_ASSERT_TRUE(p.fieldY + p.fieldSize - symbolBottom >= 4 * p.scale);
    // Finder pattern corner reads dark, its inner ring light.
    TEST_ASSERT_EQUAL_HEX16(kDark, screen.px[p.symbolY][p.symbolX]);
    TEST_ASSERT_EQUAL_HEX16(kLight,
                            screen.px[p.symbolY + p.scale][p.symbolX + p.scale]);
    // Dark modules go out as runs: far fewer calls than modules.
    TEST_ASSERT_TRUE(screen.fills < qrcode.size * qrcode.size / 2);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_byte_capacity_matches_the_specification);
    RUN_TEST(test_the_largest_symbol_holds_122_bytes);
    RUN_TEST(test_the_smallest_symbol_that_holds_the_text_is_drawn);
    RUN_TEST(test_the_remotes_qr_texts_fit);
    RUN_TEST(test_library_encodes_text_that_fits);
    RUN_TEST(test_library_refuses_text_that_does_not_fit);
    RUN_TEST(test_library_refuses_unknown_versions_and_levels);
    RUN_TEST(test_library_draws_finder_patterns);
    RUN_TEST(test_layout_leaves_a_quiet_zone_of_four_modules);
    RUN_TEST(test_a_page_can_ask_for_another_quiet_zone);
    RUN_TEST(test_layout_never_drops_below_one_pixel_per_module);
    RUN_TEST(test_pages_draw_the_largest_symbol_inside_the_screen);
    RUN_TEST(test_drawn_code_is_dark_on_light_with_a_quiet_zone);
    return UNITY_END();
}

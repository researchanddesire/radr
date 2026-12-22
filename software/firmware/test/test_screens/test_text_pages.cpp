#include <cctype>

#include "pages/TextPages.h"
#include "screens.h"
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

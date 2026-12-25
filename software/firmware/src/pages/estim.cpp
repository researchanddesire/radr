#ifdef RADR_COYOTE

#include "estim.h"

#include <constants/Colors.h>
#include <pins.h>
#include <services/display.h>
#include <services/encoder.h>
#include <services/lastInteraction.h>
#include <services/leds.h>
#include <state/remote.h>

#include <algorithm>

#include "devices/dglab/coyoteDevice.hpp"
#include "devices/dglab/coyoteLook.h"
#include "displayUtils.h"
#include "heldButtons.h"
#include "ui/estimPage.h"
#include "utils/psramTask.h"
#include "utils/stopDrawTask.h"

using namespace sml;

namespace {

TaskHandle_t pageTask = nullptr;
volatile bool exitRequested = false;

constexpr TickType_t kPass = pdMS_TO_TICKS(16);
constexpr TickType_t kDisplayPatience = pdMS_TO_TICKS(50);
constexpr uint32_t kSaveHoldMs = 3000;

// The strongest maximum the remote offers. DG-LAB's scale goes to 200, but
// nobody has tried the remote with a real Coyote yet (rad-app#2462).
constexpr int kHighestMaximum = 100;

void setKnobs(const estim::Levels &values, const estim::Levels &most) {
    // One step at least: a knob without any would divide by zero.
    leftEncoder.setBoundaries(0, std::max(most[estim::A], 1));
    rightEncoder.setBoundaries(0, std::max(most[estim::B], 1));
    leftEncoder.setAcceleration(0);
    rightEncoder.setAcceleration(0);
    leftEncoder.setEncoderValue(values[estim::A]);
    rightEncoder.setEncoderValue(values[estim::B]);
}

estim::Levels readKnobs() {
    return {static_cast<int>(leftEncoder.readEncoder()),
            static_cast<int>(rightEncoder.readEncoder())};
}

// A knob that does nothing stays dark.
void lightKnobs(bool left, bool right) {
    setLeftEncoderLed(left ? Colors::speed : Colors::black);
    setRightEncoderLed(right ? Colors::speed : Colors::black);
}

// A shoulder button that goes down. One that is still held from the page
// before is not pressed here.
class Shoulder {
  public:
    explicit Shoulder(int pin) : pin(pin), before(digitalRead(pin)) {}
    bool held() const { return before == LOW; }
    bool pressed() {
        const int now = digitalRead(pin);
        const bool down = now == LOW && before == HIGH;
        before = now;
        return down;
    }

  private:
    const int pin;
    int before;
};

// Paints `look` when it is not on the page yet. True when the panel shows it.
template <typename Page, typename Look>
bool show(Page &page, const Look &look, bool &first) {
    if (!page.shows(look)) {
        // The first picture waits as long as it takes, or the page would stay
        // empty until something changes.
        const TickType_t patience = first ? portMAX_DELAY : kDisplayPatience;
        if (xSemaphoreTake(displayMutex, patience) != pdTRUE) return false;
        page.paint(tft, look);
        xSemaphoreGive(displayMutex);
        if (first) tft.endPage();
        first = false;
        return false;  // on its way: the next pass looks again
    }
    return tft.waitShown(0);
}

void leave() {
    lightKnobs(false, false);
    pageTask = nullptr;
    exitPsramTask();
}

void playPage(void *parameter) {
    CoyoteDevice *const coyote = static_cast<CoyoteDevice *>(parameter);
    clearPage();
    ui::EstimPage page;
    bool first = true;
    Shoulder left(pins::BTN_L_SHOULDER);
    Shoulder right(pins::BTN_R_SHOULDER);
    estim::Levels asked{0, 0};
    bool played = false;
    uint32_t run = 0;  // the knobs were put to 0 for this one
    setKnobs(asked, coyote->status().limits);
    lightKnobs(false, false);

    TickType_t lastPass = xTaskGetTickCount();
    while (stateMachine->is("estim_control"_s) && !exitRequested) {
        coyote->knobsAlive();
        const coyote::Status status = coyote->status();

        const estim::Levels turned = readKnobs();
        if (status.playing() != played || status.run != run) {
            // Start and stop both put the knobs back to 0, also when both came
            // since the last pass.
            played = status.playing();
            run = status.run;
            asked = {0, 0};
            setKnobs(asked, status.limits);
            lightKnobs(played && status.limits[estim::A] > 0,
                       played && status.limits[estim::B] > 0);
        } else if (turned != asked) {
            setNotIdle("estim_knob");
            if (!played) {
                setKnobs(asked, status.limits);
            } else {
                for (const estim::Channel channel : estim::kBoth) {
                    if (turned[channel] != asked[channel] &&
                        coyote->request(channel, turned[channel], run))
                        asked[channel] = turned[channel];
                }
            }
        }
        if (left.pressed()) coyote->nextWaveform(estim::A);
        if (right.pressed()) coyote->nextWaveform(estim::B);

        ui::EstimLook look =
            coyote::look(coyote->status(), coyote->waveformNames());
        look.pressed = heldButtons();
        look.leftShoulder = left.held();
        look.rightShoulder = right.held();
        if (show(page, look, first)) coyote->screenAlive(tft.lastPassMs());

        vTaskDelayUntil(&lastPass, kPass);
    }
    leave();
}

void maximumsPage(void *parameter) {
    CoyoteDevice *const coyote = static_cast<CoyoteDevice *>(parameter);
    clearPage();
    ui::EstimMaximumsPage page;
    bool first = true;
    estim::Levels most = coyote->status().limits;
    setKnobs(most, {kHighestMaximum, kHighestMaximum});
    lightKnobs(true, true);
    coyote->forgetSaving();
    // Held from the page before is not a press here.
    bool armed = false;
    uint32_t heldSince = 0;

    TickType_t lastPass = xTaskGetTickCount();
    while (stateMachine->is("estim_limits"_s) && !exitRequested) {
        const estim::Levels turned = readKnobs();
        if (turned != most) {
            setNotIdle("estim_knob");
            most = turned;
            coyote->forgetSaving();
            armed = false;  // a value changed under the thumb starts again
        }

        coyote::Saving saving = coyote->saving();
        if (digitalRead(pins::BTN_UNDER_C) == HIGH) {
            armed = true;
            heldSince = millis();
        } else if (armed) {
            saving = coyote::Saving::Holding;
            if (millis() - heldSince >= kSaveHoldMs) {
                armed = false;
                coyote->keepLimits(most);
            }
        }

        ui::EstimMaximumsLook look = coyote::maximumsLook(most, saving);
        look.pressed = heldButtons();
        show(page, look, first);

        vTaskDelayUntil(&lastPass, kPass);
    }
    leave();
}

void openPage(TaskFunction_t task, const char *name, CoyoteDevice *coyote) {
    stopEstimPage();
    exitRequested = false;
    createPsramTask(task, name, 16 * configMINIMAL_STACK_SIZE, coyote, 5,
                    &pageTask, 1);
}

}  // namespace

void startEstimPage(CoyoteDevice *coyote) {
    openPage(playPage, "estimPage", coyote);
}

void startEstimMaximumsPage(CoyoteDevice *coyote) {
    openPage(maximumsPage, "estimMaximums", coyote);
}

void stopEstimPage() {
    if (pageTask == nullptr) return;
    stopDrawTask(pageTask, exitRequested, 300, "estimPage");
    exitRequested = false;
}

#endif  // RADR_COYOTE

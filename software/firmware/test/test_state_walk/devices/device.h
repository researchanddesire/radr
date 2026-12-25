#pragma once

// Stands in for src/devices/device.h: one class for an OSSM and for a toy, with
// what the actions and guards use of a Device. Each function does what the one
// of the same name does in ossm_device.hpp or vibratorDevice.hpp, without
// Bluetooth: what it sends goes to a model of the machine. Change it here when
// it changes there.

#include <cstddef>
#include <string>

#include "NimBLEDevice.h"
#include "devices/machine.h"
#include "devices/researchAndDesire/ossm/ossm_wait.h"
#include "devices/stopResult.h"
#include "pages/TextPages.h"
#include "pages/mainMenuView.h"

class Device;
extern Device *device;

class Device {
  public:
    bool isConnected = false;
    bool isPaused = false;

    // The patterns; a toy has none.
    struct Patterns {
        std::size_t size() const { return machine.toy ? 0 : 1; }
    } menu, settingsMenu;

    // The link. The walk ends an attempt to connect.
    bool connecting = false;
    bool contactLost = false;
    bool pairing = false;

    static void destroy(Device *device);
    bool reconnect();
    bool reconnectToPair();
    bool isReconnecting() const { return reconnecting_; }
    bool lostContact() const { return contactLost; }
    bool reconnects() const { return toy(); }
    void endConnecting(bool connected);

    // What it does.
    void onConnect();
    void onPause();
    void onResume() { isPaused = false; }
    void halt();
    void onMenuOpen();
    void onStreamingStop();
    StopResult confirmStop();
    void onRestart();
    void onPairing() { wanted_ = Mode::None; }
    void onUpdate() { wanted_ = Mode::None; }
    void enterStrokeEngineMode();
    void enterWarmUpMode() { enterStrokeEngineMode(); }
    void enterSimplePenetrationMode();
    void enterStreamingMode() { requestMode(Mode::Streaming); }
    void onLeftEncoderChange(int value);
    void drawDeviceMenu();
    void onDeviceMenuItemSelected(int) {}
    WifiShare shareWiFi();

    // Why it does not play what the remote asked for, and the page that says so:
    // WaitWatch (devices/waitReason.h) as a plain value and without its time. A
    // look comes when the reason has lasted long enough.
    struct Waits {
        WaitReason settled = WaitReason::None;
        WaitReason said = WaitReason::None;
        bool look(WaitReason reason) {
            settled = reason;
            return said == WaitReason::None ? opensWaitPage(reason)
                                            : due() != said;
        }
        bool opens(WaitReason reason) const {
            return settled == reason && opensWaitPage(reason);
        }
        WaitReason due() const { return nextWait(said, settled); }
        void say(WaitReason reason) { said = reason; }
        WaitReason saying() const { return said; }
        void close() { *this = Waits(); }
    } waits;
    WaitReason waitReason();
    void onWaits();
    bool homesFirst(WaitReason reason);
    void playAgain();

    // What the remote believes about it.
    bool toy() const { return machine.toy; }
    main_menu::Features menuFeatures() const {
        return {.ossm = !toy(), .warmUp = !toy(), .machineSetup = !toy()};
    }
    bool isStill() const;
    bool isAtRest() const;
    // Somebody plays a mode there that the remote did not ask for.
    bool othersPlay(const Machine &there) const {
        return there.state == Machine::State::Plays && there.mode != wanted_;
    }
    bool isHoming() const { return homing_; }
    static bool currentHomes() {
        return device != nullptr && device->isConnected && device->isHoming();
    }
    bool isInMode() const { return toy() || wanted_ != Mode::None; }
    bool isStreaming() const { return streaming_; }
    bool isInSimplePenetrationMode() const {
        return playedMode_ == Mode::SimplePenetration;
    }
    bool hasSpeedKnob() const { return !isStreaming(); }
    bool hasForceLimit() const { return false; }
    bool hasMachineSettings() const { return !toy(); }
    bool canShareWiFi() const { return machine.linkUp && machine.paired; }

    // The mode follower: it reads what the OSSM does, and asks for the wanted
    // mode again when a homing has ended.
    void follow();

    // Everything above in a few characters, to tell situations apart.
    std::string key() const;

  private:
    using Action = ossm_mode_follow::ConnectAction;
    using Homed = ossm_mode_follow::Homed;
    Homed askHomed();
    Action unlessItHomes(Action action);
    void followAfter(Action action, Mode mode);
    void requestMode(Mode mode);
    void want(Mode mode);
    void startHoming();

    bool reconnecting_ = false;
    bool streaming_ = false;
    bool following_ = false;  // the mode follower runs
    bool homing_ = false;     // or it is about to
    bool unhomed_ = false;    // it said so, or the last stop left it so
    bool offered_ = false;    // the page has a button that says Start Homing
    bool played_ = false;     // the mode, since the remote asked for it
    bool speedUp_ = false;  // the remote's copy of the speed is above 0
    Mode playedMode_ = Mode::StrokeEngine;
    Mode wanted_ = Mode::None;
};

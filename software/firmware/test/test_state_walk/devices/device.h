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

    // What the remote believes about it.
    bool toy() const { return machine.toy; }
    main_menu::Features menuFeatures() const {
        return {.ossm = !toy(), .warmUp = !toy(), .machineSetup = !toy()};
    }
    bool isStill() const;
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
    void requestMode(Mode mode);
    void want(Mode mode);
    void startHoming();

    bool reconnecting_ = false;
    bool streaming_ = false;
    bool homing_ = false;   // or it is about to
    bool unhomed_ = false;  // the last stop left it so
    bool speedUp_ = false;  // the remote's copy of the speed is above 0
    Mode playedMode_ = Mode::StrokeEngine;
    Mode wanted_ = Mode::None;
};

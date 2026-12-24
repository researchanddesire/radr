#include "devices/device.h"

#include "services/leftEncoderMonitor.h"

void fireStateMachineMiddleButtonEvent();

Machine machine;

namespace {

    Message messageFor(Mode mode) {
        switch (mode) {
            case Mode::SimplePenetration:
                return Message::SimplePenetration;
            case Mode::Streaming:
                return Message::Streaming;
            default:
                return Message::StrokeEngine;
        }
    }

}  // namespace

// ---- The link --------------------------------------------------------------

void Device::destroy(Device *device) {
    if (device->toy() && device->isConnected) device->halt();
    machine.loseLink();
}

bool Device::reconnect() {
    isConnected = false;
    contactLost = false;
    reconnecting_ = true;
    connecting = true;
    return true;
}

bool Device::reconnectToPair() {
    pairing = true;
    connecting = true;
    return true;
}

void Device::endConnecting(bool connected) {
    if (connected) onConnect();
    connecting = false;
    reconnecting_ = false;
    pairing = false;
}

// ---- What it does ----------------------------------------------------------

void Device::onConnect() {
    isPaused = false;
    if (toy()) {
        halt();
        isConnected = true;
        return;
    }
    streaming_ = false;
    speedUp_ = machine.turning;  // one that plays keeps its speed
    if (machine.state == Machine::State::Menu)
        machine.send(messageFor(playedMode_));
    want(playedMode_);
    isConnected = true;
}

void Device::halt() {
    speedUp_ = false;
    machine.send(Message::SpeedZero);
}

void Device::onPause() {
    isPaused = true;
    halt();
}

void Device::onMenuOpen() {
    if (toy()) return halt();
    wanted_ = Mode::None;
    if (!machine.homes()) machine.send(Message::Menu);
}

void Device::onStreamingStop() {
    wanted_ = Mode::None;
    halt();
    machine.send(Message::Menu);
}

// Speed 0 is out. An OSSM is asked what it does and gets the stop that this
// calls for (ossm_stop.h), so the answer is what it does. A toy has stopped when
// it says that it heard so (lovense/answers.h).
StopResult Device::confirmStop() {
    wanted_ = Mode::None;
    if (!machine.linkUp) return StopResult::Lost;
    if (toy()) {
        return machine.inReach ? StopResult::Stopped : StopResult::NoAnswer;
    }
    // One that streams is moved by another app, so speed 0 is not enough.
    if (!machine.inReach || machine.moves() ||
        machine.mode == Mode::Streaming) {
        machine.send(Message::Menu);
    }
    if (!machine.inReach) return StopResult::NoAnswer;
    if (machine.moves()) machine.send(Message::EmergencyStop);
    homing_ = machine.homes();
    if (machine.moves()) return StopResult::Moves;
    unhomed_ = !machine.homed;
    return unhomed_ ? StopResult::Unhomed : StopResult::Stopped;
}

void Device::onRestart() {
    wanted_ = Mode::None;
    machine.send(Message::Restart);
}

void Device::enterStrokeEngineMode() {
    playedMode_ = Mode::StrokeEngine;
    requestMode(playedMode_);
}

void Device::enterSimplePenetrationMode() {
    playedMode_ = Mode::SimplePenetration;
    requestMode(playedMode_);
}

void Device::requestMode(Mode mode) {
    stopLeftEncoderMonitoring();
    if (wanted_ != Mode::None && wanted_ != mode) halt();
    streaming_ = mode == Mode::Streaming;
    // One that does not answer counts as where the remote put it last.
    const bool answers = machine.linkUp && machine.inReach;
    if (!answers && wanted_ == mode) return;
    const bool plays = answers ? machine.state == Machine::State::Plays
                               : wanted_ != Mode::None;
    const bool there = answers && plays && machine.mode == mode;
    // The mode it plays is left first, because it takes another only in its
    // menu. One that is there already keeps its speed.
    if (plays && !there) {
        halt();
        machine.send(Message::Menu);
    }
    speedUp_ = there && machine.turning;
    isPaused = isPaused && there && !speedUp_;
    if (!there && !(answers && machine.homes())) {
        machine.send(messageFor(mode));
    }
    want(mode);
}

void Device::want(Mode mode) {
    wanted_ = mode;
    if (unhomed_) startHoming();
    follow();
}

// An OSSM that homes resets its settings, and a pause that came before the
// remote knew of the homing becomes a stop (OSSM::sendDue).
void Device::startHoming() {
    if (homing_) return;
    homing_ = true;
    speedUp_ = false;
    if (isPaused) fireStateMachineMiddleButtonEvent();
    isPaused = false;
}

void Device::follow() {
    if (toy() || !machine.linkUp || !machine.inReach) return;
    if (homing_ && machine.state == Machine::State::Menu &&
        wanted_ != Mode::None) {
        machine.send(messageFor(wanted_));
    }
    if (machine.homes()) startHoming();
    if (machine.state != Machine::State::Menu) unhomed_ = false;
    homing_ = machine.homes();
}

void Device::onLeftEncoderChange(int value) {
    if (isHoming()) return;  // the knob is held until it is over
    speedUp_ = value > 0;
    machine.send(speedUp_ ? Message::SpeedUp : Message::SpeedZero);
    if (isPaused && speedUp_) onResume();
}

bool Device::isStill() const {
    return !streaming_ && !homing_ && (isPaused || !speedUp_);
}

std::string Device::key() const {
    std::string key;
    for (const bool flag :
         {isConnected, isPaused, connecting, contactLost, pairing,
          reconnecting_, streaming_, homing_, unhomed_, speedUp_}) {
        key += flag ? '1' : '0';
    }
    key += static_cast<char>('0' + static_cast<int>(playedMode_));
    key += static_cast<char>('0' + static_cast<int>(wanted_));
    return key;
}

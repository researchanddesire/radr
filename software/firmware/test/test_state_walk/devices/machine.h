#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The OSSM or the toy at the other end of the link: what it really does,
// whatever the remote believes. The rules of the OSSM are those of its firmware
// (src/ossm/state/machine.h and services/communication/nimble.cpp in the OSSM
// repository).

enum class Mode : uint8_t { None, StrokeEngine, SimplePenetration, Streaming };

// What the remote sends.
enum class Message : uint8_t {
    SpeedZero,  // a toy: strength 0
    SpeedUp,
    Menu,
    StrokeEngine,
    SimplePenetration,
    Streaming,
    EmergencyStop,
    Restart,
};

struct Machine {
    // A toy has no states: it only turns or not.
    enum class State : uint8_t { Menu, Homes, Plays };

    bool toy = false;
    // An app holds its control lease, so it refuses the emergency stop
    // (rad-app#3641).
    bool refusesStop = false;
    // An OSSM in RAD BLE Paired mode answers only a remote that has paired with
    // it by code. Afterwards it is like any other, but takes the remote's
    // Wi-Fi: `paired` is set for as long as that counts.
    bool wantsCode = false;
    bool paired = false;

    State state = State::Menu;
    bool homed = false;
    Mode mode = Mode::None;  // while it plays
    // Somebody started this homing at the OSSM's own knob.
    bool homesByHand = false;
    bool turning = false;    // at a speed, or a strength, above 0

    bool linkUp = false;
    // Out of reach, the link counts as up until the supervision timeout. What
    // is sent meanwhile arrives when the machine is back in reach, or never.
    bool inReach = true;
    std::vector<Message> underway;

    bool homes() const { return state == State::Homes; }
    bool moves() const { return turning || homes(); }

    void send(Message message) {
        if (!linkUp) return;
        if (inReach) {
            take(message);
        } else if (underway.empty() || underway.back() != message) {
            underway.push_back(message);  // the same twice changes nothing
        }
    }

    void comeBackInReach() {
        inReach = true;
        for (const Message message : underway) take(message);
        underway.clear();
    }

    // Nothing guarantees that a toy stops when its link is gone, so this one
    // runs on. An OSSM goes to its menu; a homing goes on.
    void loseLink() {
        linkUp = false;
        inReach = true;
        underway.clear();
        if (!toy && state == State::Plays) rest();
    }

    void endHoming() {
        rest();
        homed = true;
    }

    // Somebody holds the OSSM's own knob: it goes to its menu, and does not
    // count as homed any more.
    void endAtItsKnob() {
        rest();
        homed = false;
    }
    void startAtItsKnob(Mode wanted) {
        play(wanted);
        homesByHand = homes();
    }

    // As the OSSM names what it does.
    std::string stateName() const {
        if (state == State::Menu) return "menu.idle";
        return homes() ? "homing.forward" : modeName(mode) + ".idle";
    }
    static std::string modeName(Mode mode) {
        switch (mode) {
            case Mode::None:
                break;
            case Mode::StrokeEngine:
                return "strokeEngine";
            case Mode::SimplePenetration:
                return "simplePenetration";
            case Mode::Streaming:
                return "streaming";
        }
        return "";
    }

    // An OSSM homes when it starts.
    void switchOff() {
        loseLink();
        turning = false;
        homed = homesByHand = false;
        mode = Mode::None;
        state = toy ? State::Menu : State::Homes;
    }

    // Everything above in a few characters, to tell situations apart. What is
    // underway counts by what it will do.
    std::string key() const {
        std::string key;
        for (const bool flag :
             {toy, refusesStop, wantsCode, paired, linkUp, inReach,
              homesByHand}) {
            key += flag ? '1' : '0';
        }
        addDoing(key);
        if (inReach) return key;
        Machine later = *this;
        later.comeBackInReach();
        later.addDoing(key);
        if (homes()) {
            later = *this;
            later.endHoming();
            later.comeBackInReach();
            later.addDoing(key);
        }
        return key;
    }

  private:
    void addDoing(std::string &key) const {
        key += homed ? '1' : '0';
        key += turning ? '1' : '0';
        key += static_cast<char>('0' + static_cast<int>(state));
        key += static_cast<char>('0' + static_cast<int>(mode));
    }

    void take(Message message) {
        if (toy) {
            if (message == Message::SpeedZero) turning = false;
            if (message == Message::SpeedUp) turning = true;
            return;
        }
        switch (message) {
            case Message::SpeedZero:
            case Message::SpeedUp:
                // At speed 0 a stream does not move it either.
                if (state == State::Plays)
                    turning = message == Message::SpeedUp;
                break;
            case Message::Menu:
                if (state == State::Plays) rest();
                break;
            case Message::StrokeEngine:
                play(Mode::StrokeEngine);
                break;
            case Message::SimplePenetration:
                play(Mode::SimplePenetration);
                break;
            case Message::Streaming:
                play(Mode::Streaming);
                break;
            case Message::EmergencyStop:
                if (state == State::Menu || refusesStop) break;
                rest();
                homed = false;
                break;
            case Message::Restart:
                break;  // switchOff() is a step of the walk
        }
    }

    // It takes a mode only in its menu. One that has not homed does that first,
    // and is back in its menu afterwards.
    void play(Mode wanted) {
        if (state != State::Menu) return;
        state = homed ? State::Plays : State::Homes;
        if (homed) mode = wanted;
    }

    void rest() {
        state = State::Menu;
        mode = Mode::None;
        turning = homesByHand = false;
    }
};

// The one that the remote connects to.
extern Machine machine;

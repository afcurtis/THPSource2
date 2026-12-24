// A controller that goes away while its player rides opens the pause menu (standalone_platform.cpp). One of these a player; no game memory. opentony_pad_watch_test drives it.
#pragma once

namespace opentony::kitdll {

class PadWatch {
public:
    // Once an input poll. `connected`: the player's controller is there; `keyboard`: the player used the keyboard last, not the controller; `riding`: a skater is in play (no
    // menu, replay, demo or load). True once, when the controller went away under a riding player
    bool poll(bool connected, bool keyboard, bool riding) {
        const bool gone = there_ && !connected && !keyboard_ && riding;
        there_ = connected;
        if (connected) {
            keyboard_ = keyboard;
        }
        return gone;
    }

private:
    bool there_ = false;
    bool keyboard_ = false;
};

}  // namespace opentony::kitdll

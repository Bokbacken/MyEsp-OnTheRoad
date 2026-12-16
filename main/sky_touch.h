#pragma once
// Touch -> mouse mapping for the Beneath a Steel Sky screen. Header-only so it can be unit-tested on the host.
#include <stdint.h>

namespace SkyTouch {

constexpr int GAME_W = 320;
constexpr int GAME_H = 200;
constexpr uint32_t LONG_PRESS_MS = 500;

// Size of the canvas that fits the 320x200 frame into a screen of the given width (keeps 8:5).
inline int viewH(int viewW) { return viewW * GAME_H / GAME_W; }

// Maps a point relative to the canvas (viewW x viewH pixels) to game coordinates, clamped to the frame.
inline void toGame(int px, int py, int viewW, int viewH_, int &gx, int &gy)
{
    gx = viewW > 0 ? px * GAME_W / viewW : 0;
    gy = viewH_ > 0 ? py * GAME_H / viewH_ : 0;
    if (gx < 0) gx = 0;
    if (gx > GAME_W - 1) gx = GAME_W - 1;
    if (gy < 0) gy = 0;
    if (gy > GAME_H - 1) gy = GAME_H - 1;
}

// Short tap = left click on release; holding LONG_PRESS_MS = one right click, fired while still held.
class Gesture {
public:
    enum Click { None, Left, Right };

    void press(uint32_t nowMs) { down_ = true; fired_ = false; t0_ = nowMs; }

    // Call periodically while pressed; returns Right once when the hold time is reached.
    Click hold(uint32_t nowMs)
    {
        if (down_ && !fired_ && nowMs - t0_ >= LONG_PRESS_MS) {
            fired_ = true;
            return Right;
        }
        return None;
    }

    Click release()
    {
        const bool wasDown = down_, fired = fired_;
        down_ = false;
        fired_ = false;
        return wasDown && !fired ? Left : None;
    }

private:
    bool down_ = false, fired_ = false;
    uint32_t t0_ = 0;
};

}  // namespace SkyTouch

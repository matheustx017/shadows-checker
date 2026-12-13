#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace shadows::motion {

// Interpolate from the current screen position when input interrupts a transition.
struct Track {
    float from{}, target{}, progress = 1;
    bool initialized = false;

    float value() const {
        const float t = progress*progress*(3-2*progress);
        return std::lerp(from,target,t);
    }
    bool advance(float destination, float dt, float duration, bool snap) {
        if (!initialized || snap) {
            initialized = true;
            from = target = destination;
            progress = 1;
        } else if (destination != target) {
            from = value();
            target = destination;
            progress = 0;
        } else {
            progress = std::min(1.f,progress+dt/duration);
        }
        return progress < 1;
    }
};

// Leave the hero at its resting pose after a scan, even if the result arrives
// between frames. A short deceleration finishes the current revolution.
struct Orbit {
    float turn{}, remainder{}, ending{};
    float phase() const { return turn*2*std::numbers::pi_v<float>; }
    bool advance(bool active, bool pulse, float dt, bool reduced) {
        if (reduced) {
            *this = {};
            return false;
        }
        if (active) {
            turn = std::fmod(turn+dt*.63f,1.f);
            remainder = ending = 0;
        } else {
            if (pulse && turn==0) remainder = 1;
            else if (remainder==0 && turn>0) remainder = 1-turn;
            if (remainder==0) return false;
            ending = std::min(1.f,ending+dt/(.22f+.64f*remainder));
            if (ending>=1) {
                *this = {};
                return false;
            }
            turn = 1-remainder*(1-ending)*(1-ending);
        }
        return true;
    }
};

} // namespace shadows::motion

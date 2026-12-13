#include "motion.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace shadows::motion;

static void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Sample { float slide, spinning, settling; };

// Compare equal elapsed time at different refresh rates, including a full wrap.
static Sample sample(int fps) {
    const float dt = 1.f / fps;
    Track track;
    Orbit orbit;
    track.advance(0, 0, 1, false);
    track.advance(1, 0, 1, false);
    for (int frame = 0; frame < fps / 2; ++frame)
        track.advance(1, dt, 1, false);
    for (int frame = 0; frame < 5 * fps / 2; ++frame)
        orbit.advance(true, false, dt, false);
    const float spinning = orbit.phase();
    for (int frame = 0; frame < fps / 6; ++frame)
        orbit.advance(false, false, dt, false);
    return {track.value(), spinning, orbit.phase()};
}

int main() try {
    const auto reference = sample(60);
    check(std::abs(reference.slide - .5f) < .0001f, "Incorrect slide midpoint");
    check(reference.spinning > 0 && reference.settling > reference.spinning &&
          reference.settling < 2 * std::numbers::pi_v<float>, "Orbit did not wrap and settle");
    for (int fps : {30, 144}) {
        const auto s = sample(fps);
        check(std::abs(s.slide - reference.slide) < .0001f &&
              std::abs(s.spinning - reference.spinning) < .0001f &&
              std::abs(s.settling - reference.settling) < .0001f, "Animation depends on frame rate");
    }

    Track track;
    check(!track.advance(2, 0, 1, false) && track.value() == 2, "Initial position animated");
    track.advance(10, 0, 1, false);
    track.advance(10, .25f, 1, false);
    const float before = track.value();
    check(before > 2 && before < 4, "Slide did not ease in");
    check(track.advance(0, 0, 1, false) && track.value() == before, "Interruption jumped");
    check(track.advance(0, .25f, 1, false) && track.value() < before, "Slide did not reverse");
    check(!track.advance(0, 2, 1, false) && track.value() == 0, "Slide overshot its target");
    track.advance(5, 0, 1, false);
    check(!track.advance(5, .1f, 1, true) && track.value() == 5, "Reduced motion still sliding");
    check(!track.advance(5, .1f, 1, false), "Idle slide requests frames");

    Orbit orbit;
    check(!orbit.advance(false, false, .1f, false), "Idle orbit requests frames");
    check(orbit.advance(false, true, .1f, false) && orbit.phase() > 0, "Missed short scan");
    const float phase = orbit.phase();
    check(orbit.advance(true, false, 0, false) && orbit.phase() == phase, "Rescan jumped");
    check(orbit.advance(false, false, .1f, false) && orbit.phase() > phase, "Rescan stalled");
    check(!orbit.advance(false, false, 1, false) && orbit.phase() == 0, "Orbit failed to reset");
    orbit.advance(true, false, .1f, false);
    check(!orbit.advance(true, true, .1f, true) && orbit.phase() == 0, "Reduced motion still spinning");
    check(!orbit.advance(false, false, .1f, false), "Reduced motion left a pending turn");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}

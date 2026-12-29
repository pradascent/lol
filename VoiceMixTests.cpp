// Run with a C++17 compiler, no JUCE installation required.
#include "VoiceMix.h"
#include <algorithm>
#include <cassert>
#include <random>

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        lol::Pluck strike;
        strike.prepare(rate);
        strike.trigger(1.0f);
        assert(strike.next(0.0f) == 0.0f);
        strike.trigger(0.25f);
        const float soft = strike.next(1.0f);
        strike.trigger(1.0f);
        assert(soft > 0.0f && soft < strike.next(1.0f));
        for (int i = 1; i < (int)std::round(0.022 * rate); ++i) strike.next(1.0f);
        assert(std::abs(strike.next(1.0f) - std::exp(-1.0f)) < 0.0004f);
        for (int i = 0; i < (int)rate; ++i) strike.next(1.0f);
        assert(strike.next(1.0f) == 0.0f);
    }

    std::mt19937 rng(121);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    auto sample = [&] { return 2.0f * unit(rng) - 1.0f; };
    for (int i = 0; i < 100000; ++i)
    {
        const float a = sample(), b = sample(), c = sample();
        const float x = unit(rng), y = unit(rng), z = unit(rng), w = unit(rng);
        const float left = sample() + sample(), right = sample() + sample();
        auto stereo = lol::mixOscillators(a, b, c, x, y, z, w, left, right);
        for (float v : stereo) assert(std::isfinite(v) && std::abs(v) <= 0.880001f);
        auto muted = lol::mixOscillators(a, b, c, 0, y, z, w, left, right);
        assert(muted == lol::mixOscillators(0, b, c, 0, y, z, 0, 0, 0));
        auto dry = lol::mixOscillators(a, b, c, x, y, z, 0, left, right);
        assert(std::abs(dry[0] - 0.88f * (a*x + b*y + c*z) / std::max(1.0f, x+y+z)) < 1e-6f);
        assert(dry[0] == dry[1]);
        auto coherent = lol::mixOscillators(1, 1, 1, 1, 1, 1, w, 2, 2);
        for (float v : coherent) assert(std::abs(v - 0.88f) < 1e-6f);
    }
}

#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

// Parameter keys are shared by the audio thread, editor and state migration.
namespace lol
{
inline constexpr const char* envelopeIds[4][4] {
    {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"},
    {"ENV_A_ATTACK", "ENV_A_DECAY", "ENV_A_SUSTAIN", "ENV_A_RELEASE"},
    {"ENV_B_ATTACK", "ENV_B_DECAY", "ENV_B_SUSTAIN", "ENV_B_RELEASE"},
    {"ENV_C_ATTACK", "ENV_C_DECAY", "ENV_C_SUSTAIN", "ENV_C_RELEASE"}
};
inline constexpr const char* localIds[] {"ENV_A_ON", "ENV_B_ON", "ENV_C_ON"};

struct DetailParameter
{
    const char* id;
    const char* name;
    float low, high, step, skew, initial;
};

inline constexpr DetailParameter details[] {
    {"DRIFT_A",       "Analog Drift A", 0, 15,   .01f, .65f, 0},
    {"DRIFT_B",       "Analog Drift B", 0, 15,   .01f, .65f, 0},
    {"DRIFT_C",       "Analog Drift C", 0, 15,   .01f, .65f, 0},
    {"DRIFT_RATE",    "Drift Rate",     .05f, 3, .01f, .5f, .53f},
    {"UNI_DETUNE",    "Unison Detune", -1, 36,   .1f,  1, -1}, // negative = follow the original Unison knob
    {"UNI_STEREO",    "Unison Stereo",  0, 1,    0,    1, 1},
    {"UNI_SPREAD",    "Unison Spread",  0, 1,    0,    1, .5f},
    {"REV_SIZE",      "Reverb Size",    0, 1,    0,    1, 0},
    {"REV_DECAY",     "Reverb Decay",   .65f, 7, .01f, .5f, 1.2f},
    {"REV_PREDELAY",  "Pre-Delay",      0, 200,  .1f, .55f, 0},
    {"REV_LOW_CUT",   "Reverb Low Cut", 0, 1200, 1,    .5f, 0},
    {"REV_HIGH_CUT",  "Reverb High Cut",1200,20000,1,  .5f, 20000}
};

// Separate, bounded trajectories. No global RNG calls, lookup tables, or new
// phases on an audio block boundary. Each segment has zero slope at both ends.
class Drift
{
    std::uint32_t state = 1;
    float t = 0, from = 0, to = 0, speed = 1;
    float nextTarget() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float)(state >> 8) * (2.f / 16777216.f) - 1.f;
    }
public:
    void start(double seed) noexcept
    {
        state = (std::uint32_t)(seed * 4294967295.0) | 1u;
        t = 0;
        from = nextTarget();
        to = nextTarget();
        speed = 1.f + .25f * nextTarget();
    }
    double tick(float step, float cents) noexcept
    {
        t += speed * step;
        if (t >= 1.f)
        {
            t -= 1.f;
            from = to;
            to = nextTarget();
            speed = 1.f + .25f * nextTarget();
        }
        const float u = t*t*(3.f - 2.f*t);
        const double x = (from + (to-from)*u) * cents * (0.6931471805599453 / 1200.0);
        return 1.0 + x * (1.0 + .5*x);
    }
};

// A linked oscillator has no envelope cost in the sample loop. Switching an
// oscillator in or out while holding a note crossfades over 12 ms.
class LayerEnvelope
{
    juce::ADSR adsr;
    std::array<std::atomic<float>*,4> values {};
    std::atomic<float>* enabled = nullptr;
    float blend = 0, step = 0, smooth = 0, coefficient = 0;
    bool local = false;
public:
    void bind(juce::AudioProcessorValueTreeState& params, size_t i)
    {
        enabled = params.getRawParameterValue(localIds[i]);
        for (size_t j=0; j<4; ++j)
            values[j] = params.getRawParameterValue(envelopeIds[i+1][j]);
    }
    void prepare(double rate)
    {
        adsr.setSampleRate(rate);
        step = (float)(1.0 / (.012*rate));
        coefficient = (float)(1.0 - std::exp(-1.0 / (.00065*rate)));
    }
    bool update(bool start)
    {
        const bool next = enabled->load() > .5f;
        if (start)
        {
            blend = next ? 1.f : 0.f;
            local = false;
            smooth = 0;
            adsr.reset();
        }
        if (next)
        {
            adsr.setParameters({values[0]->load(),values[1]->load(),values[2]->load(),values[3]->load()});
            if (start || (!local && blend == 0.f))
            {
                smooth = 0;
                adsr.reset();
                adsr.noteOn();
            }
        }
        local = next;
        return local || blend > 0;
    }
    void release() { adsr.noteOff(); }
    float tick(float main) noexcept
    {
        if (!local && blend <= 0) return main;
        blend = std::clamp(blend + (local ? step : -step),0.f,1.f);
        smooth += coefficient*(adsr.getNextSample()-smooth);
        return main + blend*(smooth-main);
    }
};
}

#pragma once
#include <array>
#include <cmath>

namespace lol
{
// A short, velocity-sensitive strike, independent of the amplitude ADSR.
struct Pluck
{
    void prepare(double sampleRate) noexcept
    {
        decay = static_cast<float>(std::exp(-1.0 / (0.022 * sampleRate)));
    }

    void trigger(float velocity) noexcept { level = 0.35f + 0.65f * velocity; }

    float next(float amount) noexcept
    {
        const float strike = level * amount;
        level = level < 1.0e-7f ? 0.0f : level * decay;
        return strike;
    }

private:
    float level = 0.0f, decay = 0.0f;
};

// The two detuned copies per side belong to A. Keep the sum of their
// weights and the dry A weight at unity, even for coherent phases.
inline std::array<float, 2> mixOscillators(float a, float b, float c,
                                          float gainA, float gainB, float gainC,
                                          float width, float leftPair, float rightPair) noexcept
{
    const float sum = gainA + gainB + gainC;
    const float scale = sum > 1.0f ? 0.88f / sum : 0.88f;
    const float wet = width * 0.5f;
    const float centre = a * gainA * (1.0f - wet) + b * gainB + c * gainC;
    const float side = gainA * wet * 0.5f;
    return { (centre + side * leftPair) * scale, (centre + side * rightPair) * scale };
}
}

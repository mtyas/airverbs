#pragma once

#include "DspUtils.h"
#include <array>
#include <cstdint>

namespace airverbs
{

/** What a modulator can move. The order is saved in sessions, so add new targets at the end */
enum class ModTarget
{
    Off, Mix, Morph, Size, Decay, Tone, Regen, Width, LowCut, HighCut, ListenerX, ListenerY,
    LevelA, LevelB, LevelC, LevelD, PanA, PanB, PanC, PanD, count
};

inline const char* modTargetName (int t)
{
    static const char* names[] = { "Off", "Mix", "Morph", "Size", "Decay", "Tone", "Regen", "Width", "Low Cut", "High Cut", "Listener X", "Listener Y",
                                   "Level A", "Level B", "Level C", "Level D", "Pan A", "Pan B", "Pan C", "Pan D" };
    return names[t < 0 || t >= (int) ModTarget::count ? 0 : t];
}

enum class LfoShape { Sine, Triangle, SawUp, SawDown, Square, Steps, Drift, count };

/** LFO lengths in quarter notes. Index 0 is "Free" */
constexpr std::array<double, 9> lfoBeats { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };

struct LfoParams
{
    double rate = 0.5, beats = 0.0, depth = 0.0;    // beats > 0 follows the tempo
    LfoShape shape = LfoShape::Sine;
    ModTarget target = ModTarget::Off;
};

struct FollowerParams
{
    ModTarget target = ModTarget::Off;
    double depth = 0.0, releaseMs = 300.0;
    bool sidechain = false;
};

/** -1..1. The random shapes depend only on the cycle's number, so a synced LFO repeats at the same place in the song */
inline double lfoValue (LfoShape shape, double position)
{
    const double cycle = std::floor (position), phase = position - cycle;
    auto random = [] (double index)
    {
        auto x = (uint32_t) (int64_t) index * 2654435761u + 0x9e3779b9u;
        x ^= x >> 16; x *= 0x85ebca6bu; x ^= x >> 13; x *= 0xc2b2ae35u; x ^= x >> 16;
        return (double) x / 2147483647.5 - 1.0;
    };
    switch (shape)
    {
        case LfoShape::Triangle: return phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0;
        case LfoShape::SawUp:    return 2.0 * phase - 1.0;
        case LfoShape::SawDown:  return 1.0 - 2.0 * phase;
        case LfoShape::Square:   return phase < 0.5 ? 1.0 : -1.0;
        case LfoShape::Steps:    return random (cycle);
        case LfoShape::Drift:
        {
            const double a = random (cycle), t = phase * phase * (3.0 - 2.0 * phase);
            return a + (random (cycle + 1.0) - a) * t;
        }
        default:                 return std::sin (2.0 * dsp::pi * phase);
    }
}

} // namespace airverbs

#pragma once

#include "Constellation.h"
#include <functional>

namespace airverbs
{

/** The constellation's reply to a single click, and how fast each band of it dies away */
struct ImpulseResponse
{
    static constexpr int numBands = 3;      // below 250 Hz, 250 Hz to 4 kHz, above 4 kHz
    static constexpr int numPoints = 240;   // points per decay curve

    double sampleRate = 48000.0;
    std::vector<float> left, right;         // the reverb alone, peak at -1 dBFS
    std::array<std::array<float, numPoints>, numBands> curve {};    // energy still to come in dB, 0 at the start
    std::array<double, numBands> rt60 {};   // seconds, 0 = too short or too quiet to tell

    double seconds() const { return (double) left.size() / sampleRate; }

    /** Not for the audio thread. Movement, ducking and freeze are left out, since one recording can't hold them.
        Returns false if shouldStop asked it to stop. */
    static bool render (NetworkParams, double sampleRate, double maxSeconds, const std::function<bool()>& shouldStop, ImpulseResponse& result);
};

} // namespace airverbs

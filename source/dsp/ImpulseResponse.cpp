#include "ImpulseResponse.h"

namespace airverbs
{

bool ImpulseResponse::render (NetworkParams p, double sr, double maxSeconds, const std::function<bool()>& shouldStop, ImpulseResponse& out)
{
    p.mix = 1.0; p.inputDb = p.outputDb = 0.0; p.duck = 0.0; p.freeze = false; p.playing = false;
    p.orbitDepth = 0.0;
    p.lfos = {}; p.follower = {};

    auto network = std::make_unique<Constellation>();
    for (int s = 0; s < 4; ++s) network->slot (s).requestEngine (p.slots[(size_t) s].engine);
    network->prepare (sr, Constellation::chunk);

    constexpr int block = 512;
    constexpr double click = 0.25;          // quiet enough to stay clear of the engines' saturation
    std::array<float, block> l {}, r {};
    float* channels[] = { l.data(), r.data() };
    for (int i = 0; i < (int) (0.5 * sr) / block; ++i)  // lets every smoothed control arrive first
    {
        if (shouldStop()) return false;
        l.fill (0.0f); r.fill (0.0f);
        network->process (channels, 2, block, p);
    }

    out = {};
    out.sampleRate = sr;
    const int maxBlocks = (int) (maxSeconds * sr) / block, quietBlocks = (int) (0.25 * sr) / block, minBlocks = (int) (2.5 * sr) / block;
    double loudest = 0.0;
    int quiet = 0;
    for (int b = 0; b < maxBlocks; ++b)
    {
        if (shouldStop()) return false;
        l.fill (0.0f); r.fill (0.0f);
        if (b == 0) l[0] = r[0] = (float) click;
        network->process (channels, 2, block, p);
        out.left.insert (out.left.end(), l.begin(), l.end());
        out.right.insert (out.right.end(), r.begin(), r.end());
        double energy = 0.0;
        for (int i = 0; i < block; ++i) energy += (double) l[(size_t) i] * l[(size_t) i] + (double) r[(size_t) i] * r[(size_t) i];
        loudest = std::max (loudest, energy);
        quiet = energy < loudest * 1.0e-10 ? quiet + 1 : 0; // 100 dB down
        if (b > minBlocks && quiet > quietBlocks) break;    // the first part can be all pre-delay
    }

    // A tail that outlasts the recording fades out at its end instead of clicking
    if (quiet <= quietBlocks)
    {
        const size_t n = out.left.size(), fade = std::min (n, (size_t) (0.5 * sr));
        for (size_t i = 0; i < fade; ++i)
        {
            const float g = (float) i / (float) fade;
            out.left[n - 1 - i] *= g; out.right[n - 1 - i] *= g;
        }
    }

    float peak = 0.0f;
    for (auto* channel : { &out.left, &out.right }) for (const float v : *channel) peak = std::max (peak, std::abs (v));
    if (peak < 1.0e-9f) return true;
    const float gain = 0.891f / peak;
    for (auto* channel : { &out.left, &out.right }) for (float& v : *channel) v *= gain;

    // Decay curves by backward integration (Schroeder), and the time for 60 dB from the slope between -5 and -35 dB
    const size_t n = out.left.size();
    std::array<std::vector<double>, numBands> energy;
    for (auto& e : energy) e.resize (n + 1);
    for (auto* channel : { &out.left, &out.right })
    {
        dsp::LR4Split low, high;
        low.setup (250.0, sr); high.setup (4000.0, sr);
        for (size_t i = 0; i < n; ++i)
        {
            double band[numBands], rest;
            low.process ((*channel)[i], band[0], rest);
            high.process (rest, band[1], band[2]);
            for (size_t b = 0; b < numBands; ++b) energy[b][i] += band[b] * band[b];
        }
    }
    for (size_t b = 0; b < numBands; ++b)
    {
        auto& e = energy[b];
        for (size_t i = n; i-- > 0;) e[i] += e[i + 1];
        auto db = [&e] (size_t i) { return e[0] > 0.0 ? 10.0 * std::log10 (std::max (1.0e-12, e[i] / e[0])) : -120.0; };
        for (size_t i = 0; i < numPoints; ++i) out.curve[b][i] = (float) db (i * (n - 1) / (numPoints - 1));
        size_t from = 0;
        while (from < n && db (from) > -5.0) ++from;
        size_t to = from;
        while (to < n && db (to) > -35.0) ++to;
        if (to < n && to > from) out.rt60[b] = 2.0 * (double) (to - from) / sr;
    }
    return true;
}

} // namespace airverbs

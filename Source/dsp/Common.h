// Prism EQ — Dead Gold Plugins
// Shared constants, enums and pure helper functions used by the DSP engines and the UI.
#pragma once

#include <array>
#include <cmath>
#include <algorithm>

namespace dg
{

constexpr double pi = 3.14159265358979323846;

constexpr int kMinOrder    = 10;            // 1024-point FFT
constexpr int kMaxOrder    = 15;            // 32768-point FFT
constexpr int kMaxN        = 1 << kMaxOrder;
constexpr int kMaxBins     = kMaxN / 2 + 1;
constexpr int kMaxChannels = 2;
constexpr int kNumBands    = 24;
constexpr int kNumBells    = 64;            // Hush zero-latency filter bank size

inline float dbToGain (float db) noexcept      { return std::exp (db * 0.11512925464970229f); }
inline float gainToDb (float g) noexcept       { return 8.685889638065035f * std::log (std::max (g, 1.0e-12f)); }

//==============================================================================
// Hush (resonance suppression) enums
enum class HushPhase  { Standard = 0, Linear = 1, ZeroLatency = 2 };
enum class DetectMode { Soft = 0, Hard = 1 };

/** FFT order for a Hush quality setting (0..3), scaled with sample rate so the time/frequency
    resolution and the latency in milliseconds stay roughly constant from 44.1 to 192 kHz. */
inline int rateShift (double sampleRate) noexcept
{
    return sampleRate > 100000.0 ? 2 : (sampleRate > 50000.0 ? 1 : 0);
}

inline int hushOrderFor (int quality, double sampleRate) noexcept
{
    return std::clamp (10 + std::clamp (quality, 0, 3) + rateShift (sampleRate), kMinOrder, kMaxOrder);
}

/** FFT order for the linear-phase EQ resolution setting (0..4 = Low..Max). */
inline int eqOrderFor (int resolution, double sampleRate) noexcept
{
    return std::clamp (11 + std::clamp (resolution, 0, 4) + rateShift (sampleRate), kMinOrder, kMaxOrder);
}

// Latency formulas. They MUST match FirStage exactly; the test-suite measures them.
inline int firStageLatency (int order, bool linearPhase, int lookahead) noexcept
{
    const int n = 1 << order;
    return lookahead + n / 4 + (linearPhase ? n / 4 : 0);
}

inline int hushLatency (int quality, HushPhase mode, double sampleRate) noexcept
{
    if (mode == HushPhase::ZeroLatency)
        return 0;
    const int order = hushOrderFor (quality, sampleRate);
    const int n = 1 << order;
    return firStageLatency (order, mode == HushPhase::Linear, n / 2 - n / 8);
}

//==============================================================================
/** A resonance-sensitivity band (an EQ band of type "Resonance"). Gain is a sensitivity offset in
    dB added to the detected excess: positive = suppress more here, negative = protect this region. */
struct SensBand
{
    bool  on = false;
    float freq = 1000.0f;
    float gainDb = 0.0f;
    float q = 1.0f;
};

inline float sensBandDb (const SensBand& b, float freqHz) noexcept
{
    if (! b.on || std::abs (b.gainDb) < 1.0e-4f)
        return 0.0f;
    const float oct   = std::log2 (std::max (freqHz, 1.0f) / std::max (b.freq, 1.0f));
    const float sigma = 0.5f / std::clamp (b.q, 0.05f, 20.0f);
    return b.gainDb * std::exp (-0.5f * oct * oct / (sigma * sigma));
}

/** Processing-range weight (0..1) with smooth 1/3-octave fades at the edges. */
inline float rangeWeight (float freqHz, float lowCut, float highCut) noexcept
{
    auto smooth = [] (float x) { x = std::clamp (x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    const float f  = std::max (freqHz, 1.0f);
    const float lo = smooth ((std::log2 (f / lowCut) + 0.166f) / 0.333f);
    const float hi = smooth ((std::log2 (highCut / f) + 0.166f) / 0.333f);
    return lo * hi;
}

} // namespace dg

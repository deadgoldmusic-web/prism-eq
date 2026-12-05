// Prism EQ — Dead Gold Plugins
// EQ engine: 24 bands, zero-latency (matched biquads, double-precision state) or linear phase
// (time-varying FIR via FirStage), stereo placement (Stereo/L/R/Mid/Side), per-band dynamics with
// internal or external sidechain detection, optional lookahead, solo/audition.
#pragma once

#include "Common.h"
#include "FilterDesign.h"
#include "FirStage.h"
#include <atomic>
#include <vector>

namespace dg
{

enum class EqMode { ZeroLatency = 0, Linear = 1 };

struct EqSettings
{
    EqMode mode = EqMode::ZeroLatency;
    int resolution = 2;                  // linear phase: 0 Low .. 4 Max
    std::array<BandParams, kNumBands> bands {};
    bool proportionalQ = false;
    float gainScale = 1.0f;              // 0..2
    float lookaheadMs = 0.0f;            // 0..20, dynamics lookahead
};

class EqEngine
{
public:
    EqEngine() = default;

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;

    /** In place. sidechain may be nullptr (or have the same channel count as io). */
    void process (float* const* io, int numSamples, const float* const* sidechain, const EqSettings&) noexcept;

    int getLatencySamples() const noexcept { return latency; }

    /** Current dynamic gain offset (dB) per band, for the animated curve. Thread-safe. */
    float getDynamicGainDb (int band) const noexcept { return dynDisplay[(size_t) band].load (std::memory_order_relaxed); }

    static int latencyFor (EqMode mode, int resolution, float lookaheadMs, double sampleRate) noexcept
    {
        const int la = (int) std::lround (std::clamp (lookaheadMs, 0.0f, 20.0f) * 0.001 * sampleRate);
        return la + (mode == EqMode::Linear ? firStageLatency (eqOrderFor (resolution, sampleRate), true, 0) : 0);
    }

private:
    struct Band
    {
        BandParams applied {};               // last designed (effective) parameters
        SectionList secs {};
        double z[kMaxSections][kMaxChannels][2] {};
        float smFreq = 1000, smGain = 0, smQ = 0.7f;
        bool init = false, designed = false;

        Biquad det {};
        double detZ[kMaxChannels][2] {};
        float detFreq = -1, detQ = -1;
        double env = 0.0;
        float autoAvg = -40.0f, dynOffset = 0.0f;

        BandParams cacheParams {};
        bool cacheValid = false;
    };

    void configure (EqMode, int resolution, float lookaheadMs) noexcept;
    void updateBands (const EqSettings&, int samplesElapsed) noexcept;
    BandParams effectiveParams (const Band&, const BandParams& target, const EqSettings&) const noexcept;
    void detect (const EqSettings&, float* const* in, const float* const* sc, int n) noexcept;
    void processIIR (float* const* io, int n, const EqSettings&) noexcept;
    void runLinearHop (const EqSettings&) noexcept;
    int soloBand (const EqSettings&) const noexcept;
    static bool applies (Placement p, int channel, bool msDomain, int numChannels) noexcept;
    static bool isActive (const BandParams& b) noexcept { return b.used && ! b.bypass && b.type != BandType::Resonance; }

    double sampleRate = 48000.0;
    int numCh = 2, latency = 0, lookahead = 0;
    EqMode mode = EqMode::ZeroLatency;
    int resolution = -1;
    float lookaheadMs = -1.0f;
    int subPos = 0;
    static constexpr int updateInterval = 32;
    bool linearMsDomain = false;

    std::array<Band, kNumBands> bands {};
    std::array<std::atomic<float>, kNumBands> dynDisplay {};

    FirStage fir;
    std::vector<float> binFreq, accDb;
    std::vector<std::vector<float>> cacheDb;      // per band response on FFT bins

    std::array<std::vector<float>, kMaxChannels> delayRing;
    int delayPos = 0;
    static constexpr int delaySize = 8192;        // > 20 ms at 192 kHz

    Biquad soloFilter {};
    double soloZ[kMaxChannels][2] {};
    float soloFreq = -1, soloQ = -1;
};

} // namespace dg

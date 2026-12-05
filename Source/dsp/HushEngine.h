// Prism EQ — Dead Gold Plugins
// "Hush" dynamic resonance suppressor engine.
//
//  analysis   : STFT (Hann, 75 % overlap) of the detection signal (self or sidechain)
//  reference  : robust ERB/log-frequency smoothed spectral envelope (two-pass, peak-clipped)
//  detection  : per-bin excess over the reference (Soft) or over a fixed threshold (Hard)
//  gain       : soft-knee gain computer scaled by Depth, capped by Max Cut, shaped by sensitivity bands
//  ballistics : per-bin attack/release with frequency tilt, hop- and sample-rate aware
//  smoothing  : across frequency (target) and time (ballistics) to avoid musical noise
//  apply      : Standard = minimum-phase FIR, Linear = linear-phase FIR (both via FirStage, with the
//               filtered block centred on the analysis frame), Zero Latency = 64-band SVF bell bank
//               steered by the same analysis.
#pragma once

#include "Common.h"
#include "DisplayBridge.h"
#include "FirStage.h"
#include <vector>

namespace dg
{

struct HushSettings
{
    float depthDb      = 6.0f;      // 0..20
    float detail       = 0.5f;      // 0..1
    float attackMs     = 5.0f;      // 0.1..100
    float releaseMs    = 80.0f;     // 5..500
    float maxCutDb     = 12.0f;     // 0..24
    float thresholdDb  = -30.0f;    // Hard mode
    float detailTilt   = 0.0f;      // -1..1  + = more detail in the highs
    float attackTilt   = 0.0f;      // -1..1  + = faster highs / slower lows
    float releaseTilt  = 0.0f;      // -1..1  + = faster highs / slower lows
    DetectMode mode    = DetectMode::Soft;
    bool  transientAware  = false;
    float transientAmount = 0.5f;   // 0..1
    float lowCut  = 20.0f, highCut = 20000.0f;
    std::array<SensBand, kNumBands> sens {};
    float link = 1.0f;              // 0..1 stereo detection link
    bool  active[kMaxChannels] { true, true };
    float mix = 1.0f;               // 0..1
    bool  delta = false;            // output only what is removed
    int   quality = 1;              // 0..3
    HushPhase phase = HushPhase::Standard;

    // stage switches
    bool  resonanceOn = true;       // resonance suppression active

    // Auto EQ: adaptive tonal-balance correction (shares the analysis + filter with Hush)
    bool  autoEq = false;
    int   autoProfile = 0;          // see autoEqProfileNames()
    float autoAmount = 0.5f;        // 0..1
    float autoSpeedSec = 6.0f;      // learning time constant
    float autoMaxDb = 6.0f;         // max boost/cut
};

/** Auto EQ target profiles. The last one ("Match Sidechain") uses the reference input. */
inline const char* const* autoEqProfileNames() noexcept
{
    static const char* const names[] = { "Balanced", "Warm", "Bright", "Vocal", "Drums", "Bass", "Guitar", "Keys", "Match Sidechain", nullptr };
    return names;
}
constexpr int kAutoMatchProfile = 8;

/** Target tonal balance (dB, per-FFT-bin level shape) for a profile at a frequency. */
float autoEqTargetDb (int profile, float freqHz) noexcept;

class HushEngine
{
public:
    HushEngine() = default;

    void prepare (double sampleRate, int numChannels);
    void reset() noexcept;

    /** In-place. detect[c] may alias audio[c] or point at a sidechain. Any block size. */
    void process (float* const* audio, const float* const* detect,
                  int numChannels, int numSamples, const HushSettings&,
                  const float* reference = nullptr) noexcept;   // mono reference for Auto EQ match

    int getLatencySamples() const noexcept { return latency; }
    int getFftSize() const noexcept        { return 1 << order; }
    DisplayBridge& getDisplay() noexcept   { return display; }

    /** Overlap compensation for the zero-latency bell bank (calibrated by the test-suite). */
    static constexpr float bellCompensation = 0.62f;

private:
    struct Bell
    {
        float g = 0, q = 1, ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, m1 = 0;
        float curDb = 0, targetDb = 0, stepDb = 0;
        int binLo = 0, binHi = 0;
        bool idle = true;
    };

    struct Channel
    {
        std::vector<float> anaRing, dryRing, dryIn, power, levelDb, prevLevelDb, gr, gain;
        std::array<Bell, kNumBells> bells {};
        bool unity = true;
        float fluxAvg = 0.0f, onset = 0.0f;
    };

    struct TableKey
    {
        float detail = -1, detailTilt = 0, attackMs = 0, releaseMs = 0, attackTilt = 0, releaseTilt = 0,
              lowCut = 0, highCut = 0;
        std::array<SensBand, kNumBands> sens {};
        bool operator== (const TableKey&) const noexcept;
    };

    void configure (int newOrder, HushPhase newPhase) noexcept;
    void updateTables (const HushSettings&) noexcept;
    void runHop (const HushSettings&) noexcept;
    void analyse (int c) noexcept;
    void detectTransient (int c) noexcept;
    void computeMask (int c, const HushSettings&) noexcept;
    void updateBellTargets (int c) noexcept;
    void advanceBells (int c, int samples) noexcept;
    void processBells (int c, float* x, int numSamples) noexcept;
    void publishDisplay (int numChannels, const HushSettings&) noexcept;
    void boxMean (const float* in, float* out, const int* halfWidth) noexcept;

    double sampleRate = 48000.0;
    int numCh = 2;
    int order = 11, n = 2048, hop = 512, numBins = 1025, latency = 0;
    HushPhase phase = HushPhase::Standard;
    bool configured = false;

    int anaPos = 0, hopPos = 0, bellCounter = 0, dryPos = 0;
    static constexpr int ringMask = kMaxN - 1;
    static constexpr int bellUpdateInterval = 16;

    FirStage fir;
    std::vector<float> window, binFreq;
    float levelCalib = 1.0f, hopSeconds = 0.01f, mixCur = 1.0f;

    std::array<Channel, kMaxChannels> chans;

    std::vector<int> refHalfWidth, smoothHalfWidth;
    std::vector<float> kneeWidth, hardRelax, attackCoef, releaseCoef, sensitivity, rangeW;
    std::vector<double> prefix;
    std::vector<float> tmpA, tmpB, linkedDb;

    // Auto EQ state
    void updateAutoEq (const HushSettings&) noexcept;
    void analyseReference() noexcept;
    std::vector<float> refRing, refPower, longTermDb, refLongTermDb, autoDb, autoTarget;
    std::vector<int> thirdOctHalfWidth, octHalfWidth;
    bool longTermValid = false, refLongTermValid = false, haveReference = false;
    int refPos = 0;
    float autoMaxAbs = 0.0f;
    TableKey tableKey;

    DisplayBridge display;
};

} // namespace dg

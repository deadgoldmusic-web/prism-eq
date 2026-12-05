// Prism EQ — Dead Gold Plugins
// FilterDesign: analog prototypes for every band shape and slope, plus "matched" digital biquads.
//
// Every band is described by a cascade of analog 1st/2nd-order sections. The ideal (analog) response
// is used directly by the linear-phase engine and the UI. The zero-latency engine converts each
// section to a digital biquad with poles mapped by impulse invariance and the numerator solved so
// that the digital magnitude matches the analog magnitude at DC, at Nyquist and at the section's
// centre frequency (magnitude-matched design after M. Vicanek, "Matched Second Order Digital
// Filters", 2016). Unlike the bilinear transform this does not "cramp" bells and shelves near
// Nyquist.
#pragma once

#include "Common.h"
#include <array>

namespace dg
{

enum class BandType  { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, TiltShelf, FlatTilt, AllPass, Resonance, NumTypes };
enum class Placement { Stereo = 0, Left, Right, Mid, Side };

constexpr int kNumSlopes   = 17;                  // 6..96 dB/oct in 6 dB steps, + Brickwall
constexpr int kBrickwall   = 16;
inline int slopeToDbPerOct (int slopeIndex) noexcept { return (std::clamp (slopeIndex, 0, 15) + 1) * 6; }

inline bool typeSupportsGain (BandType t) noexcept
{
    return t == BandType::Bell || t == BandType::LowShelf || t == BandType::HighShelf
        || t == BandType::TiltShelf || t == BandType::FlatTilt || t == BandType::Resonance;
}
inline bool typeSupportsSlope (BandType t) noexcept
{
    return t == BandType::LowCut || t == BandType::HighCut || t == BandType::LowShelf
        || t == BandType::HighShelf || t == BandType::TiltShelf;
}
inline bool typeSupportsDynamics (BandType t) noexcept
{
    return t == BandType::Bell || t == BandType::LowShelf || t == BandType::HighShelf
        || t == BandType::TiltShelf || t == BandType::FlatTilt;
}

struct BandParams
{
    bool used = false, bypass = false, solo = false;
    BandType type = BandType::Bell;
    float freq = 1000.0f, gainDb = 0.0f, q = 0.7071f;
    int slope = 1;                                // index: 0 = 6 dB/oct ... 15 = 96, 16 = brickwall
    Placement placement = Placement::Stereo;

    // dynamics
    bool dynamic = false, autoThreshold = false, extSidechain = false;
    float rangeDb = -6.0f, thresholdDb = -24.0f, attackMs = 10.0f, releaseMs = 120.0f, kneeDb = 6.0f;
};

/** One analog section: H(s) = (b2 s^2 + b1 s + b0) / (a2 s^2 + a1 s + a0), s normalised to w0. */
struct AnalogSection
{
    double b2 = 0, b1 = 0, b0 = 1, a2 = 0, a1 = 0, a0 = 1;
    double f0 = 1000.0;
    bool allPass = false;
    double magnitudeSquared (double freqHz) const noexcept;
};

struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

constexpr int kMaxSections = 12;

struct SectionList
{
    std::array<Biquad, kMaxSections> sections {};
    int count = 0;
    double gain = 1.0;            // broadband scalar
    double responseDb (double freqHz, double sampleRate) const noexcept;
};

struct AnalogList
{
    std::array<AnalogSection, kMaxSections> sections {};
    int count = 0;
    double gain = 1.0;
    bool brickwallLow = false, brickwallHigh = false;
    double brickwallFreq = 0.0;
    void add (const AnalogSection& s) noexcept { if (count < kMaxSections) sections[(size_t) count++] = s; }
    double responseDb (double freqHz) const noexcept;
};

/** Analog prototype for a band (gain/Q already final). */
void designAnalog (const BandParams&, AnalogList&) noexcept;

/** Matched digital design (zero-latency engine). Brickwall falls back to 96 dB/oct. */
void designBand (const BandParams&, double sampleRate, SectionList&) noexcept;

/** Ideal response of a band in dB (what the UI draws, what linear phase applies). */
double bandResponseDb (const BandParams&, double freqHz) noexcept;

Biquad matchSection (const AnalogSection&, double sampleRate) noexcept;

/** Effective Q after optional proportional-Q (Q narrows as |gain| increases). */
inline float effectiveQ (float q, float gainDb, bool proportional) noexcept
{
    return proportional ? q * (1.0f + std::abs (gainDb) / 12.0f) : q;
}

} // namespace dg

// Prism EQ — Dead Gold Plugins
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/EqEngine.h"
#include "dsp/HushEngine.h"
#include "dsp/Compressor.h"

namespace dg
{
namespace pid
{
    // global
    inline constexpr const char* eqMode = "eqMode";
    inline constexpr const char* eqRes = "eqRes";
    inline constexpr const char* propQ = "propQ";
    inline constexpr const char* gainScale = "gainScale";
    inline constexpr const char* lookahead = "lookahead";
    inline constexpr const char* outGain = "outGain";
    inline constexpr const char* autoGain = "autoGain";
    inline constexpr const char* outPan = "outPan";
    inline constexpr const char* phaseInv = "phaseInv";
    inline constexpr const char* bypass = "bypass";

    // Hush resonance section
    inline constexpr const char* hOn = "hOn";
    inline constexpr const char* hDepth = "hDepth";
    inline constexpr const char* hDetail = "hDetail";
    inline constexpr const char* hAttack = "hAttack";
    inline constexpr const char* hRelease = "hRelease";
    inline constexpr const char* hMaxCut = "hMaxCut";
    inline constexpr const char* hThreshold = "hThreshold";
    inline constexpr const char* hDetailTilt = "hDetailTilt";
    inline constexpr const char* hAttackTilt = "hAttackTilt";
    inline constexpr const char* hReleaseTilt = "hReleaseTilt";
    inline constexpr const char* hMode = "hMode";
    inline constexpr const char* hTransient = "hTransient";
    inline constexpr const char* hTransAmt = "hTransAmt";
    inline constexpr const char* hPhase = "hPhase";
    inline constexpr const char* hQuality = "hQuality";
    inline constexpr const char* hLowCut = "hLowCut";
    inline constexpr const char* hHighCut = "hHighCut";
    inline constexpr const char* hStereo = "hStereo";
    inline constexpr const char* hLink = "hLink";
    inline constexpr const char* hFocus = "hFocus";
    inline constexpr const char* hSidechain = "hSidechain";
    inline constexpr const char* hDelta = "hDelta";
    inline constexpr const char* hMix = "hMix";

    // Auto EQ
    inline constexpr const char* aOn = "aOn";
    inline constexpr const char* aProfile = "aProfile";
    inline constexpr const char* aAmount = "aAmount";
    inline constexpr const char* aSpeed = "aSpeed";
    inline constexpr const char* aMax = "aMax";

    // Compressor
    inline constexpr const char* cOn = "cOn";
    inline constexpr const char* cAuto = "cAuto";
    inline constexpr const char* cThresh = "cThresh";
    inline constexpr const char* cRatio = "cRatio";
    inline constexpr const char* cAttack = "cAttack";
    inline constexpr const char* cRelease = "cRelease";
    inline constexpr const char* cKnee = "cKnee";
    inline constexpr const char* cMakeup = "cMakeup";
    inline constexpr const char* cMix = "cMix";

    // per band: "b<index>_<suffix>"
    juce::String band (int index, const char* suffix);
}

namespace bandSuffix
{
    inline constexpr const char* used = "used";
    inline constexpr const char* bypass = "byp";
    inline constexpr const char* solo = "solo";
    inline constexpr const char* type = "type";
    inline constexpr const char* freq = "freq";
    inline constexpr const char* gain = "gain";
    inline constexpr const char* q = "q";
    inline constexpr const char* slope = "slope";
    inline constexpr const char* place = "place";
    inline constexpr const char* dyn = "dyn";
    inline constexpr const char* range = "range";
    inline constexpr const char* thr = "thr";
    inline constexpr const char* autoThr = "athr";
    inline constexpr const char* attack = "att";
    inline constexpr const char* release = "rel";
    inline constexpr const char* knee = "knee";
    inline constexpr const char* ext = "ext";
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

juce::StringArray bandTypeNames();
juce::StringArray slopeNames();
juce::StringArray placementNames();

/** Fast, lock-free access to every parameter's current value from the audio thread. */
class ParamCache
{
public:
    explicit ParamCache (juce::AudioProcessorValueTreeState&);

    void readEq (EqSettings&) const noexcept;
    void readHush (HushSettings&, const EqSettings& eq) const noexcept;
    void readComp (CompSettings&) const noexcept;
    /** Message-thread convenience lookup (not for the audio thread). */
    float get (const char* id) const noexcept;

    struct Globals
    {
        std::atomic<float> *eqMode, *eqRes, *propQ, *gainScale, *lookahead, *outGain, *autoGain, *outPan, *phaseInv, *bypass,
                           *hOn, *hDepth, *hDetail, *hAttack, *hRelease, *hMaxCut, *hThreshold, *hDetailTilt, *hAttackTilt,
                           *hReleaseTilt, *hMode, *hTransient, *hTransAmt, *hPhase, *hQuality, *hLowCut, *hHighCut, *hStereo,
                           *hLink, *hFocus, *hSidechain, *hDelta, *hMix,
                           *aOn, *aProfile, *aAmount, *aSpeed, *aMax,
                           *cOn, *cAuto, *cThresh, *cRatio, *cAttack, *cRelease, *cKnee, *cMakeup, *cMix;
    };
    const Globals& g() const noexcept { return globalPtrs; }
    static float v (std::atomic<float>* a) noexcept { return a->load (std::memory_order_relaxed); }
    static bool on (std::atomic<float>* a) noexcept { return v (a) >= 0.5f; }

    struct BandPtrs
    {
        std::atomic<float> *used, *bypass, *solo, *type, *freq, *gain, *q, *slope, *place,
                           *dyn, *range, *thr, *autoThr, *attack, *release, *knee, *ext;
    };
    const BandPtrs& band (int i) const noexcept { return bands[(size_t) i]; }

    static void readBand (const BandPtrs&, BandParams&) noexcept;

private:
    juce::AudioProcessorValueTreeState& state;
    std::array<BandPtrs, kNumBands> bands {};
    Globals globalPtrs {};
};

} // namespace dg

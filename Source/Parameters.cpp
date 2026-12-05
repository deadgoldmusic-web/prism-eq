// Prism EQ — Dead Gold Plugins
#include "Parameters.h"

namespace dg
{
using namespace juce;

String pid::band (int index, const char* suffix)
{
    return "b" + String (index + 1) + "_" + suffix;
}

StringArray bandTypeNames()
{
    return { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass",
             "Tilt Shelf", "Flat Tilt", "All Pass", "Resonance" };
}

StringArray slopeNames()
{
    StringArray s;
    for (int i = 0; i < 16; ++i)
        s.add (String ((i + 1) * 6) + " dB/oct");
    s.add ("Brickwall");
    return s;
}

StringArray placementNames() { return { "Stereo", "Left", "Right", "Mid", "Side" }; }

namespace
{
    NormalisableRange<float> logRange (float lo, float hi)
    {
        return { lo, hi,
                 [] (float a, float b, float t) { return a * std::pow (b / a, t); },
                 [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
                 [] (float, float, float v) { return v; } };
    }

    String fmtHz (float v, int)
    {
        return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : String (v, v < 100.0f ? 1 : 0) + " Hz";
    }
    String fmtDb (float v, int)   { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; }
    String fmtMs (float v, int)   { return v < 10.0f ? String (v, 2) + " ms" : String (v, v < 100 ? 1 : 0) + " ms"; }
    String fmtPct (float v, int)  { return String (roundToInt (v)) + " %"; }
    String fmtQ (float v, int)    { return String (v, v < 1 ? 3 : 2); }

    template <typename Fmt>
    std::unique_ptr<AudioParameterFloat> flt (const String& id, const String& name, NormalisableRange<float> r,
                                              float def, Fmt fmt, const String& label = {})
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction (fmt));
    }

    std::unique_ptr<AudioParameterBool> bln (const String& id, const String& name, bool def)
    {
        return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
    }

    std::unique_ptr<AudioParameterChoice> chc (const String& id, const String& name, const StringArray& c, int def)
    {
        return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def);
    }

    NormalisableRange<float> skewed (float lo, float hi, float centre)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    }
}

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    // ---- global -----------------------------------------------------------------------------
    auto global = std::make_unique<AudioProcessorParameterGroup> ("global", "Global", "|");
    global->addChild (chc (pid::eqMode, "EQ Mode", { "Zero Latency", "Linear Phase" }, 0));
    global->addChild (chc (pid::eqRes, "Linear Phase Resolution", { "Low", "Medium", "High", "Very High", "Max" }, 2));
    global->addChild (bln (pid::propQ, "Proportional Q", false));
    global->addChild (flt (pid::gainScale, "Gain Scale", { 0.0f, 200.0f }, 100.0f, fmtPct, "%"));
    global->addChild (flt (pid::lookahead, "Dynamics Lookahead", { 0.0f, 20.0f }, 0.0f, fmtMs, "ms"));
    global->addChild (flt (pid::outGain, "Output Gain", { -24.0f, 24.0f }, 0.0f, fmtDb, "dB"));
    global->addChild (bln (pid::autoGain, "Auto Gain", false));
    global->addChild (flt (pid::outPan, "Output Pan", { -100.0f, 100.0f }, 0.0f, fmtPct));
    global->addChild (bln (pid::phaseInv, "Phase Invert", false));
    global->addChild (bln (pid::bypass, "Bypass", false));
    layout.add (std::move (global));

    // ---- Hush ---------------------------------------------------------------------------------
    auto hush = std::make_unique<AudioProcessorParameterGroup> ("hush", "Resonance (Hush)", "|");
    hush->addChild (bln (pid::hOn, "Resonance On", false));
    hush->addChild (flt (pid::hDepth, "Resonance Depth", { 0.0f, 20.0f, 0.01f }, 6.0f, fmtDb, "dB"));
    hush->addChild (flt (pid::hDetail, "Resonance Detail", { 0.0f, 100.0f }, 50.0f, fmtPct, "%"));
    hush->addChild (flt (pid::hAttack, "Resonance Attack", skewed (0.1f, 100.0f, 8.0f), 5.0f, fmtMs, "ms"));
    hush->addChild (flt (pid::hRelease, "Resonance Release", skewed (5.0f, 500.0f, 80.0f), 80.0f, fmtMs, "ms"));
    hush->addChild (flt (pid::hMaxCut, "Resonance Max Cut", { 0.0f, 24.0f }, 12.0f, fmtDb, "dB"));
    hush->addChild (flt (pid::hThreshold, "Resonance Threshold (Hard)", { -80.0f, 0.0f }, -30.0f, fmtDb, "dB"));
    hush->addChild (flt (pid::hDetailTilt, "Detail Tilt", { -100.0f, 100.0f }, 0.0f, fmtPct, "%"));
    hush->addChild (flt (pid::hAttackTilt, "Attack Tilt", { -100.0f, 100.0f }, 0.0f, fmtPct, "%"));
    hush->addChild (flt (pid::hReleaseTilt, "Release Tilt", { -100.0f, 100.0f }, 0.0f, fmtPct, "%"));
    hush->addChild (chc (pid::hMode, "Resonance Mode", { "Soft", "Hard" }, 0));
    hush->addChild (bln (pid::hTransient, "Transient Aware", false));
    hush->addChild (flt (pid::hTransAmt, "Transient Preserve", { 0.0f, 100.0f }, 60.0f, fmtPct, "%"));
    hush->addChild (chc (pid::hPhase, "Resonance Phase", { "Standard", "Linear Phase", "Zero Latency" }, 0));
    hush->addChild (chc (pid::hQuality, "Resonance Quality", { "Low", "Normal", "High", "Ultra" }, 1));
    hush->addChild (flt (pid::hLowCut, "Resonance Low Freq", logRange (20.0f, 20000.0f), 40.0f, fmtHz, "Hz"));
    hush->addChild (flt (pid::hHighCut, "Resonance High Freq", logRange (20.0f, 20000.0f), 18000.0f, fmtHz, "Hz"));
    hush->addChild (chc (pid::hStereo, "Resonance Stereo", { "L/R", "M/S" }, 0));
    hush->addChild (flt (pid::hLink, "Resonance Link", { 0.0f, 100.0f }, 100.0f, fmtPct, "%"));
    hush->addChild (chc (pid::hFocus, "Resonance Focus", { "Both", "L / Mid", "R / Side" }, 0));
    hush->addChild (bln (pid::hSidechain, "Resonance Sidechain", false));
    hush->addChild (bln (pid::hDelta, "Resonance Delta", false));
    hush->addChild (flt (pid::hMix, "Resonance Mix", { 0.0f, 100.0f }, 100.0f, fmtPct, "%"));
    layout.add (std::move (hush));

    // ---- Auto EQ ------------------------------------------------------------------------------
    auto autoEq = std::make_unique<AudioProcessorParameterGroup> ("autoeq", "Auto EQ", "|");
    StringArray profiles;
    for (auto* n = autoEqProfileNames(); *n != nullptr; ++n) profiles.add (*n);
    autoEq->addChild (bln (pid::aOn, "Auto EQ On", false));
    autoEq->addChild (chc (pid::aProfile, "Auto EQ Target", profiles, 0));
    autoEq->addChild (flt (pid::aAmount, "Auto EQ Amount", { 0.0f, 100.0f }, 50.0f, fmtPct, "%"));
    autoEq->addChild (flt (pid::aSpeed, "Auto EQ Speed", skewed (1.0f, 30.0f, 6.0f), 6.0f,
                           [] (float v, int) { return String (v, 1) + " s"; }, "s"));
    autoEq->addChild (flt (pid::aMax, "Auto EQ Max", { 1.0f, 12.0f }, 6.0f, fmtDb, "dB"));
    layout.add (std::move (autoEq));

    // ---- Compressor ---------------------------------------------------------------------------
    auto comp = std::make_unique<AudioProcessorParameterGroup> ("comp", "Compressor", "|");
    comp->addChild (bln (pid::cOn, "Compressor On", false));
    comp->addChild (bln (pid::cAuto, "Compressor Auto", true));
    comp->addChild (flt (pid::cThresh, "Comp Threshold", { -60.0f, 0.0f }, -18.0f, fmtDb, "dB"));
    comp->addChild (flt (pid::cRatio, "Comp Ratio", skewed (1.0f, 20.0f, 4.0f), 3.0f,
                         [] (float v, int) { return String (v, v < 10 ? 1 : 0) + ":1"; }));
    comp->addChild (flt (pid::cAttack, "Comp Attack", skewed (0.1f, 200.0f, 15.0f), 10.0f, fmtMs, "ms"));
    comp->addChild (flt (pid::cRelease, "Comp Release", skewed (10.0f, 2000.0f, 200.0f), 150.0f, fmtMs, "ms"));
    comp->addChild (flt (pid::cKnee, "Comp Knee", { 0.0f, 24.0f }, 6.0f, fmtDb, "dB"));
    comp->addChild (flt (pid::cMakeup, "Comp Makeup", { -12.0f, 24.0f }, 0.0f, fmtDb, "dB"));
    comp->addChild (flt (pid::cMix, "Comp Mix", { 0.0f, 100.0f }, 100.0f, fmtPct, "%"));
    layout.add (std::move (comp));

    // ---- bands --------------------------------------------------------------------------------
    for (int i = 0; i < kNumBands; ++i)
    {
        const String n = "Band " + String (i + 1) + " ";
        auto g = std::make_unique<AudioProcessorParameterGroup> ("band" + String (i + 1), n.trim(), "|");
        using namespace bandSuffix;
        g->addChild (bln (pid::band (i, used), n + "Used", false));
        g->addChild (bln (pid::band (i, bypass), n + "Bypass", false));
        g->addChild (bln (pid::band (i, solo), n + "Solo", false));
        g->addChild (chc (pid::band (i, type), n + "Type", bandTypeNames(), 0));
        g->addChild (flt (pid::band (i, freq), n + "Frequency", logRange (10.0f, 30000.0f), 1000.0f, fmtHz, "Hz"));
        g->addChild (flt (pid::band (i, gain), n + "Gain", { -30.0f, 30.0f }, 0.0f, fmtDb, "dB"));
        g->addChild (flt (pid::band (i, q), n + "Q", logRange (0.025f, 40.0f), 0.7071f, fmtQ));
        g->addChild (chc (pid::band (i, slope), n + "Slope", slopeNames(), 1));
        g->addChild (chc (pid::band (i, place), n + "Placement", placementNames(), 0));
        g->addChild (bln (pid::band (i, dyn), n + "Dynamic", false));
        g->addChild (flt (pid::band (i, range), n + "Dyn Range", { -30.0f, 30.0f }, -6.0f, fmtDb, "dB"));
        g->addChild (flt (pid::band (i, thr), n + "Dyn Threshold", { -80.0f, 0.0f }, -24.0f, fmtDb, "dB"));
        g->addChild (bln (pid::band (i, autoThr), n + "Dyn Auto Threshold", false));
        g->addChild (flt (pid::band (i, attack), n + "Dyn Attack", skewed (0.1f, 200.0f, 10.0f), 10.0f, fmtMs, "ms"));
        g->addChild (flt (pid::band (i, release), n + "Dyn Release", skewed (5.0f, 2000.0f, 150.0f), 120.0f, fmtMs, "ms"));
        g->addChild (flt (pid::band (i, knee), n + "Dyn Knee", { 0.0f, 24.0f }, 6.0f, fmtDb, "dB"));
        g->addChild (bln (pid::band (i, ext), n + "Dyn External Sidechain", false));
        layout.add (std::move (g));
    }

    return layout;
}

//==============================================================================
ParamCache::ParamCache (AudioProcessorValueTreeState& s) : state (s)
{
    auto P = [&] (const char* id) { auto* a = s.getRawParameterValue (id); jassert (a != nullptr); return a; };
    globalPtrs = { P (pid::eqMode), P (pid::eqRes), P (pid::propQ), P (pid::gainScale), P (pid::lookahead), P (pid::outGain),
                   P (pid::autoGain), P (pid::outPan), P (pid::phaseInv), P (pid::bypass),
                   P (pid::hOn), P (pid::hDepth), P (pid::hDetail), P (pid::hAttack), P (pid::hRelease), P (pid::hMaxCut),
                   P (pid::hThreshold), P (pid::hDetailTilt), P (pid::hAttackTilt), P (pid::hReleaseTilt), P (pid::hMode),
                   P (pid::hTransient), P (pid::hTransAmt), P (pid::hPhase), P (pid::hQuality), P (pid::hLowCut),
                   P (pid::hHighCut), P (pid::hStereo), P (pid::hLink), P (pid::hFocus), P (pid::hSidechain),
                   P (pid::hDelta), P (pid::hMix),
                   P (pid::aOn), P (pid::aProfile), P (pid::aAmount), P (pid::aSpeed), P (pid::aMax),
                   P (pid::cOn), P (pid::cAuto), P (pid::cThresh), P (pid::cRatio), P (pid::cAttack), P (pid::cRelease),
                   P (pid::cKnee), P (pid::cMakeup), P (pid::cMix) };

    for (int i = 0; i < kNumBands; ++i)
    {
        using namespace bandSuffix;
        auto get = [&] (const char* suf) { auto* v = s.getRawParameterValue (pid::band (i, suf)); jassert (v != nullptr); return v; };
        bands[(size_t) i] = { get (used), get (bypass), get (solo), get (type), get (freq), get (gain), get (q), get (slope),
                              get (place), get (dyn), get (range), get (thr), get (autoThr), get (attack), get (release),
                              get (knee), get (ext) };
    }
}

float ParamCache::get (const char* id) const noexcept
{
    auto* a = state.getRawParameterValue (id);
    return a != nullptr ? a->load() : 0.0f;
}

void ParamCache::readBand (const BandPtrs& p, BandParams& b) noexcept
{
    auto v = [] (std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    b.used = v (p.used) >= 0.5f;
    b.bypass = v (p.bypass) >= 0.5f;
    b.solo = v (p.solo) >= 0.5f;
    b.type = (BandType) std::clamp ((int) v (p.type), 0, (int) BandType::NumTypes - 1);
    b.freq = v (p.freq);
    b.gainDb = v (p.gain);
    b.q = v (p.q);
    b.slope = std::clamp ((int) v (p.slope), 0, kNumSlopes - 1);
    b.placement = (Placement) std::clamp ((int) v (p.place), 0, 4);
    b.dynamic = v (p.dyn) >= 0.5f;
    b.rangeDb = v (p.range);
    b.thresholdDb = v (p.thr);
    b.autoThreshold = v (p.autoThr) >= 0.5f;
    b.attackMs = v (p.attack);
    b.releaseMs = v (p.release);
    b.kneeDb = v (p.knee);
    b.extSidechain = v (p.ext) >= 0.5f;
}

void ParamCache::readEq (EqSettings& s) const noexcept
{
    const auto& G = globalPtrs;
    s.mode = v (G.eqMode) >= 0.5f ? EqMode::Linear : EqMode::ZeroLatency;
    s.resolution = (int) v (G.eqRes);
    s.proportionalQ = on (G.propQ);
    s.gainScale = v (G.gainScale) * 0.01f;
    s.lookaheadMs = v (G.lookahead);
    for (int i = 0; i < kNumBands; ++i)
        readBand (bands[(size_t) i], s.bands[(size_t) i]);
}

void ParamCache::readHush (HushSettings& h, const EqSettings& eq) const noexcept
{
    const auto& G = globalPtrs;
    h.depthDb = v (G.hDepth);
    h.detail = v (G.hDetail) * 0.01f;
    h.attackMs = v (G.hAttack);
    h.releaseMs = v (G.hRelease);
    h.maxCutDb = v (G.hMaxCut);
    h.thresholdDb = v (G.hThreshold);
    h.detailTilt = v (G.hDetailTilt) * 0.01f;
    h.attackTilt = v (G.hAttackTilt) * 0.01f;
    h.releaseTilt = v (G.hReleaseTilt) * 0.01f;
    h.mode = v (G.hMode) >= 0.5f ? DetectMode::Hard : DetectMode::Soft;
    h.transientAware = on (G.hTransient);
    h.transientAmount = v (G.hTransAmt) * 0.01f;
    h.phase = (HushPhase) std::clamp ((int) v (G.hPhase), 0, 2);
    h.quality = (int) v (G.hQuality);
    h.lowCut = v (G.hLowCut);
    h.highCut = std::max (v (G.hHighCut), h.lowCut * 1.1f);
    h.link = v (G.hLink) * 0.01f;
    const int focus = (int) v (G.hFocus);
    h.active[0] = focus != 2;
    h.active[1] = focus != 1;
    h.delta = on (G.hDelta);
    h.mix = v (G.hMix) * 0.01f;
    h.resonanceOn = on (G.hOn);
    h.autoEq = on (G.aOn);
    h.autoProfile = (int) v (G.aProfile);
    h.autoAmount = v (G.aAmount) * 0.01f;
    h.autoSpeedSec = v (G.aSpeed);
    h.autoMaxDb = v (G.aMax);

    // resonance bands become sensitivity bands
    for (int i = 0; i < kNumBands; ++i)
    {
        const auto& b = eq.bands[(size_t) i];
        auto& sb = h.sens[(size_t) i];
        sb.on = b.used && ! b.bypass && b.type == BandType::Resonance;
        sb.freq = b.freq;
        sb.gainDb = b.gainDb;
        sb.q = b.q;
    }
}

void ParamCache::readComp (CompSettings& c) const noexcept
{
    const auto& G = globalPtrs;
    c.on = on (G.cOn);
    c.autoMode = on (G.cAuto);
    c.thresholdDb = v (G.cThresh);
    c.ratio = v (G.cRatio);
    c.attackMs = v (G.cAttack);
    c.releaseMs = v (G.cRelease);
    c.kneeDb = v (G.cKnee);
    c.makeupDb = v (G.cMakeup);
    c.mix = v (G.cMix) * 0.01f;
}

} // namespace dg

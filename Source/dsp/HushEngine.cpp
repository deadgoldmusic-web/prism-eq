// Prism EQ — Dead Gold Plugins
#include "HushEngine.h"

namespace dg
{
using FVO = juce::FloatVectorOperations;

bool HushEngine::TableKey::operator== (const TableKey& o) const noexcept
{
    if (detail != o.detail || detailTilt != o.detailTilt || attackMs != o.attackMs || releaseMs != o.releaseMs
        || attackTilt != o.attackTilt || releaseTilt != o.releaseTilt || lowCut != o.lowCut || highCut != o.highCut)
        return false;

    for (size_t i = 0; i < sens.size(); ++i)
        if (sens[i].on != o.sens[i].on || sens[i].freq != o.sens[i].freq
            || sens[i].gainDb != o.sens[i].gainDb || sens[i].q != o.sens[i].q)
            return false;
    return true;
}

//==============================================================================
void HushEngine::prepare (double newSampleRate, int numChannels)
{
    sampleRate = newSampleRate;
    numCh = std::clamp (numChannels, 1, kMaxChannels);

    fir.prepare (kMaxChannels);
    window.assign (kMaxN, 0.0f);
    binFreq.assign (kMaxBins, 0.0f);

    for (auto& c : chans)
    {
        c.anaRing.assign (kMaxN, 0.0f);
        c.dryRing.assign (kMaxN, 0.0f);
        c.dryIn.assign (kMaxN, 0.0f);
        c.power.assign (kMaxBins, 0.0f);
        c.levelDb.assign (kMaxBins, -120.0f);
        c.prevLevelDb.assign (kMaxBins, -120.0f);
        c.gr.assign (kMaxBins, 0.0f);
        c.gain.assign (kMaxBins, 1.0f);
    }

    refHalfWidth.assign (kMaxBins, 2);
    smoothHalfWidth.assign (kMaxBins, 1);
    for (auto* v : { &kneeWidth, &hardRelax, &attackCoef, &releaseCoef, &sensitivity, &rangeW, &tmpA, &tmpB, &linkedDb })
        v->assign (kMaxBins, 0.0f);
    prefix.assign (kMaxBins + 1, 0.0);

    refRing.assign (kMaxN, 0.0f);
    for (auto* v : { &refPower, &longTermDb, &refLongTermDb, &autoDb, &autoTarget })
        v->assign (kMaxBins, 0.0f);
    thirdOctHalfWidth.assign (kMaxBins, 1);
    octHalfWidth.assign (kMaxBins, 1);

    configured = false;
    configure (hushOrderFor (1, sampleRate), HushPhase::Standard);
}

void HushEngine::configure (int newOrder, HushPhase newPhase) noexcept
{
    order = newOrder;
    n = 1 << order;
    hop = n / 4;
    numBins = n / 2 + 1;
    phase = newPhase;

    fir.configure (order, phase == HushPhase::Linear, n / 2 - n / 8);
    latency = phase == HushPhase::ZeroLatency ? 0 : fir.getLatency();

    double sum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        window[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * pi * i / n);
        sum += window[(size_t) i];
    }
    levelCalib = (float) (2.0 / sum);       // full-scale sine reads 0 dB in its bin

    for (int k = 0; k < numBins; ++k)
        binFreq[(size_t) k] = (float) (k * sampleRate / n);

    hopSeconds = (float) (hop / sampleRate);

    for (int k = 0; k < numBins; ++k)
    {
        const float third = (std::exp2 (1.0f / 6.0f) - std::exp2 (-1.0f / 6.0f)) * 0.5f;
        const float oct   = (std::exp2 (0.5f) - std::exp2 (-0.5f)) * 0.5f;
        thirdOctHalfWidth[(size_t) k] = std::clamp ((int) (k * third + 0.5f), 1, numBins / 4);
        octHalfWidth[(size_t) k]      = std::clamp ((int) (k * oct + 0.5f), 2, numBins / 4);
    }

    // Zero-latency bell bank: log-spaced, Q matched to the spacing.
    const double fmin = 20.0, fmax = std::min (20000.0, 0.42 * sampleRate);
    const double ratio = std::pow (fmax / fmin, 1.0 / (kNumBells - 1));
    const double bw = std::log2 (ratio);
    const double q = std::sqrt (std::pow (2.0, bw)) / (std::pow (2.0, bw) - 1.0);
    const double binHz = sampleRate / n;

    for (auto& c : chans)
        for (int b = 0; b < kNumBells; ++b)
        {
            auto& bell = c.bells[(size_t) b];
            const double fc = fmin * std::pow (ratio, b);
            bell.g = (float) std::tan (pi * fc / sampleRate);
            bell.q = (float) q;
            bell.binLo = std::clamp ((int) std::floor (fc / std::sqrt (ratio) / binHz), 1, numBins - 1);
            bell.binHi = std::clamp ((int) std::ceil  (fc * std::sqrt (ratio) / binHz), bell.binLo, numBins - 1);
        }

    tableKey.detail = -1.0f;   // force table rebuild
    configured = true;
    reset();
}

void HushEngine::reset() noexcept
{
    anaPos = hopPos = bellCounter = dryPos = refPos = 0;
    fir.reset();
    longTermValid = refLongTermValid = false;
    autoMaxAbs = 0.0f;
    if (! autoDb.empty())
    {
        FVO::clear (autoDb.data(), kMaxBins);
        FVO::clear (refRing.data(), kMaxN);
    }

    for (auto& c : chans)
    {
        if (c.anaRing.empty())
            continue;
        FVO::clear (c.anaRing.data(), kMaxN);
        FVO::clear (c.dryRing.data(), kMaxN);
        FVO::fill (c.levelDb.data(), -120.0f, kMaxBins);
        FVO::fill (c.prevLevelDb.data(), -120.0f, kMaxBins);
        FVO::clear (c.gr.data(), kMaxBins);
        FVO::fill (c.gain.data(), 1.0f, kMaxBins);
        c.unity = true;
        c.fluxAvg = c.onset = 0.0f;
        mixCur = 1.0f;
        for (auto& b : c.bells)
        {
            b.ic1 = b.ic2 = b.curDb = b.targetDb = b.stepDb = b.m1 = 0.0f;
            b.idle = true;
        }
    }
}

//==============================================================================
void HushEngine::updateTables (const HushSettings& s) noexcept
{
    TableKey key;
    key.detail = s.detail;          key.detailTilt = s.detailTilt;
    key.attackMs = s.attackMs;      key.releaseMs = s.releaseMs;
    key.attackTilt = s.attackTilt;  key.releaseTilt = s.releaseTilt;
    key.lowCut = s.lowCut;          key.highCut = s.highCut;
    key.sens = s.sens;

    if (key == tableKey)
        return;
    tableKey = key;

    const float binHz = (float) (sampleRate / n);
    const int maxHw = std::max (2, numBins / 4);

    auto timeFactor = [] (float f, float tilt)
    {
        return std::clamp (std::pow (f / 1000.0f, -tilt * 0.5f), 0.25f, 4.0f);
    };

    for (int k = 0; k < numBins; ++k)
    {
        const float f = std::max (binFreq[(size_t) k], 10.0f);
        const float oct = std::log2 (f / 1000.0f);

        // Detail: per-bin selectivity (reference-curve smoothing width) and knee sharpness.
        const float d = std::clamp (s.detail + s.detailTilt * 0.12f * oct, 0.0f, 1.0f);
        const float bwOct = 1.2f * std::pow (0.08f / 1.2f, d);
        float widthHz = f * (std::exp2 (bwOct * 0.5f) - std::exp2 (-bwOct * 0.5f));
        const float erb = 24.7f * (4.37f * f / 1000.0f + 1.0f);
        widthHz = std::max (widthHz, erb * (2.0f - 1.4f * d));
        refHalfWidth[(size_t) k] = std::clamp ((int) (widthHz / (2.0f * binHz) + 0.5f), 2, maxHw);
        smoothHalfWidth[(size_t) k] = std::clamp ((int) (k * 0.012f), 1, 48);

        kneeWidth[(size_t) k] = 9.0f - 6.0f * d;
        hardRelax[(size_t) k] = 24.0f - 21.0f * d;

        const float att = std::max (0.01f, s.attackMs  * timeFactor (f, s.attackTilt))  * 0.001f;
        const float rel = std::max (0.5f,  s.releaseMs * timeFactor (f, s.releaseTilt)) * 0.001f;
        attackCoef[(size_t) k]  = std::exp (-hopSeconds / att);
        releaseCoef[(size_t) k] = std::exp (-hopSeconds / rel);

        float sensDb = 0.0f;
        for (auto& b : s.sens)
            sensDb += sensBandDb (b, f);
        sensitivity[(size_t) k] = sensDb;

        rangeW[(size_t) k] = k == 0 ? 0.0f : rangeWeight (f, s.lowCut, s.highCut);
    }
}

void HushEngine::boxMean (const float* in, float* out, const int* halfWidth) noexcept
{
    prefix[0] = 0.0;
    for (int k = 0; k < numBins; ++k)
        prefix[(size_t) k + 1] = prefix[(size_t) k] + in[k];

    for (int k = 0; k < numBins; ++k)
    {
        const int lo = std::max (0, k - halfWidth[k]);
        const int hi = std::min (numBins - 1, k + halfWidth[k]);
        out[k] = (float) ((prefix[(size_t) hi + 1] - prefix[(size_t) lo]) / (hi - lo + 1));
    }
}

//==============================================================================
void HushEngine::process (float* const* audio, const float* const* detect,
                          int numChannels, int numSamples, const HushSettings& s,
                          const float* reference) noexcept
{
    haveReference = reference != nullptr;

    numChannels = std::clamp (numChannels, 1, kMaxChannels);
    numCh = numChannels;

    const int wantedOrder = hushOrderFor (s.quality, sampleRate);
    if (! configured || wantedOrder != order || s.phase != phase)
        configure (wantedOrder, s.phase);

    updateTables (s);

    const bool zl = phase == HushPhase::ZeroLatency;
    const float mixTarget = std::clamp (s.mix, 0.0f, 1.0f);
    const float mixStep = 1.0f - std::exp (-1.0f / (0.02f * (float) sampleRate));

    int done = 0;
    while (done < numSamples)
    {
        int chunk = std::min (numSamples - done, hop - hopPos);
        if (zl)
            chunk = std::min (chunk, bellUpdateInterval - bellCounter);

        std::array<float*, kMaxChannels> io {};
        for (int c = 0; c < numChannels; ++c)
        {
            auto& ch = chans[(size_t) c];
            const float* d = detect[c] + done;
            io[(size_t) c] = audio[c] + done;

            for (int i = 0; i < chunk; ++i)
                ch.anaRing[(size_t) ((anaPos + i) & ringMask)] = d[i];
            FVO::copy (ch.dryIn.data(), io[(size_t) c], chunk);
        }
        anaPos = (anaPos + chunk) & ringMask;

        if (reference != nullptr)
        {
            for (int i = 0; i < chunk; ++i)
                refRing[(size_t) ((refPos + i) & ringMask)] = reference[done + i];
            refPos = (refPos + chunk) & ringMask;
        }

        if (zl)
        {
            for (int c = 0; c < numChannels; ++c)
                processBells (c, io[(size_t) c], chunk);

            bellCounter += chunk;
            if (bellCounter == bellUpdateInterval)
            {
                bellCounter = 0;
                for (int c = 0; c < numChannels; ++c)
                    advanceBells (c, bellUpdateInterval);
            }
        }
        else
        {
            fir.process (io.data(), numChannels, chunk);
        }

        // latency-compensated dry path for mix / delta
        for (int c = 0; c < numChannels; ++c)
        {
            auto& ch = chans[(size_t) c];
            float* x = io[(size_t) c];
            float m = mixCur;
            for (int i = 0; i < chunk; ++i)
            {
                const int wp = (dryPos + i) & ringMask;
                ch.dryRing[(size_t) wp] = ch.dryIn[(size_t) i];
                const float dry = ch.dryRing[(size_t) ((wp - latency) & ringMask)];
                m += (mixTarget - m) * mixStep;
                x[i] = s.delta ? dry - x[i] : dry + m * (x[i] - dry);
            }
            if (c == numChannels - 1)
                mixCur = m;
        }
        dryPos = (dryPos + chunk) & ringMask;

        hopPos += chunk;
        done += chunk;

        if (hopPos == hop)
        {
            hopPos = 0;
            runHop (s);
        }
    }
}

//==============================================================================
void HushEngine::runHop (const HushSettings& s) noexcept
{
    for (int c = 0; c < numCh; ++c)
        analyse (c);

    if (numCh == 2)
        for (int k = 0; k < numBins; ++k)
            linkedDb[(size_t) k] = 10.0f * std::log10 (0.5f * (chans[0].power[(size_t) k] + chans[1].power[(size_t) k]) + 1.0e-24f);

    const float link = numCh == 2 ? std::clamp (s.link, 0.0f, 1.0f) : 0.0f;

    if (s.autoEq)
        updateAutoEq (s);
    else if (autoMaxAbs > 0.0f)
    {
        FVO::clear (autoDb.data(), numBins);
        autoMaxAbs = 0.0f;
        longTermValid = refLongTermValid = false;
    }

    for (int c = 0; c < numCh; ++c)
    {
        auto& ch = chans[(size_t) c];
        for (int k = 0; k < numBins; ++k)
        {
            const float own = 10.0f * std::log10 (ch.power[(size_t) k] + 1.0e-24f);
            ch.levelDb[(size_t) k] = own + link * (linkedDb[(size_t) k] - own);
        }

        if (s.active[c] && s.resonanceOn)
        {
            detectTransient (c);
            computeMask (c, s);
        }
        else
        {
            FVO::clear (ch.gr.data(), numBins);
            FVO::fill (ch.gain.data(), 1.0f, numBins);
            ch.unity = true;
        }

        // Auto EQ correction is applied to every channel on top of the resonance mask
        if (autoMaxAbs > 0.01f)
        {
            for (int k = 0; k < numBins; ++k)
                ch.gain[(size_t) k] = dbToGain (autoDb[(size_t) k] - ch.gr[(size_t) k]);
            ch.unity = false;
        }

        if (phase == HushPhase::ZeroLatency)
        {
            updateBellTargets (c);
        }
        else
        {
            FVO::copy (fir.gains (c), ch.gain.data(), numBins);
            fir.setUnity (c, ch.unity);
        }
    }

    if (phase != HushPhase::ZeroLatency)
        fir.runHop (numCh);

    publishDisplay (numCh, s);
}

void HushEngine::analyse (int c) noexcept
{
    auto& ch = chans[(size_t) c];
    float* buf = fir.scratch();
    const int start = (anaPos - n) & ringMask;

    for (int i = 0; i < n; ++i)
        buf[i] = ch.anaRing[(size_t) ((start + i) & ringMask)];
    FVO::multiply (buf, window.data(), n);
    FVO::clear (buf + n, n);

    fir.getFft().performRealOnlyForwardTransform (buf, true);

    const float cal2 = levelCalib * levelCalib;
    for (int k = 0; k < numBins; ++k)
    {
        const float re = buf[2 * k], im = buf[2 * k + 1];
        ch.power[(size_t) k] = (re * re + im * im) * cal2;
    }
}

void HushEngine::detectTransient (int c) noexcept
{
    auto& ch = chans[(size_t) c];
    const float binHz = (float) (sampleRate / n);
    const int k0 = std::max (1, (int) (40.0f / binHz));
    const int k1 = std::min (numBins - 1, (int) (12000.0f / binHz));

    float flux = 0.0f;
    for (int k = k0; k <= k1; ++k)
        flux += std::max (0.0f, ch.levelDb[(size_t) k] - ch.prevLevelDb[(size_t) k]);
    flux /= (float) std::max (1, k1 - k0 + 1);
    FVO::copy (ch.prevLevelDb.data(), ch.levelDb.data(), numBins);

    const float avgCoef = std::exp (-hopSeconds / 0.3f);
    ch.fluxAvg = avgCoef * ch.fluxAvg + (1.0f - avgCoef) * flux;
    const float raw = std::clamp ((flux - 1.5f * ch.fluxAvg - 1.0f) / 4.0f, 0.0f, 1.0f);
    ch.onset = std::max (raw, ch.onset * std::exp (-hopSeconds / 0.08f));
}

void HushEngine::computeMask (int c, const HushSettings& s) noexcept
{
    auto& ch = chans[(size_t) c];
    const float* L = ch.levelDb.data();
    float* ref = tmpA.data();
    float* work = tmpB.data();

    // robust reference envelope: smooth, clip peaks to the first estimate, smooth again
    boxMean (L, ref, refHalfWidth.data());
    for (int k = 0; k < numBins; ++k)
        work[k] = std::min (L[k], ref[k] + 2.0f);
    boxMean (work, ref, refHalfWidth.data());

    const float depthScale = std::clamp (s.depthDb, 0.0f, 20.0f) / 12.0f;
    const float transientScale = s.transientAware ? 1.0f - std::clamp (s.transientAmount, 0.0f, 1.0f) * ch.onset : 1.0f;
    const float scale = depthScale * transientScale;
    const float maxCut = std::clamp (s.maxCutDb, 0.0f, 24.0f);
    const bool soft = s.mode == DetectMode::Soft;

    for (int k = 0; k < numBins; ++k)
    {
        const float l = L[k];
        float e;
        if (l < -110.0f)
            e = -100.0f;
        else if (soft)
            e = l - ref[k] - 1.5f;
        else
            e = std::min (l - s.thresholdDb, l - ref[k] + hardRelax[(size_t) k]);

        e += sensitivity[(size_t) k];

        const float w = kneeWidth[(size_t) k];
        float y;
        if (e <= -0.5f * w)      y = 0.0f;
        else if (e >= 0.5f * w)  y = e;
        else                     { const float t = e + 0.5f * w; y = t * t / (2.0f * w); }

        work[k] = std::min (y * scale, maxCut) * rangeW[(size_t) k];
    }

    // smooth the target across frequency, then per-bin ballistics (time smoothing)
    boxMean (work, ref, smoothHalfWidth.data());

    float maxGr = 0.0f;
    for (int k = 0; k < numBins; ++k)
    {
        const float target = ref[k];
        float g = ch.gr[(size_t) k];
        const float coef = target > g ? attackCoef[(size_t) k] : releaseCoef[(size_t) k];
        g = target + coef * (g - target);
        if (g < 1.0e-5f) g = 0.0f;
        ch.gr[(size_t) k] = g;
        maxGr = std::max (maxGr, g);
        ch.gain[(size_t) k] = dbToGain (-g);
    }

    ch.unity = maxGr < 5.0e-4f;
}

//==============================================================================
void HushEngine::updateBellTargets (int c) noexcept
{
    auto& ch = chans[(size_t) c];
    for (auto& b : ch.bells)
    {
        float sum = 0.0f, mx = 0.0f;
        for (int k = b.binLo; k <= b.binHi; ++k)
        {
            sum += ch.gr[(size_t) k];
            mx = std::max (mx, ch.gr[(size_t) k]);
        }
        const float count = (float) (b.binHi - b.binLo + 1);
        const float mean = sum / count;
        float autoMean = 0.0f;
        if (autoMaxAbs > 0.01f)
        {
            for (int k = b.binLo; k <= b.binHi; ++k)
                autoMean += autoDb[(size_t) k];
            autoMean /= count;
        }
        b.targetDb = (0.5f * mean + 0.5f * mx - autoMean) * bellCompensation;
        b.stepDb = (b.targetDb - b.curDb) / (float) hop;
    }
}

void HushEngine::advanceBells (int c, int samples) noexcept
{
    auto& ch = chans[(size_t) c];
    for (auto& b : ch.bells)
    {
        if (b.stepDb != 0.0f)
        {
            b.curDb += b.stepDb * (float) samples;
            if ((b.stepDb > 0.0f && b.curDb >= b.targetDb) || (b.stepDb < 0.0f && b.curDb <= b.targetDb))
            {
                b.curDb = b.targetDb;
                b.stepDb = 0.0f;
            }
        }

        if (std::abs (b.curDb) < 1.0e-4f && std::abs (b.targetDb) < 1.0e-4f)
        {
            b.idle = true;
            b.ic1 = b.ic2 = b.m1 = 0.0f;
            continue;
        }

        b.idle = false;
        const float A = std::exp (-b.curDb * 0.05756462732f);   // 10^(-dB/40)
        const float k = 1.0f / (b.q * A);
        b.a1 = 1.0f / (1.0f + b.g * (b.g + k));
        b.a2 = b.g * b.a1;
        b.a3 = b.g * b.a2;
        b.m1 = k * (A * A - 1.0f);
    }
}

void HushEngine::processBells (int c, float* x, int numSamples) noexcept
{
    auto& ch = chans[(size_t) c];

    // Collect the active bells once per chunk (chunks are <= 16 samples).
    std::array<Bell*, kNumBells> active {};
    int numActive = 0;
    for (auto& b : ch.bells)
        if (! b.idle)
            active[(size_t) numActive++] = &b;

    if (numActive == 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        float v0 = x[i];
        for (int j = 0; j < numActive; ++j)
        {
            Bell& b = *active[(size_t) j];
            const float v3 = v0 - b.ic2;
            const float v1 = b.a1 * b.ic1 + b.a2 * v3;
            const float v2 = b.ic2 + b.a2 * b.ic1 + b.a3 * v3;
            b.ic1 = 2.0f * v1 - b.ic1;
            b.ic2 = 2.0f * v2 - b.ic2;
            v0 += b.m1 * v1;
        }
        x[i] = v0;
    }
}

void HushEngine::publishDisplay (int numChannels, const HushSettings& s) noexcept
{
    auto& f = display.beginWrite();
    f.numBins = numBins;
    f.sampleRate = sampleRate;

    FVO::clear (f.reductionDb.data(), numBins);
    for (int c = 0; c < numChannels; ++c)
        if (s.active[c])
            FVO::max (f.reductionDb.data(), f.reductionDb.data(), chans[(size_t) c].gr.data(), numBins);

    f.autoEqActive = autoMaxAbs > 0.01f;
    if (f.autoEqActive)
        FVO::copy (f.autoEqDb.data(), autoDb.data(), numBins);
    display.endWrite();
}

//==============================================================================
float autoEqTargetDb (int profile, float f) noexcept
{
    const float oct = std::log2 (std::max (f, 1.0f) / 1000.0f);
    auto bell = [f] (float fc, float g, float bw) { const float o = std::log2 (f / fc) / (0.5f * bw); return g * std::exp (-0.5f * o * o); };
    auto lowRoll = [f] (float fr) { return f < fr ? -12.0f * std::log2 (fr / std::max (f, 1.0f)) : 0.0f; };

    switch (profile)
    {
        case 1:  return -5.5f * oct + bell (120.0f, 1.0f, 1.5f) + lowRoll (30.0f);                                     // Warm
        case 2:  return -3.5f * oct + bell (10000.0f, 1.5f, 2.0f) + lowRoll (30.0f);                                   // Bright
        case 3:  return -4.0f * oct + bell (250.0f, -2.0f, 1.0f) + bell (3000.0f, 2.0f, 1.5f) + lowRoll (90.0f);       // Vocal
        case 4:  return -3.8f * oct + bell (60.0f, 2.0f, 1.0f) + bell (400.0f, -2.0f, 1.0f) + bell (5000.0f, 1.5f, 1.5f) + lowRoll (35.0f); // Drums
        case 5:  return -6.0f * oct + bell (800.0f, 1.0f, 1.5f) + lowRoll (35.0f);                                     // Bass
        case 6:  return -4.5f * oct + bell (180.0f, 1.0f, 1.0f) + bell (500.0f, -1.5f, 1.0f) + bell (2000.0f, 1.5f, 1.2f) + lowRoll (85.0f); // Guitar
        case 7:  return -4.5f * oct + bell (150.0f, -1.0f, 1.0f) + bell (4000.0f, 1.0f, 2.0f) + lowRoll (40.0f);       // Keys
        default: return -4.5f * oct + lowRoll (30.0f);                                                                 // Balanced
    }
}

void HushEngine::analyseReference() noexcept
{
    float* buf = fir.scratch();
    const int start = (refPos - n) & ringMask;
    for (int i = 0; i < n; ++i)
        buf[i] = refRing[(size_t) ((start + i) & ringMask)];
    FVO::multiply (buf, window.data(), n);
    FVO::clear (buf + n, n);
    fir.getFft().performRealOnlyForwardTransform (buf, true);

    const float cal2 = levelCalib * levelCalib;
    for (int k = 0; k < numBins; ++k)
    {
        const float re = buf[2 * k], im = buf[2 * k + 1];
        refPower[(size_t) k] = 10.0f * std::log10 ((re * re + im * im) * cal2 + 1.0e-24f);
    }
}

void HushEngine::updateAutoEq (const HushSettings& s) noexcept
{
    const float binHz = (float) (sampleRate / n);
    const int k100 = std::max (1, (int) (100.0f / binHz)), k10k = std::min (numBins - 1, (int) (10000.0f / binHz));
    const float learn = std::exp (-hopSeconds / std::max (0.5f, s.autoSpeedSec));

    // 1) learn the long-term spectrum of the programme (gated, so silence doesn't drag it down)
    auto learnInto = [&] (const float* levelDb, std::vector<float>& lt, bool& valid)
    {
        double meanPow = 0.0;
        for (int k = k100; k <= k10k; ++k)
            meanPow += std::pow (10.0, levelDb[k] * 0.1);
        meanPow /= std::max (1, k10k - k100 + 1);
        if (10.0 * std::log10 (meanPow + 1.0e-24) < -75.0)
            return;
        if (! valid) { FVO::copy (lt.data(), levelDb, numBins); valid = true; return; }
        for (int k = 0; k < numBins; ++k)
            lt[(size_t) k] += (1.0f - learn) * (levelDb[k] - lt[(size_t) k]);
    };

    float* mono = tmpA.data();
    for (int k = 0; k < numBins; ++k)
        mono[k] = numCh == 2 ? linkedDb[(size_t) k] : 10.0f * std::log10 (chans[0].power[(size_t) k] + 1.0e-24f);
    learnInto (mono, longTermDb, longTermValid);

    const bool match = s.autoProfile == kAutoMatchProfile;
    if (match && haveReference)
    {
        analyseReference();
        learnInto (refPower.data(), refLongTermDb, refLongTermValid);
    }

    const bool ready = longTermValid && (! match || refLongTermValid);
    float* corr = tmpB.data();

    if (ready)
    {
        // 2) broad (1/3 octave) programme spectrum and target
        float* S = tmpA.data();
        boxMean (longTermDb.data(), S, thirdOctHalfWidth.data());
        if (match)
            boxMean (refLongTermDb.data(), autoTarget.data(), thirdOctHalfWidth.data());
        else
            for (int k = 0; k < numBins; ++k)
                autoTarget[(size_t) k] = autoEqTargetDb (s.autoProfile, std::max (binFreq[(size_t) k], 10.0f));

        // 3) compare shapes only (level-independent): remove log-frequency weighted means
        double ws = 0, ms = 0, mt = 0;
        for (int k = k100; k <= k10k; ++k)
        {
            const double w = 1.0 / k;
            ws += w; ms += w * S[k]; mt += w * autoTarget[(size_t) k];
        }
        ms /= ws; mt /= ws;
        for (int k = 0; k < numBins; ++k)
            S[k] = (autoTarget[(size_t) k] - (float) mt) - (S[k] - (float) ms);

        // 4) keep it broad and musical: 1-octave smoothing, amount, limits, range fade
        boxMean (S, corr, octHalfWidth.data());
        const float amount = std::clamp (s.autoAmount, 0.0f, 1.0f);
        const float maxDb = std::clamp (s.autoMaxDb, 0.0f, 12.0f);
        for (int k = 0; k < numBins; ++k)
            corr[k] = std::clamp (corr[k] * amount, -maxDb, maxDb) * (k == 0 ? 0.0f : rangeWeight (binFreq[(size_t) k], 30.0f, 16000.0f));
    }
    else
    {
        FVO::clear (corr, numBins);
    }

    // 5) glide towards the new correction (no zipper / pumping)
    const float glide = 1.0f - std::exp (-hopSeconds / 0.5f);
    float mx = 0.0f;
    for (int k = 0; k < numBins; ++k)
    {
        autoDb[(size_t) k] += glide * (corr[k] - autoDb[(size_t) k]);
        mx = std::max (mx, std::abs (autoDb[(size_t) k]));
    }
    autoMaxAbs = mx;
}

} // namespace dg

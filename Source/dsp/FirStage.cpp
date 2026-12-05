// Prism EQ — Dead Gold Plugins
#include "FirStage.h"
#include <cstring>

namespace dg
{
using FVO = juce::FloatVectorOperations;

FirStage::FirStage()
{
    for (int o = kMinOrder; o <= kMaxOrder; ++o)
        ffts[(size_t) (o - kMinOrder)] = std::make_unique<juce::dsp::FFT> (o);
    fft = ffts[0].get();
}

void FirStage::prepare (int maxChannels)
{
    juce::ignoreUnused (maxChannels);
    fftBuf.assign (2 * kMaxN, 0.0f);
    fftBufB.assign (2 * kMaxN, 0.0f);
    firWindow.assign (kMaxN / 2, 0.0f);

    for (auto& c : chans)
    {
        c.ring.assign (kMaxN, 0.0f);
        c.acc.assign (kMaxN, 0.0f);
        c.filter.assign (kMaxN + 2, 0.0f);
        c.gain.assign (kMaxBins, 1.0f);
        c.lastGain.assign (kMaxBins, 1.0f);
    }

    configure (order, linear, lookahead);
}

void FirStage::configure (int newOrder, bool linearPhase, int lookaheadSamples) noexcept
{
    order     = std::clamp (newOrder, kMinOrder, kMaxOrder);
    n         = 1 << order;
    hop       = n / 4;
    firLength = n / 2;
    linear    = linearPhase;
    lookahead = std::clamp (lookaheadSamples, 0, n / 2);
    fft       = ffts[(size_t) (order - kMinOrder)].get();

    if (linear)
    {
        // Periodic Hann of length L: exactly 1.0 at the centre tap, so a flat response is a pure delay.
        for (int i = 0; i < firLength; ++i)
            firWindow[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * pi * i / firLength);
    }
    else
    {
        // Minimum-phase: flat over the first 3/4, half-Hann fade over the last quarter.
        const int fadeStart = firLength * 3 / 4, fadeLen = firLength - fadeStart;
        for (int i = 0; i < firLength; ++i)
            firWindow[(size_t) i] = i < fadeStart ? 1.0f
                                  : 0.5f + 0.5f * (float) std::cos (pi * (i - fadeStart) / fadeLen);
    }

    reset();
}

void FirStage::reset() noexcept
{
    writePos = 0;
    hopPos = 0;
    for (auto& c : chans)
    {
        if (c.ring.empty())
            continue;
        FVO::clear (c.ring.data(), kMaxN);
        FVO::clear (c.acc.data(), kMaxN);
        FVO::fill (c.gain.data(), 1.0f, kMaxBins);
        c.unity = c.lastUnity = true;
        c.filterValid = false;
    }
}

void FirStage::process (float* const* io, int numChannels, int numSamples) noexcept
{
    jassert (numSamples <= samplesToHop());

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = chans[(size_t) ch];
        float* x = io[ch];
        int wp = writePos;
        const float* out = c.acc.data() + hopPos;

        for (int i = 0; i < numSamples; ++i)
        {
            c.ring[(size_t) wp] = x[i];
            x[i] = out[i];
            wp = (wp + 1) & ringMask;
        }
    }

    writePos = (writePos + numSamples) & ringMask;
    hopPos += numSamples;
}

void FirStage::runHop (int numChannels) noexcept
{
    const int nb = getNumBins();

    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& c = chans[(size_t) ch];

        // drop the block that was just emitted
        std::memmove (c.acc.data(), c.acc.data() + hop, sizeof (float) * (size_t) (n - hop));
        FVO::clear (c.acc.data() + (n - hop), hop);

        const bool changed = c.unity != c.lastUnity || ! c.filterValid
                          || (! c.unity && std::memcmp (c.gain.data(), c.lastGain.data(), sizeof (float) * (size_t) nb) != 0);

        if (c.unity)
        {
            // Flat response: exact pure delay, no FFT work.
            const int start = (writePos - lookahead - hop) & ringMask;
            const int offset = linear ? firLength / 2 : 0;
            for (int i = 0; i < hop; ++i)
                c.acc[(size_t) (offset + i)] += c.ring[(size_t) ((start + i) & ringMask)];
            c.filterValid = true;
        }
        else
        {
            if (changed)
                buildFilter (c);
            convolveBlock (c);
        }

        if (changed)
        {
            FVO::copy (c.lastGain.data(), c.gain.data(), nb);
            c.lastUnity = c.unity;
        }
    }

    hopPos = 0;
}

void FirStage::buildFilter (Channel& c) noexcept
{
    const int nb = getNumBins();
    float* buf = fftBuf.data();

    if (linear)
    {
        // zero-phase impulse response of the requested magnitude
        for (int k = 0; k < nb; ++k) { buf[2 * k] = c.gain[(size_t) k]; buf[2 * k + 1] = 0.0f; }
        fft->performRealOnlyInverseTransform (buf);

        // centre it at L/2, window to L taps, zero-pad to N
        float* fir = fftBufB.data();
        const int half = firLength / 2;
        for (int i = 0; i < firLength; ++i)
            fir[i] = buf[(i - half) & (n - 1)] * firWindow[(size_t) i];
        FVO::clear (fir + firLength, 2 * n - firLength);
        fft->performRealOnlyForwardTransform (fir, true);
        FVO::copy (c.filter.data(), fir, 2 * nb);
    }
    else
    {
        // Minimum phase via the real cepstrum (homomorphic method).
        for (int k = 0; k < nb; ++k)
        {
            buf[2 * k] = std::log (std::max (c.gain[(size_t) k], 1.0e-6f));
            buf[2 * k + 1] = 0.0f;
        }
        fft->performRealOnlyInverseTransform (buf);               // real cepstrum

        for (int i = 1; i < n / 2; ++i) buf[i] *= 2.0f;             // fold anti-causal part
        FVO::clear (buf + n / 2 + 1, 2 * n - (n / 2 + 1));
        fft->performRealOnlyForwardTransform (buf, true);          // complex log spectrum

        for (int k = 0; k < nb; ++k)
        {
            const float mag = std::exp (buf[2 * k]);
            const float ph  = buf[2 * k + 1];
            buf[2 * k]     = mag * std::cos (ph);
            buf[2 * k + 1] = mag * std::sin (ph);
        }
        fft->performRealOnlyInverseTransform (buf);               // minimum-phase impulse response

        FVO::multiply (buf, firWindow.data(), firLength);
        FVO::clear (buf + firLength, 2 * n - firLength);
        fft->performRealOnlyForwardTransform (buf, true);
        FVO::copy (c.filter.data(), buf, 2 * nb);
    }

    c.filterValid = true;
}

void FirStage::convolveBlock (Channel& c) noexcept
{
    const int nb = getNumBins();
    float* buf = fftBuf.data();

    const int start = (writePos - lookahead - hop) & ringMask;
    for (int i = 0; i < hop; ++i)
        buf[i] = c.ring[(size_t) ((start + i) & ringMask)];
    FVO::clear (buf + hop, 2 * n - hop);

    fft->performRealOnlyForwardTransform (buf, true);

    const float* h = c.filter.data();
    for (int k = 0; k < nb; ++k)
    {
        const float xr = buf[2 * k], xi = buf[2 * k + 1];
        const float hr = h[2 * k],   hi = h[2 * k + 1];
        buf[2 * k]     = xr * hr - xi * hi;
        buf[2 * k + 1] = xr * hi + xi * hr;
    }

    fft->performRealOnlyInverseTransform (buf);
    FVO::add (c.acc.data(), buf, hop + firLength - 1);
}

} // namespace dg

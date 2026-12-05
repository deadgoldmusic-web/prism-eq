// Prism EQ — Dead Gold Plugins
// Time-varying FIR filter stage. Every hop (N/4 samples) the owner supplies a magnitude response
// (one gain per FFT bin); the stage turns it into a linear-phase or minimum-phase FIR of length N/2
// and applies it to the audio with FFT overlap-add block convolution (no circular aliasing:
// hop + firLength - 1 <= N). Used by the linear-phase EQ and by the Hush resonance engine.
#pragma once

#include "Common.h"
#include <juce_dsp/juce_dsp.h>
#include <vector>

namespace dg
{

class FirStage
{
public:
    FirStage();

    /** Allocates everything. Call from prepareToPlay (not real-time). */
    void prepare (int maxChannels);

    /** Real-time safe: switches FFT size / phase type without allocating, and resets state. */
    void configure (int order, bool linearPhase, int lookaheadSamples) noexcept;
    void reset() noexcept;

    int getLatency() const noexcept      { return firStageLatency (order, linear, lookahead); }
    int getOrder() const noexcept        { return order; }
    int getSize() const noexcept         { return n; }
    int getHop() const noexcept          { return hop; }
    int getNumBins() const noexcept      { return n / 2 + 1; }
    bool isLinearPhase() const noexcept  { return linear; }

    /** Samples that can be processed before the next hop must be run. */
    int samplesToHop() const noexcept    { return hop - hopPos; }
    bool hopReady() const noexcept       { return hopPos == hop; }

    /** Processes up to samplesToHop() samples in place. */
    void process (float* const* io, int numChannels, int numSamples) noexcept;

    /** Per-channel magnitude response to use for the next hop (getNumBins() values). */
    float* gains (int channel) noexcept  { return chans[(size_t) channel].gain.data(); }
    void setUnity (int channel, bool isUnity) noexcept { chans[(size_t) channel].unity = isUnity; }

    /** Builds filters from gains() where they changed and convolves the pending block. */
    void runHop (int numChannels) noexcept;

    /** Shared FFT of the current size, usable by the owner for analysis on the audio thread. */
    const juce::dsp::FFT& getFft() const noexcept { return *fft; }
    float* scratch() noexcept { return fftBufB.data(); }   // 2 * kMaxN floats, free between calls

private:
    struct Channel
    {
        std::vector<float> ring, acc, filter, gain, lastGain;
        bool unity = true, lastUnity = true, filterValid = false;
    };

    void buildFilter (Channel&) noexcept;
    void convolveBlock (Channel&) noexcept;

    std::array<std::unique_ptr<juce::dsp::FFT>, kMaxOrder - kMinOrder + 1> ffts;
    const juce::dsp::FFT* fft = nullptr;

    int order = 11, n = 2048, hop = 512, firLength = 1024, lookahead = 0;
    bool linear = true;
    int writePos = 0, hopPos = 0;
    static constexpr int ringMask = kMaxN - 1;

    std::vector<float> fftBuf, fftBufB, firWindow;
    std::array<Channel, kMaxChannels> chans;
};

} // namespace dg

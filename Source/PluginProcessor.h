// Prism EQ — Dead Gold Plugins
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Parameters.h"
#include "dsp/EqEngine.h"
#include "dsp/HushEngine.h"

namespace dg
{

/** Single-producer/single-consumer sample FIFO feeding the analyzer (audio thread -> UI). */
class AnalyzerFifo
{
public:
    AnalyzerFifo() : fifo (size) { buffer.resize ((size_t) size); }

    void push (const float* data, int n) noexcept
    {
        const auto scope = fifo.write (std::min (n, fifo.getFreeSpace()));
        if (scope.blockSize1 > 0) std::copy (data, data + scope.blockSize1, buffer.begin() + scope.startIndex1);
        if (scope.blockSize2 > 0) std::copy (data + scope.blockSize1, data + scope.blockSize1 + scope.blockSize2, buffer.begin() + scope.startIndex2);
    }

    int pull (float* dest, int maxN) noexcept
    {
        const auto scope = fifo.read (std::min (maxN, fifo.getNumReady()));
        if (scope.blockSize1 > 0) std::copy (buffer.begin() + scope.startIndex1, buffer.begin() + scope.startIndex1 + scope.blockSize1, dest);
        if (scope.blockSize2 > 0) std::copy (buffer.begin() + scope.startIndex2, buffer.begin() + scope.startIndex2 + scope.blockSize2, dest + scope.blockSize1);
        return scope.blockSize1 + scope.blockSize2;
    }

private:
    static constexpr int size = 1 << 16;
    juce::AbstractFifo fifo;
    std::vector<float> buffer;
};

class PrismProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    PrismProcessor();
    ~PrismProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Prism EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void updateTrackProperties (const TrackProperties&) override;

    /** Role picked from the host's track name ("Master", "Vocal", "Bus"...); empty if none. */
    juce::String getDetectedRole() const { const juce::SpinLock::ScopedLockType l (trackLock); return detectedRole; }
    juce::String getTrackName() const { const juce::SpinLock::ScopedLockType l (trackLock); return trackName; }
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // ---- UI access ---------------------------------------------------------------------------
    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    juce::UndoManager& getUndoManager() noexcept           { return undo; }
    const ParamCache& getParams() const noexcept           { return *params; }
    AnalyzerFifo& preFifo() noexcept   { return pre; }
    AnalyzerFifo& postFifo() noexcept  { return post; }
    AnalyzerFifo& scFifo() noexcept    { return side; }
    DisplayBridge& hushDisplay() noexcept { return hush.getDisplay(); }
    float dynamicGainDb (int band) const noexcept { return eq.getDynamicGainDb (band); }
    double currentSampleRate() const noexcept { return sampleRateAtomic.load(); }
    float autoGainDb() const noexcept { return autoGain.load(); }
    float compGainReductionDb() const noexcept { return comp.getGainReductionDb(); }
    bool hasSidechain() const noexcept { return sidechainConnected.load(); }

    /** Latency the current parameters imply (used for reporting). */
    int computeLatency() const noexcept;

    // A/B compare (message thread)
    void selectAB (int slot);
    int currentAB() const noexcept { return abSlot; }
    void copyCurrentToOther();

    int uiWidth = 1180, uiHeight = 760;

private:
    void timerCallback() override;
    void updateAutoGain();
    void applyTrackRole();
    bool isPristine() const;

    juce::UndoManager undo { 30000, 30 };
    juce::AudioProcessorValueTreeState state;
    std::unique_ptr<ParamCache> params;
    juce::AudioParameterBool* bypassParam = nullptr;

    EqEngine eq;
    HushEngine hush;
    EqSettings eqSettings;
    HushSettings hushSettings;
    Compressor comp;
    CompSettings compSettings;

    AnalyzerFifo pre, post, side;

    // scratch (allocated in prepareToPlay)
    static constexpr int chunkSize = 1024;
    juce::AudioBuffer<float> dryBuf, scBuf, monoBuf, refBuf;
    std::array<std::vector<float>, kMaxChannels> bypassRing;
    int bypassPos = 0;
    static constexpr int bypassRingSize = 1 << 16;

    juce::SmoothedValue<float> outGainSm, panLSm, panRSm, bypassSm, phaseSm;

    std::atomic<float> autoGain { 0.0f };
    std::atomic<double> sampleRateAtomic { 48000.0 };
    std::atomic<bool> sidechainConnected { false };

    int currentProgram = 0;
    mutable juce::SpinLock trackLock;
    juce::String trackName, detectedRole;
    std::atomic<bool> trackChanged { false };
    int timerTicks = 0;
    int abSlot = 0;
    std::array<juce::ValueTree, 2> abStates;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismProcessor)
};

} // namespace dg

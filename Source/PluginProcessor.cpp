// Prism EQ — Dead Gold Plugins
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace dg
{
using namespace juce;
using FVO = FloatVectorOperations;

PrismProcessor::PrismProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", AudioChannelSet::stereo(), false)),
      state (*this, &undo, "PrismEQ", createParameterLayout())
{
    params = std::make_unique<ParamCache> (state);
    bypassParam = dynamic_cast<AudioParameterBool*> (state.getParameter (pid::bypass));
    startTimerHz (20);
}

PrismProcessor::~PrismProcessor() { stopTimer(); }

bool PrismProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out || (in != AudioChannelSet::mono() && in != AudioChannelSet::stereo()))
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != AudioChannelSet::mono() && sc != AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void PrismProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateAtomic = sampleRate;
    const int channels = std::min (kMaxChannels, getMainBusNumInputChannels());

    eq.prepare (sampleRate, std::max (1, channels));
    hush.prepare (sampleRate, std::max (1, channels));
    comp.prepare (sampleRate);
    refBuf.setSize (1, chunkSize);

    dryBuf.setSize (kMaxChannels, chunkSize);
    scBuf.setSize (kMaxChannels, chunkSize);
    monoBuf.setSize (1, chunkSize);
    for (auto& r : bypassRing)
        r.assign (bypassRingSize, 0.0f);
    bypassPos = 0;

    for (auto* s : { &outGainSm, &panLSm, &panRSm, &bypassSm, &phaseSm })
        s->reset (sampleRate, 0.03);
    outGainSm.setCurrentAndTargetValue (1.0f);
    panLSm.setCurrentAndTargetValue (1.0f);
    panRSm.setCurrentAndTargetValue (1.0f);
    phaseSm.setCurrentAndTargetValue (1.0f);
    bypassSm.setCurrentAndTargetValue (ParamCache::on (params->g().bypass) ? 1.0f : 0.0f);

    updateAutoGain();
    // wait ~0.5 s after creation so a saved session's state is restored first
    if (++timerTicks > 10 && trackChanged.exchange (false))
        applyTrackRole();
    setLatencySamples (computeLatency());
}

int PrismProcessor::computeLatency() const noexcept
{
    const auto& G = params->g();
    const double sr = sampleRateAtomic.load();
    const auto mode = ParamCache::v (G.eqMode) >= 0.5f ? EqMode::Linear : EqMode::ZeroLatency;
    int lat = EqEngine::latencyFor (mode, (int) ParamCache::v (G.eqRes), ParamCache::v (G.lookahead), sr);
    if (ParamCache::on (G.hOn) || ParamCache::on (G.aOn))
        lat += hushLatency ((int) ParamCache::v (G.hQuality), (HushPhase) std::clamp ((int) ParamCache::v (G.hPhase), 0, 2), sr);
    return lat;
}

void PrismProcessor::timerCallback()
{
    // message thread: keep the host's latency in sync with mode/quality changes
    const int lat = computeLatency();
    if (lat != getLatencySamples())
        setLatencySamples (lat);
    updateAutoGain();
}

void PrismProcessor::updateAutoGain()
{
    // loudness-weighted average of the static curve between 40 Hz and 12 kHz
    EqSettings s;
    params->readEq (s);
    double sum = 0.0, wsum = 0.0;
    for (double f = 40.0; f <= 12000.0; f *= 1.12)
    {
        double db = 0.0;
        for (auto& b : s.bands)
        {
            BandParams e = b;
            e.gainDb *= s.gainScale;
            e.q = effectiveQ (e.q, e.gainDb, s.proportionalQ);
            db += bandResponseDb (e, f);
        }
        const double w = (f > 200.0 && f < 5000.0) ? 1.5 : 1.0;
        sum += w * std::max (db, -30.0);
        wsum += w;
    }
    autoGain = (float) std::clamp (-sum / wsum, -24.0, 24.0);
}

//==============================================================================
void PrismProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, true, 0);
    const int numCh = std::min (kMaxChannels, main.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    for (int c = numCh; c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, numSamples);
    if (numCh == 0 || numSamples == 0)
        return;

    AudioBuffer<float> sc;
    int scCh = 0;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        sc = getBusBuffer (buffer, true, 1);
        scCh = std::min (kMaxChannels, sc.getNumChannels());
    }
    sidechainConnected.store (scCh > 0, std::memory_order_relaxed);

    params->readEq (eqSettings);
    params->readHush (hushSettings, eqSettings);
    const auto& G = params->g();
    params->readComp (compSettings);
    const bool hushOn = ParamCache::on (G.hOn) || ParamCache::on (G.aOn);
    const bool wantRef = hushSettings.autoEq && hushSettings.autoProfile == kAutoMatchProfile && scCh > 0;
    const bool msHush = ParamCache::v (G.hStereo) >= 0.5f && numCh == 2;
    const bool hushSc = ParamCache::on (G.hSidechain) && scCh > 0;

    const float outDb = ParamCache::v (G.outGain) + (ParamCache::on (G.autoGain) ? autoGain.load() : 0.0f);
    outGainSm.setTargetValue (Decibels::decibelsToGain (outDb));
    const float pan = ParamCache::v (G.outPan) * 0.01f;
    panLSm.setTargetValue (std::min (1.0f, 1.0f - pan));
    panRSm.setTargetValue (std::min (1.0f, 1.0f + pan));
    phaseSm.setTargetValue (ParamCache::on (G.phaseInv) ? -1.0f : 1.0f);
    bypassSm.setTargetValue (ParamCache::on (G.bypass) ? 1.0f : 0.0f);

    for (int done = 0; done < numSamples;)
    {
        const int n = std::min (chunkSize, numSamples - done);
        std::array<float*, kMaxChannels> io {};
        std::array<const float*, kMaxChannels> scp {};
        for (int c = 0; c < numCh; ++c)
            io[(size_t) c] = main.getWritePointer (c, done);
        for (int c = 0; c < numCh; ++c)
            scp[(size_t) c] = scCh > 0 ? sc.getReadPointer (std::min (c, scCh - 1), done) : nullptr;

        // analyzer: pre
        FVO::copy (monoBuf.getWritePointer (0), io[0], n);
        if (numCh == 2) { FVO::add (monoBuf.getWritePointer (0), io[1], n); FVO::multiply (monoBuf.getWritePointer (0), 0.5f, n); }
        pre.push (monoBuf.getReadPointer (0), n);

        if (scCh > 0)
        {
            FVO::copy (monoBuf.getWritePointer (0), scp[0], n);
            if (numCh == 2 && scCh == 2) { FVO::add (monoBuf.getWritePointer (0), scp[1], n); FVO::multiply (monoBuf.getWritePointer (0), 0.5f, n); }
            side.push (monoBuf.getReadPointer (0), n);
        }

        for (int c = 0; c < numCh; ++c)
            FVO::copy (dryBuf.getWritePointer (c), io[(size_t) c], n);

        // ---- EQ ------------------------------------------------------------------------------
        eq.process (io.data(), n, scCh > 0 ? scp.data() : nullptr, eqSettings);

        // ---- Resonance (Hush) ----------------------------------------------------------------
        if (hushOn)
        {
            std::array<float*, kMaxChannels> det {};
            if (hushSc)
            {
                for (int c = 0; c < numCh; ++c)
                {
                    FVO::copy (scBuf.getWritePointer (c), scp[(size_t) c], n);
                    det[(size_t) c] = scBuf.getWritePointer (c);
                }
            }
            else
            {
                det = io;
            }

            auto toMS = [n] (float* l, float* r) { for (int i = 0; i < n; ++i) { const float a = l[i], b = r[i]; l[i] = 0.5f * (a + b); r[i] = 0.5f * (a - b); } };
            auto toLR = [n] (float* m, float* s) { for (int i = 0; i < n; ++i) { const float a = m[i], b = s[i]; m[i] = a + b; s[i] = a - b; } };

            if (msHush)
            {
                toMS (io[0], io[1]);
                if (hushSc) toMS (det[0], det[1]);
            }

            const float* ref = nullptr;
            if (wantRef)
            {
                float* rb = refBuf.getWritePointer (0);
                FVO::copy (rb, scp[0], n);
                if (scCh == 2) { FVO::add (rb, sc.getReadPointer (1, done), n); FVO::multiply (rb, 0.5f, n); }
                ref = rb;
            }

            hush.process (io.data(), reinterpret_cast<const float* const*> (det.data()), numCh, n, hushSettings, ref);

            if (msHush)
                toLR (io[0], io[1]);
        }

        // ---- Compressor (zero latency) --------------------------------------------------------
        comp.process (io.data(), numCh, n, compSettings);

        // ---- output stage + latency-compensated bypass ----------------------------------------
        const int latency = eq.getLatencySamples() + (hushOn ? hush.getLatencySamples() : 0);
        for (int i = 0; i < n; ++i)
        {
            const float g = outGainSm.getNextValue() * phaseSm.getNextValue();
            const float pl = panLSm.getNextValue(), pr = panRSm.getNextValue();
            const float byp = bypassSm.getNextValue();
            const int w = (bypassPos + i) & (bypassRingSize - 1);
            const int r = (w - latency) & (bypassRingSize - 1);

            for (int c = 0; c < numCh; ++c)
            {
                auto& ring = bypassRing[(size_t) c];
                ring[(size_t) w] = dryBuf.getSample (c, i);
                const float dry = ring[(size_t) r];
                const float wet = io[(size_t) c][i] * g * (numCh == 2 ? (c == 0 ? pl : pr) : 1.0f);
                io[(size_t) c][i] = wet + byp * (dry - wet);
            }
        }
        bypassPos = (bypassPos + n) & (bypassRingSize - 1);

        FVO::copy (monoBuf.getWritePointer (0), io[0], n);
        if (numCh == 2) { FVO::add (monoBuf.getWritePointer (0), io[1], n); FVO::multiply (monoBuf.getWritePointer (0), 0.5f, n); }
        post.push (monoBuf.getReadPointer (0), n);

        done += n;
    }
}

//==============================================================================
int PrismProcessor::getNumPrograms() { return presets::factoryNames().size(); }
const String PrismProcessor::getProgramName (int i) { return presets::factoryNames()[i]; }

void PrismProcessor::setCurrentProgram (int i)
{
    if (! isPositiveAndBelow (i, getNumPrograms()))
        return;
    currentProgram = i;
    undo.beginNewTransaction ("Load preset");
    presets::applyFactory (state, i);
}

//==============================================================================
// Host track awareness: hosts that report the track name (VST3 / AU / AAX where supported) let a fresh
// instance set itself up for its job - on the Master track it becomes a mastering chain, on a vocal
// track a vocal chain, on a group/bus a mix-bus chain. It only ever touches an untouched instance.
void PrismProcessor::updateTrackProperties (const TrackProperties& p)
{
    const String name = p.name.has_value() ? String (*p.name) : String();
    const auto n = name.toLowerCase();
    String role;
    if (n.contains ("master") || n == "main" || n.contains ("2bus") || n.contains ("2-bus") || n.contains ("stereo out"))
        role = "Master";
    else if (n.contains ("vox") || n.contains ("vocal") || n.contains ("voice") || n.contains ("lead v") || n.contains ("adlib") || n.contains ("rap"))
        role = "Vocal";
    else if (n.contains ("bus") || n.contains ("buss") || n.contains ("group") || n.contains ("mix") || n.contains ("sum"))
        role = "Mix Bus";
    {
        const SpinLock::ScopedLockType l (trackLock);
        trackName = name;
        detectedRole = role;
    }
    trackChanged = true;   // handled on the message thread (timer)
}

bool PrismProcessor::isPristine() const
{
    if (state.state.getProperty ("roleApplied", false)) return false;
    for (auto* id : { pid::hOn, pid::aOn, pid::cOn })
        if (auto* v = state.getRawParameterValue (id); v != nullptr && v->load() >= 0.5f) return false;
    for (int b = 0; b < kNumBands; ++b)
        if (auto* v = state.getRawParameterValue (pid::band (b, bandSuffix::used)); v != nullptr && v->load() >= 0.5f) return false;
    return true;
}

void PrismProcessor::applyTrackRole()
{
    const auto role = getDetectedRole();
    if (role.isEmpty() || ! isPristine())
        return;
    const String preset = role == "Master" ? "One-Stop | Mastering" : role == "Vocal" ? "One-Stop | Vocal Chain" : "One-Stop | Mix Bus";
    const int idx = presets::findFactory (preset);
    if (idx < 0) return;
    currentProgram = idx;
    presets::applyFactory (state, idx);
    state.state.setProperty ("roleApplied", true, nullptr);
    state.state.setProperty ("assistSrc", role == "Master" ? "Master" : role == "Vocal" ? "Vocal" : "Mix Bus", nullptr);
    undo.clearUndoHistory();
}

void PrismProcessor::getStateInformation (MemoryBlock& dest)
{
    auto s = state.copyState();
    s.setProperty ("uiWidth", uiWidth, nullptr);
    s.setProperty ("uiHeight", uiHeight, nullptr);
    s.setProperty ("program", currentProgram, nullptr);
    s.setProperty ("roleApplied", true, nullptr);   // once saved in a project, never auto-change it
    if (auto xml = s.createXml())
        copyXmlToBinary (*xml, dest);
}

void PrismProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            uiWidth = tree.getProperty ("uiWidth", uiWidth);
            uiHeight = tree.getProperty ("uiHeight", uiHeight);
            currentProgram = tree.getProperty ("program", 0);
            state.replaceState (tree);
            // APVTS skips parameters whose stored value converts to the same plain value as the current
            // one (e.g. a switch at raw 0.3 vs saved 0). Push every saved value explicitly so the
            // restored state is exact.
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
                {
                    const auto child = tree.getChildWithProperty ("id", rp->paramID);
                    if (child.isValid() && child.hasProperty ("value"))
                    {
                        const float norm = rp->convertTo0to1 ((float) child.getProperty ("value"));
                        if (std::abs (rp->getValue() - norm) > 1.0e-6f)
                            rp->setValueNotifyingHost (norm);
                    }
                }
        }
}

void PrismProcessor::selectAB (int slot)
{
    slot = jlimit (0, 1, slot);
    if (slot == abSlot)
        return;
    abStates[(size_t) abSlot] = state.copyState();
    if (abStates[(size_t) slot].isValid())
        state.replaceState (abStates[(size_t) slot].createCopy());
    abSlot = slot;
}

void PrismProcessor::copyCurrentToOther()
{
    abStates[(size_t) (1 - abSlot)] = state.copyState();
}

AudioProcessorEditor* PrismProcessor::createEditor() { return new PrismEditor (*this); }

} // namespace dg

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new dg::PrismProcessor(); }

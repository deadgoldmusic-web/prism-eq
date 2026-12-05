// Prism EQ — Dead Gold Plugins
#include "Presets.h"
#include "Parameters.h"

namespace dg::presets
{
using namespace juce;

namespace
{
    struct B
    {
        BandType type; float freq, gain, q; int slope = 1; Placement place = Placement::Stereo;
        bool dyn = false; float range = -6.0f, thr = -24.0f;
    };

    struct G { const char* id; float value; };

    struct Preset
    {
        const char* name;
        std::vector<B> bands;
        std::vector<G> globals;
    };

    const std::vector<Preset>& all()
    {
        using T = BandType;
        using P = Placement;
        static const std::vector<Preset> list = {
            { "Default", {}, {} },
            // one-stop chains: EQ -> Resonance -> Compressor in one instance
            { "One-Stop | Vocal Chain",
              { { T::LowCut, 90, 0, 0.71f, 2 }, { T::Bell, 300, -2.0f, 1.2f }, { T::Bell, 3500, 1.5f, 1.0f },
                { T::Bell, 6500, 0.0f, 3.0f, 1, P::Stereo, true, -6.0f, -30.0f }, { T::HighShelf, 11000, 2.0f, 0.7f } },
              { { pid::hOn, 1 }, { pid::hDepth, 5 }, { pid::hDetail, 55 }, { pid::hLowCut, 1500 }, { pid::hAttack, 2 }, { pid::hRelease, 60 },
                { pid::cOn, 1 }, { pid::cAuto, 1 }, { pid::cRatio, 3.5f }, { pid::cAttack, 8 }, { pid::cRelease, 120 } } },
            { "One-Stop | Mix Bus",
              { { T::LowCut, 22, 0, 0.71f, 1 }, { T::Bell, 350, -1.0f, 0.8f }, { T::Bell, 3000, 0.7f, 0.7f }, { T::HighShelf, 12000, 1.0f, 0.6f } },
              { { pid::hOn, 1 }, { pid::hDepth, 3 }, { pid::hDetail, 40 },
                { pid::cOn, 1 }, { pid::cAuto, 1 }, { pid::cRatio, 2.0f }, { pid::cAttack, 30 }, { pid::cRelease, 200 }, { pid::cKnee, 10 } } },
            { "One-Stop | Mastering",
              { { T::LowCut, 18, 0, 0.71f, 4 }, { T::LowShelf, 60, 0.7f, 0.6f }, { T::Bell, 350, -0.7f, 0.7f },
                { T::Bell, 2800, -0.5f, 0.7f }, { T::HighShelf, 14000, 1.0f, 0.6f } },
              { { pid::eqMode, 1 }, { pid::eqRes, 3 }, { pid::hOn, 1 }, { pid::hDepth, 2 }, { pid::hDetail, 35 }, { pid::hPhase, 1 }, { pid::hQuality, 2 },
                { pid::cOn, 1 }, { pid::cAuto, 1 }, { pid::cRatio, 1.5f }, { pid::cAttack, 30 }, { pid::cRelease, 250 }, { pid::cKnee, 12 } } },
            { "Vocal | Clear & Present",
              { { T::LowCut, 90, 0, 0.71f, 3 }, { T::Bell, 280, -2.5f, 1.2f }, { T::Bell, 3200, 2.0f, 0.9f },
                { T::HighShelf, 11000, 2.5f, 0.7f }, { T::Bell, 6500, 0, 3.0f, 1, P::Stereo, true, -5.0f, -30.0f } },
              { { pid::hOn, 1 }, { pid::hDepth, 5 }, { pid::hDetail, 55 }, { pid::hLowCut, 1500 } } },
            { "Vocal | De-Harsh (Resonance)",
              { { T::LowCut, 80, 0, 0.71f, 2 }, { T::Resonance, 4500, 6.0f, 0.8f } },
              { { pid::hOn, 1 }, { pid::hDepth, 8 }, { pid::hDetail, 65 }, { pid::hAttack, 3 }, { pid::hRelease, 60 }, { pid::hLowCut, 1200 } } },
            { "Drums | Bus Punch",
              { { T::LowShelf, 70, 2.5f, 0.7f }, { T::Bell, 400, -2.0f, 1.0f }, { T::Bell, 4000, 1.5f, 0.8f }, { T::HighShelf, 12000, 2.0f, 0.7f } },
              { { pid::hOn, 1 }, { pid::hDepth, 4 }, { pid::hTransient, 1 }, { pid::hTransAmt, 80 } } },
            { "Bass | Tight Low End",
              { { T::LowCut, 32, 0, 0.71f, 3 }, { T::Bell, 90, 2.0f, 1.2f }, { T::Bell, 250, -3.0f, 1.5f, 1, P::Stereo, true, -4.0f, -26.0f },
                { T::Bell, 900, 1.5f, 1.0f } }, {} },
            { "Mix Bus | Glue & Polish",
              { { T::LowCut, 22, 0, 0.71f, 1 }, { T::Bell, 300, -1.0f, 0.8f }, { T::HighShelf, 10000, 1.5f, 0.6f } },
              { { pid::hOn, 1 }, { pid::hDepth, 3 }, { pid::hDetail, 40 }, { pid::hPhase, 1 } } },
            { "Mastering | Gentle Linear",
              { { T::LowCut, 18, 0, 0.71f, 4 }, { T::LowShelf, 60, 0.8f, 0.6f }, { T::Bell, 2500, -0.6f, 0.7f }, { T::HighShelf, 14000, 1.0f, 0.6f } },
              { { pid::eqMode, 1 }, { pid::eqRes, 3 }, { pid::hOn, 1 }, { pid::hDepth, 2 }, { pid::hPhase, 1 }, { pid::hQuality, 2 } } },
            { "Mid/Side | Wide Mono-Bass",
              { { T::LowCut, 150, 0, 0.71f, 3, P::Side }, { T::HighShelf, 8000, 2.5f, 0.7f, 1, P::Side }, { T::Bell, 3000, -1.0f, 1.0f, 1, P::Mid } }, {} },
            { "De-Mud",
              { { T::Bell, 250, -3.5f, 1.4f }, { T::Bell, 500, -1.5f, 1.2f } }, {} },
            { "Air",
              { { T::HighShelf, 12000, 4.0f, 0.6f }, { T::Bell, 16000, 1.5f, 0.8f } }, {} },
            { "Telephone",
              { { T::LowCut, 400, 0, 0.9f, 3 }, { T::HighCut, 3200, 0, 0.9f, 3 }, { T::Bell, 1500, 6.0f, 1.0f } }, {} },
            { "Creative | Flat Tilt Dark",
              { { T::FlatTilt, 1000, -9.0f, 0.7f }, { T::Notch, 2000, 0, 4.0f } }, {} },
            { "Live | Zero Latency Tamer",
              { { T::LowCut, 100, 0, 0.71f, 2 } },
              { { pid::hOn, 1 }, { pid::hDepth, 6 }, { pid::hPhase, 2 }, { pid::hLowCut, 300 } } },
            { "Vocal | 9-Step Chain",
              { { T::LowCut, 90, 0, 0.71f, 2 }, { T::Bell, 200, -1.5f, 1.0f }, { T::Bell, 500, -2.0f, 1.4f },
                { T::Bell, 1100, -1.5f, 2.0f }, { T::Bell, 3500, 2.0f, 1.0f },
                { T::Bell, 6500, 0.0f, 3.0f, 1, P::Stereo, true, -6.0f, -30.0f },
                { T::HighShelf, 10000, 1.5f, 0.7f }, { T::Bell, 15000, 2.0f, 0.7f }, { T::Resonance, 7000, 6.0f, 1.0f } },
              { { pid::hOn, 1 }, { pid::hDepth, 6 }, { pid::hDetail, 60 }, { pid::hLowCut, 4000 }, { pid::hAttack, 1 }, { pid::hRelease, 50 } } },
            { "Guitar | Electric Rhythm",
              { { T::LowCut, 85, 0, 0.71f, 2 }, { T::Bell, 180, 1.0f, 1.0f }, { T::Bell, 450, -2.0f, 1.5f },
                { T::Bell, 2000, 1.5f, 1.2f }, { T::HighCut, 11000, 0, 0.71f, 1 } }, {} },
            { "Guitar | Acoustic Sparkle",
              { { T::LowCut, 70, 0, 0.71f, 2 }, { T::Bell, 300, -2.0f, 1.2f }, { T::Bell, 3500, -1.0f, 2.0f, 1, P::Stereo, true, -4.0f, -28.0f },
                { T::HighShelf, 7000, 2.5f, 0.7f } }, {} },
            { "Keys | Piano Clarity",
              { { T::LowCut, 40, 0, 0.71f, 1 }, { T::Bell, 150, -1.5f, 1.0f }, { T::Bell, 900, -1.0f, 1.5f }, { T::HighShelf, 4000, 1.5f, 0.7f } }, {} },
            { "Drums | Kick Thump & Beater",
              { { T::LowCut, 30, 0, 0.71f, 3 }, { T::Bell, 65, 3.0f, 1.2f }, { T::Bell, 900, -4.0f, 1.0f }, { T::Bell, 4000, 3.0f, 1.5f } }, {} },
            { "Drums | Snare Snap",
              { { T::LowCut, 90, 0, 0.71f, 2 }, { T::Bell, 220, 2.0f, 1.2f }, { T::Bell, 600, -2.5f, 2.5f }, { T::Bell, 5000, 2.0f, 1.0f },
                { T::HighShelf, 10000, 1.5f, 0.7f } }, {} },
            { "Drums | Overheads & Cymbals",
              { { T::LowCut, 180, 0, 0.71f, 2 }, { T::Bell, 260, -2.0f, 1.5f }, { T::HighShelf, 8000, 2.0f, 0.7f } },
              { { pid::hOn, 1 }, { pid::hDepth, 5 }, { pid::hLowCut, 2000 }, { pid::hTransient, 1 } } },
            { "Horns | Sax & Brass",
              { { T::LowCut, 90, 0, 0.71f, 2 }, { T::Bell, 350, -2.0f, 1.5f }, { T::Bell, 1500, -1.5f, 1.5f }, { T::HighShelf, 6000, 1.0f, 0.7f } },
              { { pid::hOn, 1 }, { pid::hDepth, 4 } } },
            { "Strings | Smooth Section",
              { { T::LowCut, 60, 0, 0.71f, 1 }, { T::Bell, 240, 1.0f, 1.0f }, { T::Bell, 8000, -2.0f, 1.0f } }, {} },
            { "Auto | Live Mix Assist",
              { { T::LowCut, 25, 0, 0.71f, 2 } },
              { { pid::aOn, 1 }, { pid::aAmount, 50 }, { pid::cOn, 1 }, { pid::cAuto, 1 }, { pid::cRatio, 2.5f }, { pid::hOn, 1 }, { pid::hDepth, 4 } } },
            { "Auto | Vocal Leveler",
              { { T::LowCut, 90, 0, 0.71f, 2 } },
              { { pid::aOn, 1 }, { pid::aProfile, 3 }, { pid::aAmount, 60 }, { pid::cOn, 1 }, { pid::cAuto, 1 }, { pid::cRatio, 4 } } },
            { "Metal | Rhythm Guitar Wall",
              { { T::LowCut, 100, 0, 0.71f, 2 }, { T::Bell, 330, -3.0f, 0.8f }, { T::Bell, 3200, 1.5f, 1.2f },
                { T::Resonance, 8000, 6.0f, 1.0f }, { T::HighCut, 11500, 0, 0.71f, 2 } },
              { { pid::hOn, 1 }, { pid::hDepth, 7 }, { pid::hDetail, 75 }, { pid::hLowCut, 5500 }, { pid::hHighCut, 11000 } } },
            { "Metal | Kick Click (Dynamic)",
              { { T::LowCut, 35, 0, 0.71f, 3 }, { T::Bell, 65, 2.0f, 1.2f }, { T::Bell, 350, -4.0f, 0.8f },
                { T::Bell, 3500, 0.0f, 1.2f, 1, P::Stereo, true, 5.0f, -30.0f }, { T::HighShelf, 9000, 1.5f, 0.7f } }, {} },
            { "Metal | Snare Crack",
              { { T::LowCut, 100, 0, 0.71f, 2 }, { T::Bell, 200, 2.0f, 1.2f }, { T::Bell, 600, -4.0f, 6.0f }, { T::Bell, 4500, 2.5f, 1.0f },
                { T::HighShelf, 10000, 2.0f, 0.7f } }, {} },
            { "Metal | Overheads Sheen",
              { { T::LowCut, 450, 0, 0.71f, 3 }, { T::Bell, 750, -2.0f, 3.0f }, { T::Bell, 3500, -1.5f, 0.8f }, { T::HighShelf, 12000, 2.5f, 0.7f } },
              { { pid::hOn, 1 }, { pid::hDepth, 5 }, { pid::hLowCut, 2000 } } },
            { "Metal | Bass Split - Sub",
              { { T::LowCut, 30, 0, 0.71f, 2 }, { T::HighCut, 150, 0, 0.71f, 3 } },
              { { pid::cOn, 1 }, { pid::cAuto, 0 }, { pid::cThresh, -20 }, { pid::cRatio, 4 }, { pid::cAttack, 20 }, { pid::cRelease, 200 } } },
            { "Metal | Bass Split - Grit",
              { { T::LowCut, 150, 0, 0.71f, 3 }, { T::Bell, 1200, 2.0f, 1.0f }, { T::HighCut, 6000, 0, 0.71f, 2 } }, {} },
            { "Metal | Vocal Cut-Through",
              { { T::LowCut, 110, 0, 0.71f, 2 }, { T::Bell, 3500, 2.5f, 0.8f },
                { T::Bell, 6500, 0.0f, 2.5f, 1, P::Stereo, true, -6.0f, -28.0f }, { T::HighShelf, 12000, 2.0f, 0.7f } },
              { { pid::cOn, 1 }, { pid::cAuto, 1 }, { pid::cRatio, 4 } } },
            { "Hip-Hop | 808 Weight",
              { { T::LowCut, 25, 0, 0.71f, 3 }, { T::Bell, 55, 2.0f, 1.0f }, { T::Bell, 300, -3.0f, 1.0f }, { T::Bell, 1500, 1.5f, 1.0f } }, {} },
            { "Hip-Hop | Rap Vocal",
              { { T::LowCut, 85, 0, 0.71f, 2 }, { T::Bell, 120, 1.0f, 1.2f }, { T::Bell, 350, -2.5f, 1.2f }, { T::Bell, 2500, 2.0f, 1.0f },
                { T::Bell, 7000, 0.0f, 2.5f, 1, P::Stereo, true, -5.0f, -30.0f }, { T::HighShelf, 12000, 2.0f, 0.7f } },
              { { pid::cOn, 1 }, { pid::cAuto, 1 }, { pid::cRatio, 3 } } },
            { "Sidechain | Duck Masking (Hard)",
              {}, { { pid::hOn, 1 }, { pid::hMode, 1 }, { pid::hSidechain, 1 }, { pid::hThreshold, -40 }, { pid::hDepth, 10 }, { pid::hDetail, 15 } } },
        };
        return list;
    }

    void setPlain (AudioProcessorValueTreeState& s, const String& id, float value)
    {
        if (auto* p = s.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    }
}

int findFactory (const String& name)
{
    const auto& list = all();
    for (size_t i = 0; i < list.size(); ++i)
        if (name == list[i].name) return (int) i;
    return -1;
}

StringArray factoryNames()
{
    StringArray n;
    for (auto& p : all())
        n.add (p.name);
    return n;
}

void resetToDefaults (AudioProcessorValueTreeState& s)
{
    for (auto* p : s.processor.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getDefaultValue());
            rp->endChangeGesture();
        }
}

void applyFactory (AudioProcessorValueTreeState& s, int index)
{
    const auto& list = all();
    if (! isPositiveAndBelow (index, (int) list.size()))
        return;

    resetToDefaults (s);
    const auto& p = list[(size_t) index];

    for (size_t i = 0; i < p.bands.size() && i < (size_t) kNumBands; ++i)
    {
        const auto& b = p.bands[i];
        const int n = (int) i;
        using namespace bandSuffix;
        setPlain (s, pid::band (n, used), 1.0f);
        setPlain (s, pid::band (n, type), (float) (int) b.type);
        setPlain (s, pid::band (n, freq), b.freq);
        setPlain (s, pid::band (n, gain), b.gain);
        setPlain (s, pid::band (n, q), b.q);
        setPlain (s, pid::band (n, slope), (float) b.slope);
        setPlain (s, pid::band (n, place), (float) (int) b.place);
        setPlain (s, pid::band (n, dyn), b.dyn ? 1.0f : 0.0f);
        setPlain (s, pid::band (n, range), b.range);
        setPlain (s, pid::band (n, thr), b.thr);
    }

    for (auto& g : p.globals)
        setPlain (s, g.id, g.value);
}

File userPresetFolder()
{
    return File::getSpecialLocation (File::userMusicDirectory)
        .getChildFile ("Dead Gold").getChildFile ("Prism EQ").getChildFile ("Presets");
}

Array<File> userPresets()
{
    auto dir = userPresetFolder();
    auto files = dir.findChildFiles (File::findFiles, false, "*.prismpreset");
    files.sort();
    return files;
}

bool saveUser (AudioProcessorValueTreeState& s, const String& name)
{
    auto dir = userPresetFolder();
    if (! dir.createDirectory())
        return false;
    auto xml = s.copyState().createXml();
    if (xml == nullptr)
        return false;
    return xml->writeTo (dir.getChildFile (File::createLegalFileName (name) + ".prismpreset"));
}

bool loadUser (AudioProcessorValueTreeState& s, const File& f)
{
    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName (s.state.getType()))
        return false;
    s.replaceState (ValueTree::fromXml (*xml));
    return true;
}

} // namespace dg::presets

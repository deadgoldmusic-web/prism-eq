// Prism EQ — Dead Gold Plugins
// Top bar (presets, undo/redo, A/B, modes), Resonance (Hush) section and Output section.
#pragma once

#include "LookAndFeel.h"
#include "../PluginProcessor.h"

namespace dg::ui
{

class TopBar : public juce::Component
{
public:
    explicit TopBar (PrismProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

    std::function<void()> onAnalyzerMenu, onGuideMenu, onAssistMenu;
    std::function<void (float)> onScale;

private:
    void rebuildPresetList();
    void loadPresetFromCombo();
    void savePreset();
    void step (int delta);

    PrismProcessor& proc;
    juce::ComboBox presetBox;
    juce::TextButton prev { "<" }, next { ">" }, save { "Save" }, undoBtn { "Undo" }, redoBtn { "Redo" },
                     aBtn { "A" }, bBtn { "B" }, copyAB { "A>B" }, analyzerBtn { "Analyzer" }, sizeBtn { "Size" }, guideBtn { "Guide" }, assistBtn { "Assist" };
    Choice eqMode, eqRes;
    Toggle propQ;
    juce::Array<juce::File> userFiles;
    int factoryCount = 0;
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

class HushPanel : public juce::Component
{
public:
    explicit HushPanel (PrismProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    PrismProcessor& proc;
    Toggle onBtn, transient, sidechain, delta;
    Choice mode, phase, quality, stereo, focus;
    Knob depth, detail, attack, release, maxCut, threshold, mix,
         detailTilt, attackTilt, releaseTilt, transAmt, lowCut, highCut, link;
};

class AutoEqPanel : public juce::Component
{
public:
    explicit AutoEqPanel (PrismProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    PrismProcessor& proc;
    Toggle onBtn;
    Choice profile;
    Knob amount, speed, maxDb;
    juce::String status;
};

class CompPanel : public juce::Component
{
public:
    explicit CompPanel (PrismProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    PrismProcessor& proc;
    Toggle onBtn, autoBtn;
    Knob thresh, ratio, attack, release, knee, makeup, mix;
    float shownGr = 0.0f;
    juce::Rectangle<int> meterArea;
};

class OutputPanel : public juce::Component
{
public:
    explicit OutputPanel (PrismProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

private:
    PrismProcessor& proc;
    Knob gainScale, lookahead, outGain, pan;
    Toggle autoGain, phase, bypass;
    juce::String latencyText;
};

} // namespace dg::ui

// Prism EQ — Dead Gold Plugins
// Floating panel that appears next to the selected band.
#pragma once

#include "LookAndFeel.h"
#include "../PluginProcessor.h"

namespace dg::ui
{

class BandPanel : public juce::Component
{
public:
    explicit BandPanel (PrismProcessor&);

    void setBand (int band);
    int getBand() const noexcept { return band; }
    void refresh();                            // called at display rate
    int preferredHeight() const noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onDelete, onClose;

private:
    PrismProcessor& proc;
    juce::AudioProcessorValueTreeState& state;
    int band = 0;
    bool dynVisible = false;

    Choice type, slope, place;
    Knob freq, gain, q, range, thr, att, rel, knee;
    Toggle bypass, solo, dyn, autoThr, ext;
    juce::TextButton del { "Delete" }, close { "x" };
};

} // namespace dg::ui

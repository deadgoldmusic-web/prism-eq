// Prism EQ — Dead Gold Plugins
// Dead Gold visual identity: black/charcoal surfaces, gold accents, per-band colours.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace dg::ui
{
namespace colours
{
    const juce::Colour bg        { 0xff0c0c0e };
    const juce::Colour panel     { 0xff141417 };
    const juce::Colour panelHi   { 0xff1c1c20 };
    const juce::Colour line      { 0xff2a2a30 };
    const juce::Colour grid      { 0xff1f1f24 };
    const juce::Colour gold      { 0xffd8b25a };
    const juce::Colour goldHi    { 0xfff3d792 };
    const juce::Colour goldDim   { 0xff7a6532 };
    const juce::Colour text      { 0xffece5d2 };
    const juce::Colour dim       { 0xff8b8575 };
    const juce::Colour reduction { 0xffe0604a };
    const juce::Colour sidechain { 0xff5aa9e6 };
    const juce::Colour resonance { 0xffb07cf0 };

    juce::Colour band (int index);
}

juce::Font font (float height, bool bold = false);

class DeadGoldLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DeadGoldLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (12.5f, true); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
};

//==============================================================================
/** Rotary knob with name + value text, bound to a parameter. Double-click = default, Shift-drag = fine. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& name,
          const juce::String& tooltip = {});
    void rebind (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
    void resized() override;
    void paint (juce::Graphics&) override;
    void setAccent (juce::Colour c) { accent = c; slider.setColour (juce::Slider::rotarySliderFillColourId, c); repaint(); }

    juce::Slider slider;

private:
    juce::String name;
    juce::Colour accent = colours::gold;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Pill-shaped toggle bound to a bool parameter. */
class Toggle : public juce::TextButton
{
public:
    Toggle (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& text,
            const juce::String& tooltip = {});
    void rebind (juce::AudioProcessorValueTreeState&, const juce::String& paramId);

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

/** Combo box bound to a choice parameter. */
class Choice : public juce::ComboBox
{
public:
    Choice (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& tooltip = {});
    void rebind (juce::AudioProcessorValueTreeState&, const juce::String& paramId);

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

} // namespace dg::ui

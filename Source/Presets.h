// Prism EQ — Dead Gold Plugins
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace dg::presets
{
    juce::StringArray factoryNames();
    int findFactory (const juce::String& name);   // -1 if missing
    void applyFactory (juce::AudioProcessorValueTreeState&, int index);
    void resetToDefaults (juce::AudioProcessorValueTreeState&);

    /** ~/Music/Dead Gold/Prism EQ/Presets */
    juce::File userPresetFolder();
    juce::Array<juce::File> userPresets();
    bool saveUser (juce::AudioProcessorValueTreeState&, const juce::String& name);
    bool loadUser (juce::AudioProcessorValueTreeState&, const juce::File&);
}

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Functional placeholder editor (v1.0.0): character art / final UI later.
class AirMikeAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit AirMikeAudioProcessorEditor (AirMikeAudioProcessor&);
    ~AirMikeAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Label name, value;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
        juce::String suffix;
        int decimals = 0;
        bool signedValue = false;
    };

    void addKnob (Knob& k, const char* paramId, const char* label,
                  const juce::String& suffix, int decimals, bool signedValue,
                  double resetValue);
    void layoutKnob (Knob& k, juce::Rectangle<int> area, int knobSize);
    void refreshValues();

    AirMikeAudioProcessor& processor;

    juce::Label title, tagline;
    juce::ComboBox sourceBox, preampBox, targetBox, airFreqBox;
    juce::Label sourceLabel, preampLabel, targetLabel, airFreqLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAttach,
        preampAttach, targetAttach, airFreqAttach;

    Knob drive, bass, treble, air, deess;
    Knob rescue, deessFreq, mix, output;

    juce::Label micLoadLabel, micLoadValue, recordedLabel, recordedValue;
    juce::Slider micLoadSlider, recordedSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> micLoadAttach,
        recordedAttach;

    juce::ToggleButton bypassButton { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AirMikeAudioProcessorEditor)
};

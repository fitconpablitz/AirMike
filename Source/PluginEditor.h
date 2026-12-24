#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Drag sin limite de pantalla (patron HBN, Pablo 2026-12-24): al
// arrastrar se activa el movimiento de mouse sin limite de JUCE, y el
// sistema reporta posiciones virtuales mas alla del borde del monitor,
// asi el knob/slider sigue subiendo, bajando o deslizando aunque el
// cursor fisico ya topo con la orilla de la pantalla. El arrastre
// nativo de JUCE hace el resto (pasos, dragCap, Shift fino): nada de
// warps ni deltas manuales, eso se sentia mal.
class EndlessDragSlider : public juce::Slider
{
public:
    EndlessDragSlider() = default;
    EndlessDragSlider (SliderStyle style, TextEntryBoxPosition textBoxPosition)
        : juce::Slider (style, textBoxPosition) {}

    void mouseDown (const juce::MouseEvent& e) override
    {
        e.source.enableUnboundedMouseMovement (true);
        juce::Slider::mouseDown (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseUp (e);
        e.source.enableUnboundedMouseMovement (false);
    }
};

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
        EndlessDragSlider slider;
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
    void refreshBypass();

    AirMikeAudioProcessor& processor;

    juce::Label title, tagline;
    juce::ComboBox sourceBox, preampBox, targetBox, airFreqBox;
    juce::Label sourceLabel, preampLabel, targetLabel, airFreqLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> sourceAttach,
        preampAttach, targetAttach, airFreqAttach;

    Knob drive, bass, treble, air, deess;
    Knob rescue, deessFreq, mix, output;

    juce::Label micLoadLabel, micLoadValue, recordedLabel, recordedValue;
    EndlessDragSlider micLoadSlider, recordedSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> micLoadAttach,
        recordedAttach;

    juce::ToggleButton bypassButton { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AirMikeAudioProcessorEditor)
};

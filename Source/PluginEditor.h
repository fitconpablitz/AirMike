#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Endless drag: dragging a knob/slider toward a screen corner no longer
// stalls at the window/screen edge. The drag delta is computed manually
// and, once the cursor strays far from where the drag started, it is
// warped back to that anchor, so the value keeps moving in the same
// direction indefinitely. Shift = fine adjustment. Reusable HBN pattern:
// drop this class into any plugin editor and use it instead of Slider.
class EndlessDragSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;

    void mouseDown (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseDown (e);   // double-click reset, popup menu
        anchor = lastPos = e.getScreenPosition();
        dragging = true;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging)
            return;
        const auto pos = e.getScreenPosition();
        const auto delta = pos - lastPos;
        lastPos = pos;
        if (delta.x == 0 && delta.y == 0)
            return;

        const bool linear = getSliderStyle() == juce::Slider::LinearHorizontal
                         || getSliderStyle() == juce::Slider::LinearVertical;
        double pixels = linear ? (getSliderStyle() == juce::Slider::LinearHorizontal
                                      ? (double) delta.x : -(double) delta.y)
                               : (double) (delta.x - delta.y);
        const double fullScale = linear ? (double) juce::jmax (getWidth(), getHeight())
                                        : (double) getMouseDragSensitivity();
        if (e.mods.isShiftDown())
            pixels *= 0.1;

        const double prop = juce::jlimit (0.0, 1.0,
            valueToProportionOfLength (getValue()) + pixels / fullScale);
        setValue (snapValue (proportionOfLengthToValue (prop),
                             DragMode::absoluteDrag),
                  juce::sendNotificationSync);

        if (pos.getDistanceFrom (anchor) > 100)
        {
            juce::Desktop::setMousePosition (anchor);
            lastPos = anchor;   // the warp's own move event then reads as 0
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        dragging = false;
        juce::Slider::mouseUp (e);
    }

private:
    juce::Point<int> anchor, lastPos;
    bool dragging = false;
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

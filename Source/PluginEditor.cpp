#include "PluginEditor.h"

namespace
{
const juce::Colour kSkyTop   { 0xffbfe7f5 };
const juce::Colour kCream    { 0xfffff7e8 };
const juce::Colour kInk      { 0xff17324a };
const juce::Colour kMuted    { 0xff5b7488 };
const juce::Colour kCoral    { 0xffff6b57 };
const juce::Colour kPanel    { 0xb8ffffff };
} // namespace

AirMikeAudioProcessorEditor::AirMikeAudioProcessorEditor (AirMikeAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    title.setText ("AirMike", juce::dontSendNotification);
    title.setFont (juce::FontOptions (40.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, kInk);
    addAndMakeVisible (title);

    tagline.setText ("ANY MIC. EXPENSIVE AIR.", juce::dontSendNotification);
    tagline.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    tagline.setColour (juce::Label::textColourId, kMuted);
    addAndMakeVisible (tagline);

    auto setupCombo = [this] (juce::ComboBox& box, juce::Label& label, const char* text,
                              const char* paramId,
                              std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& attach)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        label.setColour (juce::Label::textColourId, kMuted);
        addAndMakeVisible (label);
        if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (paramId)))
            box.addItemList (param->choices, 1);
        addAndMakeVisible (box);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor.apvts, paramId, box);
    };
    setupCombo (sourceBox, sourceLabel, "SOURCE", "source", sourceAttach);
    setupCombo (preampBox, preampLabel, "PREAMP", "preamp", preampAttach);
    setupCombo (targetBox, targetLabel, "TARGET", "target", targetAttach);
    setupCombo (airFreqBox, airFreqLabel, "AIR FREQ", "airFreq", airFreqAttach);

    addKnob (drive,  "drive",  "DRIVE",  "%", 0, false, 35.0);
    addKnob (bass,   "bass",   "BASS",   " dB", 1, true, -2.0);
    addKnob (treble, "treble", "TREBLE", " dB", 1, true, -3.0);
    addKnob (air,    "air",    "AIR",    "%", 0, false, 45.0);
    addKnob (deess,  "deess",  "DE-ESS", "%", 0, false, 55.0);
    addKnob (rescue,    "rescue",    "RESCUE",    "%", 0, false, 62.0);
    addKnob (deessFreq, "deessFreq", "DE-ESS FREQ", " kHz", 1, false, 7400.0);
    addKnob (mix,       "mix",       "MIX",       "%", 0, false, 100.0);
    addKnob (output,    "output",    "OUTPUT",    " dB", 1, true, -1.5);
    // De-Ess Freq parameter is in Hz; display in kHz.
    deessFreq.slider.textFromValueFunction = [] (double v) { return juce::String (v / 1000.0, 1); };

    auto setupLoad = [this] (EndlessDragSlider& slider, juce::Label& label, juce::Label& value,
                             const char* text, const char* paramId,
                             std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& attach)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        label.setColour (juce::Label::textColourId, kMuted);
        addAndMakeVisible (label);
        value.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        value.setColour (juce::Label::textColourId, kInk);
        value.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (value);
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::thumbColourId, kCoral);
        slider.setColour (juce::Slider::trackColourId, kCoral.withAlpha (0.55f));
        slider.onValueChange = [this] { refreshValues(); };
        addAndMakeVisible (slider);
        attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.apvts, paramId, slider);
    };
    setupLoad (micLoadSlider, micLoadLabel, micLoadValue, "MIC LOAD", "micLoad", micLoadAttach);
    setupLoad (recordedSlider, recordedLabel, recordedValue, "RECORDED LOAD", "recordedLoad", recordedAttach);

    bypassButton.setClickingTogglesState (true);
    bypassButton.setColour (juce::ToggleButton::tickColourId, kCoral);
    bypassButton.setColour (juce::ToggleButton::tickDisabledColourId, kMuted);
    // Unmistakable state feedback: text and colour flip with the toggle,
    // so Bypass can never be silently on (v1.0.0 bug report).
    bypassButton.onStateChange = [this] { refreshBypass(); };
    addAndMakeVisible (bypassButton);
    bypassAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.apvts, "bypass", bypassButton);
    refreshBypass();

    setSize (900, 560);
    refreshValues();
}

void AirMikeAudioProcessorEditor::addKnob (Knob& k, const char* paramId, const char* label,
                                           const juce::String& suffix, int decimals,
                                           bool signedValue, double resetValue)
{
    k.suffix = suffix;
    k.decimals = decimals;
    k.signedValue = signedValue;
    k.name.setText (label, juce::dontSendNotification);
    k.name.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    k.name.setColour (juce::Label::textColourId, kInk);
    k.name.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.name);

    k.value.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    k.value.setColour (juce::Label::textColourId, kMuted);
    k.value.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.value);

    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, kCoral);
    k.slider.setColour (juce::Slider::rotarySliderOutlineColourId, kMuted.withAlpha (0.4f));
    k.slider.setColour (juce::Slider::thumbColourId, kInk);
    k.slider.setDoubleClickReturnValue (true, resetValue);
    k.slider.onValueChange = [this] { refreshValues(); };
    addAndMakeVisible (k.slider);

    k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.apvts, paramId, k.slider);
}

void AirMikeAudioProcessorEditor::refreshBypass()
{
    const bool on = bypassButton.getToggleState();
    bypassButton.setButtonText (on ? "BYPASS ON" : "Bypass");
    bypassButton.setColour (juce::ToggleButton::textColourId, on ? kCoral : kInk);
    bypassButton.repaint();
}

void AirMikeAudioProcessorEditor::refreshValues()
{
    Knob* knobs[] = { &drive, &bass, &treble, &air, &deess, &rescue, &deessFreq, &mix, &output };
    for (auto* k : knobs)
    {
        double v = k->slider.getValue();
        if (k == &deessFreq) v /= 1000.0;
        juce::String text = (k->signedValue && v > 0 ? "+" : "") + juce::String (v, k->decimals) + k->suffix;
        k->value.setText (text, juce::dontSendNotification);
    }
    auto ohms = [] (double v)
    {
        return v >= 1000.0 ? juce::String (v / 1000.0, 1) + " kohm"
                           : juce::String (juce::roundToInt (v)) + " ohm";
    };
    micLoadValue.setText (ohms (micLoadSlider.getValue()), juce::dontSendNotification);
    recordedValue.setText (ohms (recordedSlider.getValue()), juce::dontSendNotification);
}

void AirMikeAudioProcessorEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient grad (kSkyTop, 0, 0, kCream, 0, (float) getHeight(), false);
    g.setGradientFill (grad);
    g.fillAll();
    g.setColour (kPanel);
    g.fillRoundedRectangle (getLocalBounds().reduced (10).toFloat(), 22.0f);
}

void AirMikeAudioProcessorEditor::layoutKnob (Knob& k, juce::Rectangle<int> area, int knobSize)
{
    k.name.setBounds (area.removeFromTop (16));
    k.value.setBounds (area.removeFromBottom (18));
    k.slider.setBounds (area.withSizeKeepingCentre (knobSize, knobSize));
}

void AirMikeAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (28, 20);

    auto header = area.removeFromTop (62);
    title.setBounds (header.removeFromLeft (230).removeFromTop (44));
    tagline.setBounds (header.removeFromLeft (230));
    bypassButton.setBounds (header.removeFromRight (110).withSizeKeepingCentre (110, 30));

    area.removeFromTop (8);
    auto selectors = area.removeFromTop (52);
    const int selW = selectors.getWidth() / 3;
    auto placeCombo = [] (juce::ComboBox& box, juce::Label& label, juce::Rectangle<int> r)
    {
        label.setBounds (r.removeFromTop (16));
        box.setBounds (r.reduced (0, 3).withTrimmedRight (10).withHeight (28));
    };
    placeCombo (sourceBox, sourceLabel, selectors.removeFromLeft (selW));
    placeCombo (preampBox, preampLabel, selectors.removeFromLeft (selW));
    placeCombo (targetBox, targetLabel, selectors);

    area.removeFromTop (14);
    auto knobRow = area.removeFromTop (150);
    Knob* main[] = { &drive, &bass, &treble, &air, &deess };
    const int kw = knobRow.getWidth() / 5;
    for (auto* k : main)
        layoutKnob (*k, knobRow.removeFromLeft (kw), 96);

    area.removeFromTop (10);
    auto loads = area.removeFromTop (74);
    auto loadLeft = loads.removeFromLeft (loads.getWidth() / 2).withTrimmedRight (18);
    auto loadRight = loads.withTrimmedLeft (18);
    auto placeLoad = [] (juce::Slider& s, juce::Label& l, juce::Label& v, juce::Rectangle<int> r)
    {
        auto top = r.removeFromTop (18);
        l.setBounds (top.removeFromLeft (top.getWidth() / 2));
        v.setBounds (top);
        s.setBounds (r.removeFromTop (30));
    };
    placeLoad (micLoadSlider, micLoadLabel, micLoadValue, loadLeft);
    placeLoad (recordedSlider, recordedLabel, recordedValue, loadRight);

    area.removeFromTop (6);
    auto adv = area;
    Knob* advKnobs[] = { &rescue, &deessFreq, &mix, &output };
    const int aw = adv.getWidth() / 5;
    for (auto* k : advKnobs)
        layoutKnob (*k, adv.removeFromLeft (aw), 68);
    placeCombo (airFreqBox, airFreqLabel, adv);
}

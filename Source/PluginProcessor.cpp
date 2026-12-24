#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::StringArray sourceNames()
{
    return { "Cheap USB Condenser", "Phone Memo", "No-Name Dynamic", "Gaming Headset",
             "Laptop / Webcam", "Cheap Lavalier", "Stage Dynamic", "Ribbon Mic",
             "Clean Condenser" };
}
juce::StringArray preampNames()
{
    return { "Brit Transformer", "Yank Punch", "Tube Glow", "Clean Console",
             "FET Snap", "Tape Warmth", "Op-Amp Bite", "Germanium Growl",
             "Nickel Shine", "Carbon Crunch", "Honey Glow", "Steel Punch",
             "Amber Warmth", "Crystal Path", "Rusty Nail", "Silk Road" };
}
juce::StringArray targetNames()
{
    return { "Keep Mine", "Broadcast", "Warm Condenser", "Bright Pop", "Smooth Ribbon",
             "Podcast Voice", "Crystal Clear", "Dark Velvet", "Telephone",
             "Stadium Voice", "Radio Host", "ASMR Whisper", "Rock Shout",
             "Soul Vintage", "Trap Vocal", "Choir Blend", "News Anchor",
             "Megaphone" };
}
juce::StringArray airFreqNames()
{
    return { "5 kHz", "10 kHz", "15 kHz", "20 kHz", "40 kHz" };
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout AirMikeAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = [] (const char* id, const char* name, float def)
    {
        return std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name,
            NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
            AudioParameterFloatAttributes().withLabel ("%"));
    };
    auto db = [] (const char* id, const char* name, float lo, float hi, float def)
    {
        return std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name,
            NormalisableRange<float> (lo, hi, 0.1f), def,
            AudioParameterFloatAttributes().withLabel ("dB"));
    };
    auto ohms = [] (const char* id, const char* name, float def)
    {
        NormalisableRange<float> range (300.0f, 10000.0f, 1.0f);
        range.setSkewForCentre (1732.0f); // ~geometric centre, log feel
        return std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, range, def,
            AudioParameterFloatAttributes().withLabel ("ohm"));
    };

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "source", 1 }, "Source", sourceNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "preamp", 1 }, "Preamp", preampNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "target", 1 }, "Target", targetNames(), 0));

    layout.add (pct ("drive", "Drive", 35.0f));
    layout.add (db ("bass", "Bass", -12.0f, 12.0f, -2.0f));
    layout.add (db ("treble", "Treble", -12.0f, 12.0f, -3.0f));
    layout.add (pct ("air", "Air", 45.0f));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { "airFreq", 1 }, "Air Freq", airFreqNames(), 2));
    layout.add (pct ("deess", "De-Ess", 55.0f));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "deessFreq", 1 }, "De-Ess Freq",
        NormalisableRange<float> (4000.0f, 10000.0f, 10.0f), 7400.0f,
        AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (ohms ("micLoad", "Mic Load", 1200.0f));
    layout.add (ohms ("recordedLoad", "Recorded Load", 2200.0f));
    layout.add (pct ("rescue", "Rescue", 62.0f));
    layout.add (pct ("mix", "Mix", 100.0f));
    layout.add (db ("output", "Output", -24.0f, 12.0f, -1.5f));
    layout.add (std::make_unique<AudioParameterBool> (
        ParameterID { "bypass", 1 }, "Bypass", false));

    return layout;
}

AirMikeAudioProcessor::AirMikeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AirMikeState", createLayout())
{
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
    setLatencySamples (airmike::Engine::kLatency);
}

bool AirMikeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono()
                         || in == juce::AudioChannelSet::stereo());
}

void AirMikeAudioProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, getTotalNumInputChannels());
    setLatencySamples (airmike::Engine::kLatency);
}

void AirMikeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto raw = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    airmike::Params p;
    p.source = (int) raw ("source");
    p.preamp = (int) raw ("preamp");
    p.target = (int) raw ("target");
    p.drive = raw ("drive");
    p.bass = raw ("bass");
    p.treble = raw ("treble");
    p.air = raw ("air");
    p.airFreqIdx = (int) raw ("airFreq");
    p.deess = raw ("deess");
    p.deessFreq = raw ("deessFreq");
    p.micLoad = raw ("micLoad");
    p.recordedLoad = raw ("recordedLoad");
    p.rescue = raw ("rescue");
    p.mix = raw ("mix");
    p.outputDb = raw ("output");
    p.bypass = raw ("bypass") > 0.5f;

    engine.process (buffer.getArrayOfWritePointers(),
                    buffer.getNumChannels(), buffer.getNumSamples(), p);
}

juce::AudioProcessorEditor* AirMikeAudioProcessor::createEditor()
{
    return new AirMikeAudioProcessorEditor (*this);
}

void AirMikeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void AirMikeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AirMikeAudioProcessor();
}

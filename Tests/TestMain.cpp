// AirMike offline test harness: drives the real processor.
//   AirMikeTests   -> runs all checks, prints numeric results, exit 0 = pass.
#include "../Source/PluginProcessor.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& msg)
{
    std::printf ("%s %s\n", ok ? "[OK]  " : "[FAIL]", msg.toRawUTF8());
    if (! ok) ++failures;
}

void setParam (AirMikeAudioProcessor& p, const char* id, float v)
{
    auto* param = p.apvts.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (v));
}
float getParam (AirMikeAudioProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue (id)->load();
}

// Neutral starting point for measurement tests.
void neutral (AirMikeAudioProcessor& p)
{
    setParam (p, "source", 8);        // Clean Condenser
    setParam (p, "preamp", 3);        // Clean Console
    setParam (p, "target", 0);
    setParam (p, "drive", 0);
    setParam (p, "bass", 0);
    setParam (p, "treble", 0);
    setParam (p, "air", 0);
    setParam (p, "deess", 0);
    setParam (p, "micLoad", 2200);
    setParam (p, "recordedLoad", 2200);
    setParam (p, "rescue", 0);
    setParam (p, "mix", 100);
    setParam (p, "output", 0);
    setParam (p, "bypass", 0);
}

struct RenderResult
{
    float peak = 0.0f;
    double rms = 0.0;
    bool finite = true;
    std::vector<float> left; // measured section, left channel
};

template <typename Gen>
RenderResult render (AirMikeAudioProcessor& p, double sr, double warmSec,
                     double measSec, Gen gen, int channels = 2)
{
    p.setPlayConfigDetails (channels, channels, sr, 512);
    p.prepareToPlay (sr, 512);
    const int block = 512;
    const int warm = (int) (warmSec * sr), meas = (int) (measSec * sr);
    juce::AudioBuffer<float> buf (channels, block);
    juce::MidiBuffer midi;
    RenderResult r;
    double sumSq = 0.0;
    long long count = 0;
    int idx = 0;
    while (idx < warm + meas)
    {
        const int n = std::min (block, warm + meas - idx);
        buf.setSize (channels, n, false, false, true);
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < channels; ++ch)
                buf.setSample (ch, i, gen (idx + i, ch));
        p.processBlock (buf, midi);
        if (idx + n > warm)
            for (int i = std::max (0, warm - idx); i < n; ++i)
            {
                r.left.push_back (buf.getSample (0, i));
                for (int ch = 0; ch < channels; ++ch)
                {
                    const float v = buf.getSample (ch, i);
                    if (! std::isfinite (v)) r.finite = false;
                    r.peak = std::max (r.peak, std::abs (v));
                    sumSq += (double) v * v;
                    ++count;
                }
            }
        idx += n;
    }
    r.rms = count > 0 ? std::sqrt (sumSq / (double) count) : 0.0;
    return r;
}

auto sine (double freq, double sr, float amp)
{
    return [=] (int i, int) {
        return amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / sr);
    };
}

double goertzel (const std::vector<float>& x, double freq, double sr)
{
    const double w = 2.0 * juce::MathConstants<double>::pi * freq / sr;
    const double coeff = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (float v : x) { const double s = v + coeff * s1 - s2; s2 = s1; s1 = s; }
    const double power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return std::sqrt (std::max (0.0, power)) / (double) x.size() * 2.0; // ~amplitude
}

double db (double ratio) { return 20.0 * std::log10 (std::max (ratio, 1e-12)); }
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const double sr = 48000.0;

    // ------------------------------------------------ extremes / finite
    {
        std::mt19937 rng (42);
        std::uniform_real_distribution<float> dist (-0.9f, 0.9f);
        bool allFinite = true;
        float worstPeak = 0.0f;
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (int combo = 0; combo < 16; ++combo)
            {
                AirMikeAudioProcessor p;
                setParam (p, "source", (float) ((combo % 5) * 2));
                setParam (p, "preamp", (float) combo);
                setParam (p, "target", (float) combo);
                setParam (p, "drive", combo % 2 ? 100.0f : 0.0f);
                setParam (p, "bass", combo % 2 ? 12.0f : -12.0f);
                setParam (p, "treble", combo % 2 ? -12.0f : 12.0f);
                setParam (p, "air", 100);
                setParam (p, "airFreq", 4);
                setParam (p, "deess", 100);
                setParam (p, "deessFreq", 4000);
                setParam (p, "micLoad", combo % 2 ? 300.0f : 10000.0f);
                setParam (p, "recordedLoad", combo % 2 ? 10000.0f : 300.0f);
                setParam (p, "rescue", 100);
                setParam (p, "mix", 100);
                setParam (p, "output", 12);
                auto r = render (p, rate, 0.1, 0.4,
                                 [&] (int i, int) {
                                     return 0.6f * dist (rng)
                                          + 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 7000.0 * i / rate);
                                 });
                allFinite = allFinite && r.finite;
                worstPeak = std::max (worstPeak, r.peak);
            }
        check (allFinite, "finite output at extremes, 44.1-192 kHz (worst peak "
                              + juce::String (worstPeak, 2) + ")");
    }

    // ------------------------------------------------ state round-trip
    {
        AirMikeAudioProcessor a, b;
        setParam (a, "source", 7); setParam (a, "preamp", 2); setParam (a, "target", 4);
        setParam (a, "drive", 71); setParam (a, "bass", 3.5f); setParam (a, "treble", -6.5f);
        setParam (a, "air", 88); setParam (a, "airFreq", 4); setParam (a, "deess", 33);
        setParam (a, "deessFreq", 6200); setParam (a, "micLoad", 500);
        setParam (a, "recordedLoad", 3600); setParam (a, "rescue", 15);
        setParam (a, "mix", 64); setParam (a, "output", -7.5f);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        b.setStateInformation (block.getData(), (int) block.getSize());
        bool ok = true;
        for (auto id : { "source", "preamp", "target", "drive", "bass", "treble", "air",
                         "airFreq", "deess", "deessFreq", "micLoad", "recordedLoad",
                         "rescue", "mix", "output" })
            ok = ok && std::abs (getParam (a, id) - getParam (b, id)) < 1.0f;
        check (ok, "state save/restore round-trip (drive=" + juce::String (getParam (b, "drive"), 1)
                       + ", micLoad=" + juce::String (getParam (b, "micLoad"), 0) + " ohm)");
    }

    // ------------------------------------------------ Air boosts HF
    {
        auto measure = [&] (float airAmt, int airFreqIdx) {
            AirMikeAudioProcessor p; neutral (p);
            setParam (p, "air", airAmt); setParam (p, "airFreq", (float) airFreqIdx);
            return render (p, sr, 0.2, 0.5, sine (10000, sr, 0.3f)).rms;
        };
        const double off = measure (0, 2), on = measure (100, 2), on40 = measure (100, 4);
        check (db (on / off) > 3.0, "Air 15 kHz boosts 10 kHz by " + juce::String (db (on / off), 1) + " dB");
        check (db (on40 / off) > 0.5, "Air 40 kHz setting still lifts HF at 48 kHz by "
                                          + juce::String (db (on40 / off), 1) + " dB");
    }

    // ------------------------------------------------ Bass / Treble direction
    {
        auto measure = [&] (double freq, const char* id, float v) {
            AirMikeAudioProcessor p; neutral (p);
            setParam (p, "drive", 35); setParam (p, id, v);
            return render (p, sr, 0.2, 0.5, sine (freq, sr, 0.3f)).rms;
        };
        const double bassLo = measure (80, "bass", -12), bassHi = measure (80, "bass", 12);
        const double trebLo = measure (8000, "treble", -12), trebHi = measure (8000, "treble", 12);
        check (db (bassHi / bassLo) > 6.0, "Bass moves 80 Hz by " + juce::String (db (bassHi / bassLo), 1) + " dB (-12..+12)");
        check (db (trebHi / trebLo) > 6.0, "Treble moves 8 kHz by " + juce::String (db (trebHi / trebLo), 1) + " dB (-12..+12)");
    }

    // ------------------------------------------------ De-esser selectivity
    {
        auto measure = [&] (double freq, float amount) {
            AirMikeAudioProcessor p; neutral (p);
            setParam (p, "deess", amount); setParam (p, "deessFreq", 7400);
            return render (p, sr, 0.3, 0.5, sine (freq, sr, 0.5f)).rms;
        };
        const double sibOff = measure (7400, 0), sibOn = measure (7400, 100);
        const double lowOff = measure (200, 0), lowOn = measure (200, 100);
        check (db (sibOn / sibOff) < -4.0, "De-Ess cuts 7.4 kHz sibilant by "
                                               + juce::String (-db (sibOn / sibOff), 1) + " dB");
        check (std::abs (db (lowOn / lowOff)) < 1.0, "De-Ess leaves 200 Hz within "
                                                          + juce::String (std::abs (db (lowOn / lowOff)), 2) + " dB");
    }

    // ------------------------------------------------ Mic Load strength by source
    {
        auto loadSwingDb = [&] (int source, double freq) {
            auto measure = [&] (float load) {
                AirMikeAudioProcessor p; neutral (p);
                setParam (p, "source", (float) source);
                setParam (p, "recordedLoad", 2200);
                setParam (p, "micLoad", load);
                return render (p, sr, 0.2, 0.5, sine (freq, sr, 0.3f)).rms;
            };
            return std::abs (db (measure (10000) / measure (300)));
        };
        const double ribbon = loadSwingDb (7, 8000);
        const double stage = loadSwingDb (6, 5000);
        const double clean = loadSwingDb (8, 8000);
        check (ribbon > clean * 2.0 && ribbon > 3.0,
               "Mic Load swing 300 ohm..10 kohm: Ribbon " + juce::String (ribbon, 1)
                   + " dB vs Clean Condenser " + juce::String (clean, 1) + " dB");
        check (stage > clean * 2.0,
               "Mic Load swing: Stage Dynamic " + juce::String (stage, 1) + " dB");
    }

    // ------------------------------------------------ Drive harmonics + comp
    {
        auto measure = [&] (float driveAmt) {
            AirMikeAudioProcessor p; neutral (p);
            setParam (p, "preamp", 0); setParam (p, "drive", driveAmt);
            return render (p, sr, 0.2, 0.5, sine (1000, sr, 0.4f));
        };
        auto lo = measure (5), hi = measure (85);
        auto harm = [&] (const RenderResult& r) {
            const double fund = goertzel (r.left, 1000, sr);
            const double h2 = goertzel (r.left, 2000, sr);
            const double h3 = goertzel (r.left, 3000, sr);
            return std::sqrt (h2 * h2 + h3 * h3) / std::max (fund, 1e-9);
        };
        const double harmLo = harm (lo), harmHi = harm (hi);
        check (harmHi > harmLo * 2.0 && harmHi > 0.03,
               "Drive adds harmonics: THD-ish " + juce::String (harmLo * 100, 2) + "% -> "
                   + juce::String (harmHi * 100, 1) + "%");
        check (db (hi.rms / lo.rms) > -6.0 && db (hi.rms / lo.rms) < 6.0,
               "Drive level roughly compensated: RMS change " + juce::String (db (hi.rms / lo.rms), 1) + " dB");
    }

    // ------------------------------------------------ Mix=0 / Bypass = aligned dry
    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<float> dist (-0.8f, 0.8f);
        std::vector<float> input (48000);
        for (auto& v : input) v = dist (rng);

        for (int mode = 0; mode < 2; ++mode)
        {
            AirMikeAudioProcessor p; neutral (p);
            setParam (p, "drive", 80); setParam (p, "air", 90);
            if (mode == 0) setParam (p, "mix", 0);
            else           setParam (p, "bypass", 1);
            const int latency = p.getLatencySamples();
            auto r = render (p, sr, 0.0, 1.0,
                             [&] (int i, int) { return input[(size_t) std::min (i, 47999)]; });
            float maxErr = 0.0f;
            for (int i = latency; i < 40000; ++i)
                maxErr = std::max (maxErr, std::abs (r.left[(size_t) i] - input[(size_t) (i - latency)]));
            check (maxErr < 1e-4f, juce::String (mode == 0 ? "Mix=0" : "Bypass")
                                       + " returns dry aligned by " + juce::String (latency)
                                       + " samples (max err " + juce::String (maxErr, 6) + ")");
        }
    }

    // ------------------------------------------------ mono + impulse latency sanity
    {
        AirMikeAudioProcessor p; neutral (p);
        auto r = render (p, sr, 0.0, 0.1,
                         [] (int i, int) { return i == 1000 ? 0.5f : 0.0f; }, 1);
        int peakIdx = 0; float peak = 0;
        for (int i = 0; i < (int) r.left.size(); ++i)
            if (std::abs (r.left[(size_t) i]) > peak) { peak = std::abs (r.left[(size_t) i]); peakIdx = i; }
        check (r.finite && peak > 0.05f,
               "mono impulse passes, peak at sample " + juce::String (peakIdx)
                   + " (input 1000, reported latency " + juce::String (p.getLatencySamples()) + ")");
    }

    std::printf (failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

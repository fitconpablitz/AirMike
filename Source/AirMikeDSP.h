// AirMike DSP engine (HBN Audio). Header-only, no UI dependencies.
//
// Chain: Source correction (Rescue) -> Mic Load correction -> Target tone
//        -> gentle pre de-ess -> Bass/Treble circuit tone (pre part)
//        -> preamp drive saturation (2x oversampled, asymmetric waveshaper)
//        -> Bass/Treble (post part) -> Air shelf -> main de-ess
//        -> Mix / Output. Dry path is delay-aligned with the oversampler.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace airmike
{

inline float clampf (float v, float lo, float hi) { return std::max (lo, std::min (hi, v)); }
inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

// ------------------------------------------------------------------ Biquad
struct Biquad
{
    enum class Type { lowPass, highPass, bandPass, peak, lowShelf, highShelf };

    void reset() { z1 = z2 = 0.0; }

    void set (Type type, double sr, double freq, double q, double gainDb)
    {
        freq = std::max (10.0, std::min (freq, sr * 0.49));
        q = std::max (0.1, q);
        const double w = 2.0 * 3.141592653589793 * freq / sr;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / (2.0 * q);
        const double A = dbToGain (gainDb * 0.5);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

        switch (type)
        {
            case Type::lowPass:  b0 = (1 - cw) / 2; b1 = 1 - cw;      b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::highPass: b0 = (1 + cw) / 2; b1 = -(1 + cw);   b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::bandPass: b0 = alpha;        b1 = 0;           b2 = -alpha;       a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break; // 0 dB peak gain
            case Type::peak:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
            case Type::lowShelf:
            {
                const double t = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + t); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - t);
                a0 = (A + 1) + (A - 1) * cw + t;       a1 = -2 * ((A - 1) + (A + 1) * cw);    a2 = (A + 1) + (A - 1) * cw - t;
                break;
            }
            case Type::highShelf:
            {
                const double t = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + t); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - t);
                a0 = (A + 1) - (A - 1) * cw + t;       a1 = 2 * ((A - 1) - (A + 1) * cw);     a2 = (A + 1) - (A - 1) * cw - t;
                break;
            }
        }
        B0 = b0 / a0; B1 = b1 / a0; B2 = b2 / a0; A1 = a1 / a0; A2 = a2 / a0;
    }

    inline float process (float x)
    {
        const double y = B0 * x + z1;
        z1 = B1 * x - A1 * y + z2;
        z2 = B2 * x - A2 * y;
        if (std::abs (z1) < 1e-18) z1 = 0.0;
        if (std::abs (z2) < 1e-18) z2 = 0.0;
        return (float) y;
    }

    double B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0, z1 = 0, z2 = 0;
};

// ------------------------------------------------- 2x oversampled shaper
// Windowed-sinc halfband-style FIR (65 taps at 2x rate). Each FIR delays
// 32 samples at 2x = 16 at 1x, so the pair delays exactly 32 samples.
struct OversampledShaper
{
    static constexpr int kTaps = 65;
    static constexpr int kLatency = 32;

    void prepare()
    {
        const double fc = 0.25; // cycles/sample at 2x rate (= sr/2 at 1x)
        double sum = 0.0;
        for (int n = 0; n < kTaps; ++n)
        {
            const double m = n - (kTaps - 1) / 2.0;
            const double sinc = (std::abs (m) < 1e-9) ? 2.0 * fc
                                : std::sin (2.0 * 3.141592653589793 * fc * m) / (3.141592653589793 * m);
            const double w = 0.42 - 0.5 * std::cos (2.0 * 3.141592653589793 * n / (kTaps - 1))
                           + 0.08 * std::cos (4.0 * 3.141592653589793 * n / (kTaps - 1)); // Blackman
            h[(size_t) n] = sinc * w;
            sum += h[(size_t) n];
        }
        for (auto& v : h) v /= sum;
        reset();
    }

    void reset()
    {
        inHist.fill (0.0f);
        osHist.fill (0.0f);
        inPos = osPos = 0;
    }

    // shapeFn(float) -> float, applied at 2x rate.
    template <typename ShapeFn>
    inline float process (float x, ShapeFn&& shape)
    {
        inHist[(size_t) inPos] = x;
        // Upsample: two polyphase outputs (gain 2 to compensate zero-stuffing).
        float up[2] = { 0.0f, 0.0f };
        for (int phase = 0; phase < 2; ++phase)
        {
            double acc = 0.0;
            for (int k = phase; k < kTaps; k += 2)
            {
                const int age = (k - phase) / 2;
                const int idx = (inPos - age + 64) & 63;
                acc += h[(size_t) k] * inHist[(size_t) idx];
            }
            up[phase] = (float) (2.0 * acc);
        }
        inPos = (inPos + 1) & 63;

        for (int phase = 0; phase < 2; ++phase)
        {
            osHist[(size_t) osPos] = shape (up[phase]);
            osPos = (osPos + 1) & 127;
        }
        // Downsample: convolve the 2x history, take one output per input.
        double acc = 0.0;
        for (int k = 0; k < kTaps; ++k)
        {
            const int idx = (osPos - 1 - k + 256) & 127;
            acc += h[(size_t) k] * osHist[(size_t) idx];
        }
        return (float) acc;
    }

    std::array<double, kTaps> h {};
    std::array<float, 64> inHist {};
    std::array<float, 128> osHist {};
    int inPos = 0, osPos = 0;
};

// ------------------------------------------------------------------ Params
struct Params
{
    int source = 0;    // 0..8
    int preamp = 0;    // 0..15
    int target = 0;    // 0..17
    float drive = 35.0f, bass = -2.0f, treble = -3.0f;
    float air = 45.0f; int airFreqIdx = 2;              // 5/10/15/20/40 kHz
    float deess = 55.0f, deessFreq = 7400.0f;
    float micLoad = 1200.0f, recordedLoad = 2200.0f;    // ohms
    float rescue = 62.0f, mix = 100.0f, outputDb = -1.5f;
    bool bypass = false;
};

// ---------------------------------------------------------------- Profiles
struct SourceProfile
{
    float hpf, peakFreq, peakGain, peakQ, shelfFreq, shelfGain;
    bool shelfHigh;
    float loadStrength;  // how much impedance loading audibly matters
    float sourceZ;       // nominal source impedance, ohms
    float presenceFreq;  // where load damping shows up
};

// Cheap USB, Phone, No-Name Dynamic, Headset, Laptop, Lavalier,
// Stage Dynamic, Ribbon, Clean Condenser
inline const std::array<SourceProfile, 9>& sourceProfiles()
{
    static const std::array<SourceProfile, 9> p {{
        {  90, 6500, -3.5f, 1.0f, 9000, -2.5f, true,  0.20f, 100, 6500 },
        { 120, 3200, -2.5f, 0.9f,  220,  2.0f, false, 0.15f, 100, 3500 },
        {  80,  400, -3.0f, 0.9f, 5000,  3.0f, true,  0.85f, 250, 4500 },
        { 100, 1800, -3.5f, 1.0f, 6000,  2.0f, true,  0.25f, 150, 4000 },
        { 140,  550, -4.0f, 1.0f,  200,  2.5f, false, 0.20f, 100, 3500 },
        {  90,  350, -2.5f, 0.9f, 5000,  2.5f, true,  0.30f, 150, 5000 },
        {  75, 5000, -1.5f, 1.0f,  180, -1.0f, false, 0.90f, 200, 5000 },
        {  60, 8000,  1.5f, 0.8f, 10000, 2.0f, true,  1.00f, 300, 8000 },
        {  70, 6000, -0.8f, 0.9f, 10000, 0.8f, true,  0.15f,  80, 7000 },
    }};
    return p;
}

struct TargetProfile { float f1, g1; bool high1; float f2, g2; bool high2; };
// Keep Mine, Broadcast, Warm Condenser, Bright Pop, Smooth Ribbon,
// Podcast Voice, Crystal Clear, Dark Velvet, Telephone, Stadium Voice,
// Radio Host, ASMR Whisper, Rock Shout, Soul Vintage, Trap Vocal,
// Choir Blend, News Anchor, Megaphone
inline const std::array<TargetProfile, 18>& targetProfiles()
{
    static const std::array<TargetProfile, 18> p {{
        { 200, 0.0f, false, 8000,  0.0f, true },
        { 180, 2.0f, false, 3000,  1.5f, true },
        { 200, 1.5f, false, 9000, -1.0f, true },
        { 4500, 2.0f, true, 10000, 2.5f, true },
        { 5000, -2.0f, true, 8000, -2.5f, true },
        { 150, 1.5f, false, 4000,  2.0f, true },
        { 300, -1.5f, false, 12000, 3.0f, true },
        { 180, 2.5f, false, 6000, -3.0f, true },
        { 400, -6.0f, false, 3000, -6.0f, true },
        { 160, 2.5f, false, 6000,  2.0f, true },
        { 200, 1.0f, false, 3500,  2.5f, true },
        { 250, -1.0f, false, 9000, 1.5f, true },
        { 300, -2.0f, false, 5000, 3.0f, true },
        { 220, 2.0f, false, 7000, -1.5f, true },
        { 350, -2.5f, false, 11000, 3.5f, true },
        { 180, 1.0f, false, 8000, -1.0f, true },
        { 250, 0.5f, false, 4000,  1.5f, true },
        { 500, -8.0f, false, 2500, -4.0f, true },
    }};
    return p;
}

struct PreampProfile
{
    float bias;        // asymmetry -> even harmonics
    float driveScale;
    float hardness;    // 0 = soft tanh, 1 = harder knee blend
    float preLowDb, postLowDb;     // LF into saturation (freq-dependent drive)
    float preHighDb, postHighDb;
};
// Brit Transformer, Yank Punch, Tube Glow, Clean Console,
// FET Snap, Tape Warmth, Op-Amp Bite, Germanium Growl, Nickel Shine,
// Carbon Crunch, Honey Glow, Steel Punch, Amber Warmth, Crystal Path,
// Rusty Nail, Silk Road
inline const std::array<PreampProfile, 16>& preampProfiles()
{
    static const std::array<PreampProfile, 16> p {{
        { 0.18f, 1.00f, 0.25f,  2.0f, -1.2f,  0.5f,  0.8f },
        { 0.08f, 1.10f, 0.65f, -2.0f,  1.5f,  1.5f, -0.5f },
        { 0.30f, 0.90f, 0.05f,  1.5f, -0.8f, -2.0f,  1.2f },
        { 0.04f, 0.45f, 0.35f,  0.0f,  0.0f,  0.0f,  0.0f },
        { 0.05f, 1.25f, 0.85f, -3.0f,  2.0f,  2.0f, -1.0f },
        { 0.22f, 0.85f, 0.10f,  3.0f, -2.0f, -3.0f,  1.5f },
        { 0.02f, 1.15f, 0.75f, -1.5f,  1.0f,  3.0f, -1.5f },
        { 0.35f, 1.05f, 0.45f,  2.5f, -1.5f, -1.0f,  0.5f },
        { 0.06f, 0.95f, 0.30f, -1.0f,  0.5f,  2.5f,  0.5f },
        { 0.28f, 1.20f, 0.70f,  1.0f, -0.5f,  1.0f, -1.0f },
        { 0.32f, 0.80f, 0.08f,  2.5f, -1.5f, -2.5f,  1.5f },
        { 0.10f, 1.30f, 0.80f, -2.5f,  2.0f,  1.5f, -0.5f },
        { 0.24f, 0.88f, 0.15f,  2.0f, -1.0f, -1.5f,  1.0f },
        { 0.03f, 0.60f, 0.25f,  0.0f,  0.0f,  1.5f,  0.5f },
        { 0.38f, 1.35f, 0.90f,  3.0f, -2.0f,  2.0f, -2.0f },
        { 0.15f, 0.75f, 0.12f,  1.0f, -0.5f,  0.5f,  1.0f },
    }};
    return p;
}

// ------------------------------------------------------------------ Engine
struct Engine
{
    static constexpr int kLatency = OversampledShaper::kLatency;
    static constexpr int kChunk = 1024;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        channels = std::max (1, std::min (2, numChannels));
        for (auto& ch : chan) ch.prepare();
        dryDelay.assign ((size_t) channels, std::vector<float> (kLatency, 0.0f));
        dryPos = 0;
        envPre = envMain = 0.0f;
        kPre = kMain = 0.0f;
        smoothedInit = false;
        updateCoeffs (true);
    }

    void reset()
    {
        for (auto& ch : chan) ch.reset();
        for (auto& d : dryDelay) std::fill (d.begin(), d.end(), 0.0f);
        envPre = envMain = kPre = kMain = 0.0f;
    }

    // In-place processing. channelsData[ch][i].
    void process (float* const* data, int numChannels, int numSamples, const Params& p)
    {
        const int nch = std::max (1, std::min (channels, numChannels));
        smoothParams (p, numSamples);
        updateCoeffs (false);

        const auto& prof = preampProfiles()[(size_t) clampi (cur.preamp, 0, 15)];
        const float driveNorm = cur.drive / 100.0f;
        const float g = 1.0f + std::pow (driveNorm, 1.5f) * 6.5f * prof.driveScale;
        // Bias is NOT multiplied by g, otherwise the DC-removal normalisation
        // explodes at high drive. b stays modest: even harmonics, sane level.
        const float b = prof.bias * (0.5f + driveNorm) * 1.2f;
        const float tanhB = std::tanh (b);
        const float norm = 1.0f / std::max (0.55f, 1.0f - tanhB * tanhB);
        // Auto gain compensation: Drive adds harmonics, not just loudness.
        const float comp = 1.0f / (1.0f + 0.70f * std::pow (g - 1.0f, 0.80f));
        const float hardness = prof.hardness;

        auto shape = [&] (float x) -> float
        {
            const float soft = (std::tanh (g * x + b) - tanhB) * norm;
            const float u = clampf (g * 0.55f * x + b * 0.6f, -1.6f, 1.6f);
            const float hard = u - u * u * u / 3.0f; // cubic soft clip
            return (soft * (1.0f - hardness) + hard * 0.9f * hardness) * comp;
        };

        const float mixG = cur.mix / 100.0f;
        const float outG = (float) dbToGain (cur.outputDb);
        const float loadCompG = (float) dbToGain (loadCompDb);

        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (kChunk, numSamples - done);

            // Stage A: correction + pre de-ess + circuit tone (pre part)
            for (int i = 0; i < n; ++i)
            {
                float detIn = 0.0f;
                for (int ch = 0; ch < nch; ++ch)
                {
                    auto& c = chan[(size_t) ch];
                    float x = data[ch][done + i];
                    if (! std::isfinite (x)) x = 0.0f;
                    x = c.srcHpf.process (x);
                    x = c.srcPeak.process (x);
                    x = c.srcShelf.process (x);
                    x = c.loadPeak.process (x);
                    x = c.loadHigh.process (x);
                    x = c.loadLow.process (x);
                    x *= loadCompG;
                    x = c.tgt1.process (x);
                    x = c.tgt2.process (x);
                    tmp[(size_t) ch][(size_t) i] = x;
                    detIn = std::max (detIn, std::abs (c.detPre.process (x)));
                }
                const float k = deessGain (detIn, envPre, kPre, 0.35f);
                for (int ch = 0; ch < nch; ++ch)
                {
                    auto& c = chan[(size_t) ch];
                    float x = tmp[(size_t) ch][(size_t) i];
                    x -= k * c.bandPre.process (x);          // gentle pre de-ess
                    x = c.bassPre.process (x);
                    x = c.treblePre.process (x);
                    x = c.preLow.process (x);
                    x = c.preHigh.process (x);
                    tmp[(size_t) ch][(size_t) i] = x;
                }
            }

            // Saturation (2x oversampled)
            for (int ch = 0; ch < nch; ++ch)
                for (int i = 0; i < n; ++i)
                    tmp[(size_t) ch][(size_t) i] =
                        chan[(size_t) ch].shaper.process (tmp[(size_t) ch][(size_t) i], shape);

            // Stage B: tone (post part) + Air + main de-ess + mix/output
            for (int i = 0; i < n; ++i)
            {
                float detIn = 0.0f;
                for (int ch = 0; ch < nch; ++ch)
                {
                    auto& c = chan[(size_t) ch];
                    float x = tmp[(size_t) ch][(size_t) i];
                    x = c.bassPost.process (x);
                    x = c.treblePost.process (x);
                    x = c.postLow.process (x);
                    x = c.postHigh.process (x);
                    x = c.airShelf.process (x);
                    tmp[(size_t) ch][(size_t) i] = x;
                    detIn = std::max (detIn, std::abs (c.detMain.process (x)));
                }
                const float k = deessGain (detIn, envMain, kMain, 1.0f);
                for (int ch = 0; ch < nch; ++ch)
                {
                    auto& c = chan[(size_t) ch];
                    float wet = tmp[(size_t) ch][(size_t) i];
                    wet -= k * c.bandMain.process (wet);     // main de-ess
                    float dryIn = data[ch][done + i];
                    if (! std::isfinite (dryIn)) dryIn = 0.0f;
                    auto& dly = dryDelay[(size_t) ch];
                    const float dry = dly[(size_t) dryPos];
                    dly[(size_t) dryPos] = dryIn;
                    float out = cur.bypass ? dry
                                           : (dry * (1.0f - mixG) + wet * mixG) * outG;
                    if (! std::isfinite (out)) out = 0.0f;
                    data[ch][done + i] = clampf (out, -4.0f, 4.0f);
                }
                dryPos = (dryPos + 1) % kLatency;
            }
            done += n;
        }
    }

private:
    static int clampi (int v, int lo, int hi) { return std::max (lo, std::min (hi, v)); }

    struct Channel
    {
        Biquad srcHpf, srcPeak, srcShelf;
        Biquad loadPeak, loadHigh, loadLow;
        Biquad tgt1, tgt2;
        Biquad detPre, bandPre, detMain, bandMain;
        Biquad bassPre, treblePre, bassPost, treblePost;
        Biquad preLow, preHigh, postLow, postHigh, airShelf;
        OversampledShaper shaper;

        void prepare() { shaper.prepare(); reset(); }
        void reset()
        {
            Biquad* all[] = { &srcHpf, &srcPeak, &srcShelf, &loadPeak, &loadHigh, &loadLow,
                              &tgt1, &tgt2, &detPre, &bandPre, &detMain, &bandMain,
                              &bassPre, &treblePre, &bassPost, &treblePost,
                              &preLow, &preHigh, &postLow, &postHigh, &airShelf };
            for (auto* b : all) b->reset();
            shaper.reset();
        }
    };

    // Returns band-subtraction coefficient k (0 = no cut, 0.75 ~= -12 dB in band).
    float deessGain (float detAbs, float& env, float& kSmooth, float stageScale)
    {
        const float attack = 1.0f - std::exp (-1.0f / (0.0015f * (float) sr));
        const float release = 1.0f - std::exp (-1.0f / (0.060f * (float) sr));
        env += (detAbs > env ? attack : release) * (detAbs - env);

        const float amount = cur.deess / 100.0f;
        float target = 0.0f;
        if (amount > 0.001f)
        {
            const float envDb = 20.0f * std::log10 (std::max (env, 1e-7f));
            const float threshDb = -14.0f - amount * 26.0f;      // -14 .. -40 dB
            const float over = clampf ((envDb - threshDb) / 16.0f, 0.0f, 1.0f);
            target = 0.75f * amount * over * stageScale;          // capped ~12 dB
        }
        const float kAtk = 1.0f - std::exp (-1.0f / (0.002f * (float) sr));
        const float kRel = 1.0f - std::exp (-1.0f / (0.050f * (float) sr));
        kSmooth += (target > kSmooth ? kAtk : kRel) * (target - kSmooth);
        return kSmooth;
    }

    void smoothParams (const Params& p, int numSamples)
    {
        if (! smoothedInit) { cur = p; smoothedInit = true; return; }
        const float t = 1.0f - std::exp (-(float) numSamples / (0.020f * (float) sr));
        auto sm = [t] (float& v, float target) { v += t * (target - v); };
        sm (cur.drive, p.drive);   sm (cur.bass, p.bass);     sm (cur.treble, p.treble);
        sm (cur.air, p.air);       sm (cur.deess, p.deess);   sm (cur.deessFreq, p.deessFreq);
        sm (cur.rescue, p.rescue); sm (cur.mix, p.mix);       sm (cur.outputDb, p.outputDb);
        // Log-domain smoothing for impedances.
        cur.micLoad = std::exp (std::log (cur.micLoad) + t * (std::log (p.micLoad) - std::log (cur.micLoad)));
        cur.recordedLoad = std::exp (std::log (cur.recordedLoad) + t * (std::log (p.recordedLoad) - std::log (cur.recordedLoad)));
        cur.source = p.source; cur.preamp = p.preamp; cur.target = p.target;
        cur.airFreqIdx = p.airFreqIdx; cur.bypass = p.bypass;
    }

    void updateCoeffs (bool force)
    {
        (void) force;
        const auto& src = sourceProfiles()[(size_t) clampi (cur.source, 0, 8)];
        const auto& tgt = targetProfiles()[(size_t) clampi (cur.target, 0, 17)];
        const auto& pre = preampProfiles()[(size_t) clampi (cur.preamp, 0, 15)];
        const float rescue = cur.rescue / 100.0f;

        // Mic Load correction: recorded load -> target load.
        const double ratio = std::log2 ((double) cur.micLoad / (double) cur.recordedLoad);
        const double s = src.loadStrength;
        const double presenceDb = clampf ((float) (ratio * 3.5 * s), -6.0f, 6.0f);
        const double hfDb = clampf ((float) (ratio * 2.0 * s), -4.0f, 4.0f);
        const double lfDb = clampf ((float) (-ratio * 0.8 * s), -2.5f, 2.5f);
        // Divider level change, compensated so it reads as tone, not volume.
        const double divTarget = cur.micLoad / (cur.micLoad + src.sourceZ);
        const double divRecorded = cur.recordedLoad / (cur.recordedLoad + src.sourceZ);
        loadCompDb = clampf ((float) (-20.0 * std::log10 (divTarget / divRecorded) * s), -6.0f, 6.0f);

        static constexpr double airFreqs[5] = { 5000, 10000, 15000, 20000, 40000 };
        // Shelf corner sits below the named frequency so the broad tail is
        // already working in the audible top octave (air-band behaviour),
        // and the 40 kHz setting still lifts HF at 44.1/48 kHz.
        const double airFreq = std::min (airFreqs[clampi (cur.airFreqIdx, 0, 4)] * 0.6, sr * 0.35);
        const double airDb = cur.air / 100.0 * 12.0;
        const double deessFreq = std::min ((double) cur.deessFreq, sr * 0.45);

        for (int ch = 0; ch < channels; ++ch)
        {
            auto& c = chan[(size_t) ch];
            c.srcHpf.set (Biquad::Type::highPass, sr, src.hpf, 0.707, 0);
            c.srcPeak.set (Biquad::Type::peak, sr, src.peakFreq, src.peakQ, src.peakGain * rescue);
            c.srcShelf.set (src.shelfHigh ? Biquad::Type::highShelf : Biquad::Type::lowShelf,
                            sr, src.shelfFreq, 0.707, src.shelfGain * rescue);
            c.loadPeak.set (Biquad::Type::peak, sr, src.presenceFreq, 0.9, presenceDb);
            c.loadHigh.set (Biquad::Type::highShelf, sr, 8000, 0.707, hfDb);
            c.loadLow.set (Biquad::Type::lowShelf, sr, 150, 0.707, lfDb);
            c.tgt1.set (tgt.high1 ? Biquad::Type::highShelf : Biquad::Type::lowShelf, sr, tgt.f1, 0.707, tgt.g1);
            c.tgt2.set (tgt.high2 ? Biquad::Type::highShelf : Biquad::Type::lowShelf, sr, tgt.f2, 0.707, tgt.g2);
            c.detPre.set (Biquad::Type::bandPass, sr, deessFreq, 0.9, 0);
            c.bandPre.set (Biquad::Type::bandPass, sr, deessFreq, 0.9, 0);
            c.detMain.set (Biquad::Type::bandPass, sr, deessFreq, 0.9, 0);
            c.bandMain.set (Biquad::Type::bandPass, sr, deessFreq, 0.9, 0);
            // Circuit tone: part before saturation (saturates more), part after.
            c.bassPre.set (Biquad::Type::lowShelf, sr, 100, 0.707, cur.bass * 0.55);
            c.bassPost.set (Biquad::Type::lowShelf, sr, 100, 0.707, cur.bass * 0.45);
            c.treblePre.set (Biquad::Type::highShelf, sr, 7000, 0.707, cur.treble * 0.5);
            c.treblePost.set (Biquad::Type::highShelf, sr, 7000, 0.707, cur.treble * 0.5);
            c.preLow.set (Biquad::Type::lowShelf, sr, 200, 0.707, pre.preLowDb);
            c.postLow.set (Biquad::Type::lowShelf, sr, 200, 0.707, pre.postLowDb);
            c.preHigh.set (Biquad::Type::highShelf, sr, 6000, 0.707, pre.preHighDb);
            c.postHigh.set (Biquad::Type::highShelf, sr, 6000, 0.707, pre.postHighDb);
            c.airShelf.set (Biquad::Type::highShelf, sr, airFreq, 0.5, airDb);
        }
    }

    double sr = 48000.0;
    int channels = 2;
    std::array<Channel, 2> chan;
    std::array<std::array<float, kChunk>, 2> tmp {};
    std::vector<std::vector<float>> dryDelay;
    int dryPos = 0;
    float envPre = 0, envMain = 0, kPre = 0, kMain = 0;
    float loadCompDb = 0;
    Params cur;
    bool smoothedInit = false;
};

} // namespace airmike

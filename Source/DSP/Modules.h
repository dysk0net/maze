#pragma once
#include <JuceHeader.h>

namespace maze
{
// ---------------------------------------------------------------------------
// Primitive DSP building blocks. All audio is bipolar +-1, CV in volts (+-5).
// ---------------------------------------------------------------------------

struct SineOsc
{
    double phase = 0.0;

    // Through-zero capable: freq may go negative, phase keeps integrating.
    float process (float freq, float sampleRate)
    {
        phase += juce::MathConstants<double>::twoPi * (double) freq / (double) sampleRate;
        phase = std::fmod (phase, juce::MathConstants<double>::twoPi);
        return (float) std::sin (phase);
    }

    void reset() { phase = 0.0; }
};

struct TriangleOsc
{
    double phase = 0.0;   // 0..1
    bool   syncHeld = false;

    // Hard sync: while the sync gate is high the phase is held at zero.
    float process (float freq, float sampleRate, bool syncGate)
    {
        if (syncGate)
        {
            phase = 0.0;
            syncHeld = true;
            return -1.0f;
        }
        if (syncHeld)
        {
            syncHeld = false;
            phase = 0.0;
        }

        phase += (double) freq / (double) sampleRate;
        phase = std::fmod (phase, 1.0);
        if (phase < 0.0)
            phase += 1.0;

        float p = (float) phase;
        return 4.0f * std::abs (p - 0.5f) - 1.0f;
    }

    void reset() { phase = 0.0; syncHeld = false; }
};

struct NoiseGen
{
    uint32_t state = 0x12345678u;

    float white()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return ((float) (state & 0x00ffffffu) / 8388608.0f) - 1.0f;
    }
};

// Variable-tone noise: tilt between dark (one-pole LP) and bright (HP).
struct ToneNoise
{
    NoiseGen rng;
    float lp = 0.0f;

    // tone: 0 = dark, 0.5 = neutral, 1 = bright
    float process (float tone, float sampleRate)
    {
        float w = rng.white();
        float fc = 120.0f * std::pow (10.0f, tone * 3.0f);   // ~120 Hz .. ~120 kHz
        float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * fc / sampleRate);
        lp += a * (w - lp);
        float hp = w - lp;
        float t = juce::jlimit (0.0f, 1.0f, (tone - 0.35f) * 2.0f);
        return (1.0f - t) * lp + t * hp * 1.4f;
    }
};

// Diode/transistor-style serpentine wavefolder.
// fold: 0 = clean ... 1 = fully folded. bias: DC offset in +-1.
struct WaveFolder
{
    static float serpentine (float x)
    {
        // triangle fold with period 4, value 0 at x = 0, +-1 at x = +-1
        float a = x * 0.25f + 0.25f;
        float t = a - std::floor (a);
        return t < 0.5f ? t * 4.0f - 1.0f : 3.0f - t * 4.0f;
    }

    float process (float x, float fold, float bias)
    {
        fold = juce::jlimit (0.0f, 1.0f, fold);
        float g = 1.0f + fold * 5.0f;
        float v = serpentine (g * x + bias * 2.0f);
        float soft = std::tanh (1.5f * (g * x + bias * 2.0f));
        // blend shaped + folded so low fold amounts stay smooth
        float mixed = (1.0f - fold) * x + fold * (0.6f * v + 0.4f * soft);
        return juce::jlimit (-1.2f, 1.2f, mixed);
    }
};

// 2-pole state-variable filter morphing lowpass <-> bandpass.
// (Chamberlin topology: smooth, no bass loss as resonance rises.)
struct StateVariableFilter
{
    float low = 0.0f, band = 0.0f;

    // cutoffHz, resonance 0..1 (q from 0.6 up to near self-oscillation),
    // modeMix 0 = LP ... 1 = BP
    float process (float x, float cutoffHz, float resonance, float modeMix, float sampleRate)
    {
        float f = 2.0f * std::sin (juce::MathConstants<float>::pi
                                   * juce::jlimit (10.0f, sampleRate * 0.45f, cutoffHz) / sampleRate);
        float q = 1.0f / juce::jmap (resonance, 0.0f, 1.0f, 1.4f, 0.08f);

        low += f * band;
        float high = x - low - q * band;
        band += f * high;

        return (1.0f - modeMix) * low + modeMix * band;
    }

    void reset() { low = band = 0.0f; }
};

// Decay-only envelope generator: 10 ms .. 5 s exponential fall.
struct DecayEG
{
    float env = 0.0f;

    void trigger() { env = 1.0f; }

    float process (float decay01, float dt)
    {
        float tau = 0.010f * std::pow (500.0f, juce::jlimit (0.0f, 1.0f, decay01));
        env *= std::exp (-dt / tau);
        if (env < 1.0e-4f)
            env = 0.0f;
        return env;
    }
};

// Soft saturating mixer channel: unity at level = 1.0, overdrive beyond.
inline float saturateChannel (float x, float level)
{
    float drive = 1.0f + std::max (0.0f, level - 1.0f) * 2.2f;
    return std::tanh (x * level * drive);
}

// one-pole smoother for control signals (patch CV, parameters)
struct Smoother
{
    float value = 0.0f;
    void set (float v) { value = v; }
    float next (float target, float dt, float tc = 0.015f)
    {
        value += (target - value) * (1.0f - std::exp (-dt / tc));
        return value;
    }
};

// scale table (16 entries) for the generative sequencers
inline const std::vector<std::vector<int>>& scaleTable()
{
    static const std::vector<std::vector<int>> scales =
    {
        {},                                        // 0 chromatic
        { 0, 2, 4, 5, 7, 9, 11 },                  // 1 major
        { 0, 2, 3, 5, 7, 8, 10 },                  // 2 natural minor
        { 0, 2, 3, 5, 7, 9, 10 },                  // 3 dorian
        { 0, 1, 3, 5, 7, 8, 10 },                  // 4 phrygian
        { 0, 2, 4, 6, 7, 9, 11 },                  // 5 lydian
        { 0, 2, 4, 5, 7, 9, 10 },                  // 6 mixolydian
        { 0, 1, 3, 5, 6, 8, 10 },                  // 7 locrian
        { 0, 2, 3, 5, 7, 8, 11 },                  // 8 harmonic minor
        { 0, 2, 3, 5, 7, 9, 11 },                  // 9 melodic minor
        { 0, 2, 4, 7, 9 },                         // 10 major pentatonic
        { 0, 3, 5, 7, 10 },                        // 11 minor pentatonic
        { 0, 2, 3, 5, 7, 9, 10 },                  // 12 minor 7th
        { 0, 3, 5, 6, 7, 10 },                     // 13 blues
        { 0, 2, 4, 6, 8, 10 },                     // 14 whole tone
        { 0, 2, 3, 5, 6, 8, 9, 11 }                // 15 diminished
    };
    return scales;
}

inline const char* const scaleNames[] =
{
    "Chromatic", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian",
    "Locrian", "Harm. Minor", "Mel. Minor", "Maj Pent.", "Min Pent.",
    "Min 7th", "Blues", "Whole Tone", "Diminished"
};

// snap a voltage (+-5 V) to a scale, spanning +-rangeOct/2 octaves.
inline float quantizeVolts (float v, int scale, int rangeOct)
{
    float semi = v * 12.0f * (float) rangeOct / 10.0f;
    int s = juce::jlimit (0, 15, scale);
    const auto& sc = scaleTable()[(size_t) s];
    if (sc.empty())
        return juce::roundToInt (semi) / 12.0f;

    int oct = static_cast<int> (std::floor (semi / 12.0f));
    float rem = semi - (float) oct * 12.0f;
    int best = sc[0];
    float bestDist = 100.0f;
    for (int iv : sc)
    {
        float d = std::abs (rem - (float) iv);
        if (d < bestDist) { bestDist = d; best = iv; }
    }
    if (rem - (float) best > 6.0f) oct += 1;   // wrap-around preferred
    return ((float) oct * 12.0f + (float) best) / 12.0f;
}
} // namespace maze

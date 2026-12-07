#pragma once
#include <JuceHeader.h>
#include "DSP/Modules.h"

namespace maze
{
// ---------------------------------------------------------------------------
// Generative 8-step sequencer modeled on a shift register: every active BIT
// owns a random +-5 V value; flipping a bit on re-rolls its value (unless the
// buffer is frozen), bit shift rotates the buffer, probability re-corrupts
// values as the loop passes.
// ---------------------------------------------------------------------------
class GenerativeSeq
{
public:
    static constexpr int maxSteps = 8;

    void setBit (int i, bool on, bool frozen)
    {
        i = juce::jlimit (0, maxSteps - 1, i);
        bool was = bits[(size_t) i];
        bits[(size_t) i] = on;
        if (on && ! was && ! frozen)
            volts[(size_t) i] = randomVolts();
    }

    bool getBit (int i) const { return bits[(size_t) juce::jlimit (0, maxSteps - 1, i)]; }

    void bitShift()   // rotate value buffer one step (musical mutation)
    {
        float last = volts[(size_t) maxSteps - 1];
        for (int i = maxSteps - 1; i > 0; --i)
            volts[(size_t) i] = volts[(size_t) (i - 1)];
        volts[0] = last;
    }

    void reRoll()     // BIT FLIP button: re-randomize every active bit
    {
        for (int i = 0; i < maxSteps; ++i)
            if (bits[(size_t) i])
                volts[(size_t) i] = randomVolts();
    }

    // advance the sequencer; returns true when a new step was entered.
    // externalClock uses the rising edge of externalGate (0..5 V).
    bool advance (float dt, float bpm, int length, bool externalClock, float externalGate,
                  bool bitFlipRising)
    {
        bool stepped = false;
        int len = juce::jlimit (1, maxSteps, length);

        bool clocked = false;
        if (externalClock)
        {
            bool g = externalGate > 2.5f;
            clocked = g && ! prevExtGate;
            prevExtGate = g;
            clockPhase = 0.0f;
        }
        else
        {
            clockPhase += dt * (bpm / 60.0f);
            if (clockPhase >= 1.0f)
            {
                clockPhase = std::fmod (clockPhase, 1.0f);
                clocked = true;
            }
        }

        if (bitFlipRising && ! frozen)
            setBit (step, ! getBit (step), false);

        if (clocked)
        {
            step = (step + 1) % len;
            stepped = true;

            if (probability > 0.0f && ! frozen)
                for (int i = 0; i < maxSteps; ++i)
                    if (bits[(size_t) i] && rng.nextFloat() < probability)
                        volts[(size_t) i] = randomVolts();
        }
        return stepped;
    }

    void stepOnce()   // MIDI clock beat
    {
        int len = juce::jlimit (1, maxSteps, cachedLength);
        step = (step + 1) % len;
    }

    void reset() { step = 0; clockPhase = 0.0f; prevExtGate = false; }

    int currentStep() const { return step; }

    // value of the current step in volts (quantized when qtz = true)
    float currentValue (bool qtz, int scale, int rangeOct) const
    {
        int len = juce::jlimit (1, maxSteps, cachedLength);
        int s = step % len;
        if (! bits[(size_t) s])
            return 0.0f;
        float v = volts[(size_t) s];
        return qtz ? quantizeVolts (v, scale, rangeOct) : v;
    }

    void setProbability (float p) { probability = p; }
    void setFrozen (bool f) { frozen = f; }
    void setLength (int l) { cachedLength = juce::jlimit (1, maxSteps, l); }

    juce::Random rng { juce::Random::getSystemRandom().nextInt64() };

    bool frozen = false;
    float probability = 0.0f;

private:
    float randomVolts() { return rng.nextFloat() * 10.0f - 5.0f; }

    std::array<bool, 8>  bits  {};
    std::array<float, 8> volts {};
    int step = 0;
    int cachedLength = 8;
    float clockPhase = 0.0f;
    bool prevExtGate = false;
};

// Both sequencers, plus the 16-step chain (LINK) option.
class SequencerPair
{
public:
    void advance (float dt, float bpm,
                  bool ext1, float gate1, bool ext2, float gate2,
                  bool flipRise1, bool flipRise2, bool link16,
                  bool& stepped1, bool& stepped2)
    {
        stepped1 = false;
        stepped2 = false;

        if (link16)
        {
            stepped1 = a.advance (dt, bpm, 8, ext1, gate1, flipRise1);

            if (stepped1)
            {
                b.stepOnce();
                stepped2 = true;
            }
        }
        else
        {
            stepped1 = a.advance (dt, bpm, aLen, ext1, gate1, flipRise1);
            stepped2 = b.advance (dt, bpm, bLen, ext2, gate2, flipRise2);
        }
    }

    void setLengths (int l1, int l2) { aLen = l1; bLen = l2; }

    void reset() { a.reset(); b.reset(); }

    GenerativeSeq a, b;

private:
    int aLen = 8, bLen = 8;
};
} // namespace maze

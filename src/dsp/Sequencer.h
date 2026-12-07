// maze - generative dual sequencer + 16-mode quantizer.
// (c) dyskonnekt.
#pragma once
#include "MazeCommon.h"
#include <cmath>
#include <cstdint>

namespace maze
{
// ----------------------------------------------------------------------------
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 0x9E3779B9u; }
    uint32_t next()
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return s;
    }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
};

// ----------------------------------------------------------------------------
// Quantizer: maps a voltage (1 V = 1 octave) to the nearest note of a scale.
// ----------------------------------------------------------------------------
struct Scale { int n; int pc[12]; };

inline const Scale& scaleFor(int mode)
{
    static const Scale t[16] = {
        { 12, { 0,1,2,3,4,5,6,7,8,9,10,11 } },        // 0 unquantized (unused)
        { 12, { 0,1,2,3,4,5,6,7,8,9,10,11 } },        // chromatic
        { 7,  { 0,2,4,5,7,9,11 } },                   // major
        { 5,  { 0,2,4,7,9 } },                        // pentatonic (major)
        { 7,  { 0,2,3,5,7,9,11 } },                   // melodic minor
        { 7,  { 0,2,3,5,7,8,11 } },                   // harmonic minor
        { 8,  { 0,2,3,5,6,8,9,11 } },                 // diminished (whole-half)
        { 6,  { 0,2,4,6,8,10 } },                     // whole tone
        { 5,  { 0,2,3,7,8 } },                        // hirajoshi
        { 4,  { 0,5,7,10 } },                         // 7sus4
        { 4,  { 0,4,7,11 } },                         // maj7
        { 6,  { 0,2,4,7,9,11 } },                     // maj13 (1 3 5 6 7 9)
        { 4,  { 0,3,7,10 } },                         // min7
        { 6,  { 0,2,3,5,7,10 } },                     // min11 (1 b3 4 5 b7 9)
        { 7,  { 0,2,3,5,7,8,10 } },                   // hang drum (D-kurd/minor)
        { 4,  { 0,3,6,9 } },                          // quads (minor 3rds)
    };
    return t[mode < 0 ? 0 : (mode > 15 ? 15 : mode)];
}

inline float quantizeVolts(float v, int mode)
{
    if (mode <= 0) return v;
    const Scale& sc = scaleFor(mode);
    float n = v * 12.0f;
    float oct = std::floor(n / 12.0f);
    float r = n - oct * 12.0f;       // 0..12
    float best = 0, bd = 1e9f;
    for (int i = 0; i < sc.n; ++i)
    {
        float c = (float) sc.pc[i];
        float d = std::fabs(r - c);
        if (d < bd) { bd = d; best = c; }
        d = std::fabs(r - (c + 12.0f));
        if (d < bd) { bd = d; best = c + 12.0f; }
    }
    return (oct * 12.0f + best) / 12.0f;
}

// ----------------------------------------------------------------------------
struct SeqData
{
    bool  bit[8]  = { false, false, false, false, false, false, false, false };
    float volt[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    int   len = 8;
};

struct SeqSnapshot   // what BUFFER stores
{
    SeqData s[2];
    int  quant = 2;
    int  woff[2] = { 0, 0 };
    bool chained = false;
};

struct StepResult { bool trig = false; };

class SeqPair
{
public:
    SeqData s[2];
    bool chained = false;
    int  quant = 2;                 // 0..15 (index into quantName); default = Major
    int  play[2] = { 0, 0 };
    int  woff[2] = { 0, 0 };        // write head offset relative to play head
    bool fresh[2] = { true, true }; // next clock plays the current step (after reset)
    int  rot[2] = { 0, 0 };         // net right-rotations (for SHIFT+RESET undo)
    float cvHold[2] = { 0, 0 };     // raw stored voltage of the last played ON bit
    float transpose = 0.0f;         // MIDI note-on root offset (volts)
    bool unipolar = false;
    Rng  rng;
    SeqSnapshot buffer;

    // ---- addressing --------------------------------------------------------
    int ringLen() const { return s[0].len + s[1].len; }
    int span(int k) const { return chained ? ringLen() : s[k].len; }

    bool& bitRef(int k, int idx)
    {
        if (chained) return idx < s[0].len ? s[0].bit[idx] : s[1].bit[idx - s[0].len];
        return s[k].bit[idx];
    }
    float& voltRef(int k, int idx)
    {
        if (chained) return idx < s[0].len ? s[0].volt[idx] : s[1].volt[idx - s[0].len];
        return s[k].volt[idx];
    }
    bool bitAt(int k, int idx) { return bitRef(k, idx); }

    int writePos(int k) const
    {
        int sp = span(k);
        return ((play[k] + woff[k]) % sp + sp) % sp;
    }

    float randomVolt()
    {
        float u = rng.uni();
        return unipolar ? u * 5.0f : (u * 10.0f - 5.0f);
    }

    // ---- init / buffer -----------------------------------------------------
    void randomise(float density = 0.55f)
    {
        for (int k = 0; k < 2; ++k)
        {
            for (int i = 0; i < 8; ++i)
            {
                s[k].bit[i] = rng.uni() < density;
                s[k].volt[i] = randomVolt();
            }
            s[k].len = 8;
        }
        chained = false;
        quant = 2;
        woff[0] = woff[1] = 0;
        rot[0] = rot[1] = 0;
        play[0] = play[1] = 0;
        fresh[0] = fresh[1] = true;
        saveBuffer();
    }

    void saveBuffer()
    {
        buffer.s[0] = s[0]; buffer.s[1] = s[1];
        buffer.quant = quant; buffer.chained = chained;
        buffer.woff[0] = woff[0]; buffer.woff[1] = woff[1];
    }

    void recallBuffer()
    {
        s[0] = buffer.s[0]; s[1] = buffer.s[1];
        quant = buffer.quant; chained = buffer.chained;
        woff[0] = buffer.woff[0]; woff[1] = buffer.woff[1];
        rot[0] = rot[1] = 0;
        for (int k = 0; k < 2; ++k) play[k] %= span(k);
    }

    void clearAll()
    {
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i < 8; ++i) { s[k].bit[i] = false; s[k].volt[i] = 0; }
        quant = 2;
        woff[0] = woff[1] = 0;
        rot[0] = rot[1] = 0;
        cvHold[0] = cvHold[1] = 0;
    }

    // ---- transport ---------------------------------------------------------
    void resetHeads()           // RESET: play heads -> bit 1, write offsets preserved
    {
        play[0] = play[1] = 0;
        fresh[0] = fresh[1] = true;
    }

    void snapSeq2ToSeq1() { play[1] = play[0] % span(1); }

    // advance both play heads by one step regardless of clock
    // (write heads follow as they are defined relative to the play head)
    void advanceBoth(bool outTrig[2], float corrupt0, float corrupt1, const bool flipHeld[2])
    {
        step(0, outTrig[0], corrupt0, flipHeld[0], true);
        step(1, outTrig[1], corrupt1, flipHeld[1], true);
    }

    // One clock tick for sequencer k.
    void step(int k, bool& trig, float corrupt, bool flipHeld, bool forceAdvance = false)
    {
        trig = false;
        int sp = span(k);
        if (fresh[k] && !forceAdvance) fresh[k] = false;
        else { fresh[k] = false; play[k] = (play[k] + 1) % sp; }
        int p = play[k] % sp;
        if (bitRef(k, p))
        {
            cvHold[k] = voltRef(k, p);
            trig = true;
        }

        // write-head activity (after the step has been output)
        int w = writePos(k);
        if (flipHeld) flipAt(k, w);
        if (corrupt > 0.0f)
        {
            float pv = corrupt < 0.5f ? 0.25f * (2 * corrupt) * (2 * corrupt)
                                      : 0.25f + 0.25f * (2 * corrupt - 1);
            float pb = corrupt < 0.5f ? 0.0f : 0.5f * (2 * corrupt - 1);
            if (bitRef(k, w) && rng.uni() < pv) voltRef(k, w) = randomVolt();
            if (pb > 0 && rng.uni() < pb) flipAt(k, w);
        }
    }

    void flipAt(int k, int idx)
    {
        bool& b = bitRef(k, idx);
        b = !b;
        if (b) voltRef(k, idx) = randomVolt();
    }
    void flipWrite(int k) { flipAt(k, writePos(k)); }

    // ---- editing -----------------------------------------------------------
    void cycleLength(int k)
    {
        s[k].len = s[k].len <= 1 ? 8 : s[k].len - 1;
        for (int j = 0; j < 2; ++j) play[j] %= span(j);
    }
    void resetLength(int k)
    {
        s[k].len = 8;
    }

    // BIT SHIFT: rotate right by one inside the active window
    void bitShift(int k)
    {
        if (chained && k == 0) { rotateRing(1); return; }
        if (chained && k == 1)
        {   // BIT SHIFT 2 in chained mode moves the SEQ2 play head (offset change)
            play[1] = (play[1] + 1) % span(1);
            return;
        }
        rotateSeq(k, 1);
        rot[k] = (rot[k] + 1) % s[k].len;
    }

    void unrotate(int k)
    {
        if (chained && k == 0) { rotateRing(-rot[0]); rot[0] = 0; return; }
        if (chained && k == 1) { snapSeq2ToSeq1(); return; }
        rotateSeq(k, -rot[k]);
        rot[k] = 0;
    }

    void shiftWriteHead(int k) { woff[k] = (woff[k] + 1) % span(k); }
    void resetWriteHead(int k) { woff[k] = 0; }

    // ---- outputs -----------------------------------------------------------
    float rawOut(int k, float range) const { return cvHold[k] * range; }
    float quantOut(int k, float range) const
    {
        float q = quantizeVolts(cvHold[k] * range, quant);
        return quant > 0 ? q + transpose : q;
    }

    // ---- LEDs --------------------------------------------------------------
    void leds(uint8_t out[16])
    {
        for (int i = 0; i < 16; ++i) out[i] = LED_OFF;
        if (chained)
        {
            int L = ringLen();
            for (int i = 0; i < L && i < 16; ++i)
                out[i] = bitAt(0, i) ? LED_RED : LED_OFF;
            for (int k = 0; k < 2; ++k)
            {
                int p = play[k] % L;
                out[p] = out[p] == LED_RED ? LED_ORANGE : LED_GREEN;
            }
            for (int k = 0; k < 2; ++k) out[writePos(k)] |= LED_WRITE_FLAG;
        }
        else
        {
            for (int k = 0; k < 2; ++k)
            {
                for (int i = 0; i < s[k].len; ++i)
                    out[k * 8 + i] = s[k].bit[i] ? LED_RED : LED_OFF;
                int p = play[k] % s[k].len;
                uint8_t& c = out[k * 8 + p];
                c = (c == LED_RED) ? LED_ORANGE : LED_GREEN;
                out[k * 8 + writePos(k)] |= LED_WRITE_FLAG;
            }
        }
    }

private:
    void rotateSeq(int k, int by)
    {
        int n = s[k].len;
        if (n <= 1) return;
        by = ((by % n) + n) % n;
        bool b[8]; float v[8];
        for (int i = 0; i < n; ++i) { b[(i + by) % n] = s[k].bit[i]; v[(i + by) % n] = s[k].volt[i]; }
        for (int i = 0; i < n; ++i) { s[k].bit[i] = b[i]; s[k].volt[i] = v[i]; }
    }
    void rotateRing(int by)
    {
        int n = ringLen();
        by = ((by % n) + n) % n;
        bool b[16]; float v[16];
        for (int i = 0; i < n; ++i) { b[(i + by) % n] = bitRef(0, i); v[(i + by) % n] = voltRef(0, i); }
        for (int i = 0; i < n; ++i) { bitRef(0, i) = b[i]; voltRef(0, i) = v[i]; }
        rot[0] = (rot[0] + by) % n;
    }
};
} // namespace maze

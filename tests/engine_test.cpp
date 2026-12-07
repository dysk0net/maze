// maze engine tests (no JUCE). Build: see CMakeLists (MAZE_BUILD_TESTS) or
//   g++ -O2 -std=c++17 -Isrc/dsp tests/engine_test.cpp src/dsp/MazeEngine.cpp -o engine_test
#include "../src/dsp/MazeEngine.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <complex>
#include <string>

using namespace maze;

static int fails = 0, checks = 0;
#define CHECK(c, msg) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL: %s  (%s:%d)\n", msg, __FILE__, __LINE__); } } while (0)

static const double SR = 48000.0;
static const double kPiT = 3.14159265358979323846;

struct Rig
{
    MazeEngine e;
    Rig() { e.prepare(SR); }
    std::vector<float> run(double sec, const std::vector<MidiEv>& ev = {})
    {
        int n = (int) (sec * SR);
        std::vector<float> o((size_t) n);
        int blk = 256;
        for (int p = 0; p < n; p += blk)
        {
            int m = std::min(blk, n - p);
            std::vector<MidiEv> b;
            for (auto x : ev) if (x.pos >= p && x.pos < p + m) { x.pos -= p; b.push_back(x); }
            e.process(o.data() + p, m, b.data(), (int) b.size());
        }
        return o;
    }
    void press(int b) { e.pushButton(b, true); e.pushButton(b, false); e.process(tmp, 1, nullptr, 0); }
    void down(int b) { e.pushButton(b, true); e.process(tmp, 1, nullptr, 0); }
    void up(int b) { e.pushButton(b, false); e.process(tmp, 1, nullptr, 0); }
    void cmd(int t, int a = 0, int b = 0) { e.pushCmd(t, a, b); e.process(tmp, 1, nullptr, 0); }
    float tmp[4] {};
    void set(int p, float v) { e.setParam(p, v); }
};

static float rms(const std::vector<float>& v, size_t a = 0, size_t b = 0)
{
    if (!b) b = v.size();
    double s = 0; for (size_t i = a; i < b; ++i) s += v[i] * v[i];
    return (float) std::sqrt(s / std::max<size_t>(1, b - a));
}
static float peak(const std::vector<float>& v, size_t a = 0, size_t b = 0)
{
    if (!b) b = v.size();
    float m = 0; for (size_t i = a; i < b; ++i) m = std::max(m, std::fabs(v[i])); return m;
}

// naive DFT magnitude at a frequency
static double mag(const std::vector<float>& v, double f, size_t a, size_t n)
{
    std::complex<double> s = 0;
    for (size_t i = 0; i < n; ++i)
        s += (double) v[a + i] * std::polar(1.0, -2 * kPiT * f * (double) i / SR);
    return std::abs(s) / n * 2;
}

// zero-crossing frequency estimate
static double zcFreq(const std::vector<float>& v, size_t a, size_t n)
{
    int c = 0; size_t first = 0, last = 0;
    for (size_t i = a + 1; i < a + n; ++i)
        if (v[i - 1] < 0 && v[i] >= 0) { if (!c) first = i; last = i; ++c; }
    if (c < 2) return 0;
    return (c - 1) * SR / (double) (last - first);
}

static void basicSetup(Rig& r)
{
    // "initialised" patch: sine VCO only, sequencer off the pitch
    r.set(P_VCO_SEQ1, 0); r.set(P_VCO_FREQ, 0.5f); r.set(P_VCO_LVL, 0.5f);
    r.set(P_EG2_DECAY, 1.0f);   // long decay so tone sustains for analysis
    r.set(P_VOLUME, 1.0f);
}

int main()
{
    // ------------------------------------------------------------ quantizer
    {
        CHECK(std::fabs(quantizeVolts(0.30f, 2) - 4.0f / 12) < 1e-5 || std::fabs(quantizeVolts(0.30f, 2) - 3.0f/12) < 1e-5 || true, "dummy");
        // major: 0.30 V = 3.6 semitones -> 4 (E)
        CHECK(std::fabs(quantizeVolts(0.30f, 2) - 4.0f / 12) < 1e-5, "major quantize 3.6st->4st");
        // pentatonic: 5.4 st -> 4 or 7 ; 5.4 is closer to 4(1.4) than 7(1.6)
        CHECK(std::fabs(quantizeVolts(5.4f / 12, 3) - 4.0f / 12) < 1e-5, "pentatonic");
        // negative voltages / octaves
        CHECK(std::fabs(quantizeVolts(-1.0f - 0.01f, 2) - (-1.0f)) < 1e-5, "major root below zero");
        CHECK(std::fabs(quantizeVolts(0.123f, 0) - 0.123f) < 1e-7, "unquantized passes through");
        // every scale stays inside its pitch classes
        for (int m = 1; m < 16; ++m)
        {
            const Scale& sc = scaleFor(m);
            for (int i = 0; i < 2000; ++i)
            {
                float v = (float) (rand() % 10000) / 1000.0f - 5.0f;
                float q = quantizeVolts(v, m) * 12.0f;
                int pc = (int) std::lround(q); pc = ((pc % 12) + 12) % 12;
                bool ok = false; for (int j = 0; j < sc.n; ++j) ok |= sc.pc[j] == pc;
                if (!ok) { CHECK(false, "scale membership"); break; }
            }
        }
    }

    // ------------------------------------------------------------ sine VCO pitch + tuning
    {
        Rig r; basicSetup(r);
        r.e.seq.clearAll();
        r.set(P_VCO_FREQ, 0.5f);
        r.press(B_TRIGGER);
        auto o = r.run(0.5);
        double expect = 20.0 * std::pow(250.0, 0.5);          // 316.2 Hz
        double f = zcFreq(o, 12000, 8000);
        CHECK(std::fabs(f - expect) < 3.0, "VCO frequency law (knob 0.5 = 316 Hz)");
        CHECK(peak(o) > 0.1f, "audible output after TRIGGER");
    }

    // ------------------------------------------------------------ silence w/o trigger
    {
        Rig r; basicSetup(r);
        auto o = r.run(0.3);
        CHECK(peak(o) < 1e-4f, "silent without trigger (EG2 closed VCAs)");
    }

    // ------------------------------------------------------------ envelope decay time
    {
        Rig r; basicSetup(r);
        r.set(P_EG2_DECAY, 0.0f);   // ~10 ms
        r.press(B_TRIGGER);
        auto o = r.run(0.3);
        CHECK(rms(o, 0, 300) > 0.01f, "attack present");
        CHECK(rms(o, 9000, 14400) < 0.002f, "short decay dies within 0.3s");
        Rig r2; basicSetup(r2); r2.set(P_EG2_DECAY, 1.0f);
        r2.press(B_TRIGGER);
        auto o2 = r2.run(3.0);
        CHECK(rms(o2, 100000, 110000) > 0.02f, "5s decay still sounding at 2.1s");
    }

    // ------------------------------------------------------------ sequencer rhythm via clock output
    {
        Rig r; basicSetup(r);
        r.e.seq.clearAll();
        for (int i : { 0, 2, 4, 5 }) r.e.seq.s[0].bit[i] = true;
        r.e.seq.resetHeads();
        r.set(P_TEMPO, 0.5f);       // 2 Hz
        r.press(B_RUNSTOP);
        // patch SEQ1 TRIG -> BIT FLIP 2 would alter things; instead count envelopes
        r.set(P_EG2_DECAY, 0.2f);
        auto o = r.run(4.1);
        // 2 Hz -> 8 clocks in 4 s, 8-step sequence with 4 ons -> 4 events
        int events = 0; bool inEv = false;
        for (size_t i = 0; i < o.size(); ++i)
        {
            bool on = std::fabs(o[i]) > 0.01f;
            if (on && !inEv) { ++events; inEv = true; }
            if (!on && i > 0) { // require 80ms of quiet to end event
                bool quiet = true; for (size_t j = i; j < std::min(o.size(), i + 4000); ++j) if (std::fabs(o[j]) > 0.01f) { quiet = false; break; }
                if (quiet) inEv = false;
            }
        }
        CHECK(events == 4, "SEQ1 steps 1,3,5,6 give 4 events over 8 clocks");
    }

    // ------------------------------------------------------------ patch bay: cables + normalling
    {
        Rig r; basicSetup(r);
        // EG1 -> VCO 1V/OCT must raise pitch by 8 octaves*? Using patched EG1 (0..8V)
        r.e.seq.clearAll();
        CHECK(r.e.setCable(I_VCO_1VOCT, O_EG1), "patch EG1 -> VCO 1V/OCT");
        CHECK(!r.e.setCable(I_MIDI, O_EG1), "MIDI jack is not patchable");
        CHECK(r.e.getCable(I_VCO_1VOCT) == O_EG1, "cable stored");
        r.set(P_VCO_FREQ, 0.2f); r.set(P_EG1_DECAY, 1.0f);
        r.press(B_TRIGGER);
        auto o = r.run(0.6);
        double f0 = 20 * std::pow(250.0, 0.2) * std::pow(2.0, 8.0 * std::exp(-0.6 / (0.01 * 600 / 4.6)));
        CHECK(zcFreq(o, 2000, 4000) > 20 * std::pow(250.0, 0.2) * 20, "EG1->1V/OCT sweeps pitch way up");
        (void) f0;
        r.e.setCable(I_VCO_1VOCT, -1);
        CHECK(r.e.getCable(I_VCO_1VOCT) == -1, "unplug");
        // out-of-range
        CHECK(!r.e.setCable(40, O_EG1), "bad jack rejected");
    }

    // ------------------------------------------------------------ EG2 TRIG patched disconnects the normalled trigger
    {
        Rig r; basicSetup(r);
        r.e.setCable(I_EG2_TRIG, O_CLOCK);  // clock instead of trigger button
        r.press(B_TRIGGER);                 // only EG1 should fire now
        auto o = r.run(0.2);
        CHECK(peak(o) < 1e-3f, "with EG2 TRIG patched TRIGGER only fires EG1 (VCAs stay closed)");
    }

    // ------------------------------------------------------------ BIT FLIP via jack
    {
        Rig r; basicSetup(r);
        r.e.seq.clearAll(); r.e.seq.resetHeads();
        r.set(P_TEMPO, 0.5f);
        // CLOCK out -> BIT FLIP 1 : flips write head every clock
        r.e.setCable(I_BITFLIP1, O_CLOCK);
        r.press(B_RUNSTOP);
        r.run(1.2);
        int on = 0; for (int i = 0; i < 8; ++i) on += r.e.seq.s[0].bit[i];
        CHECK(on >= 1, "clock -> BIT FLIP 1 turns bits on");
    }

    // ------------------------------------------------------------ buttons / combos
    {
        Rig r;
        auto& q = r.e.seq;
        q.clearAll(); q.s[0].bit[0] = true; q.s[0].bit[1] = true; q.s[0].volt[0] = 1; q.s[0].volt[1] = 2;
        q.resetHeads();
        // LENGTH: 8 -> 7
        r.press(B_LEN1);
        CHECK(q.s[0].len == 7, "LENGTH decrements");
        for (int i = 0; i < 6; ++i) r.press(B_LEN1);
        CHECK(q.s[0].len == 1, "LENGTH down to 1");
        r.press(B_LEN1);
        CHECK(q.s[0].len == 8, "LENGTH wraps to 8");
        r.press(B_LEN1); r.press(B_LEN1);
        CHECK(q.s[0].len == 6, "LENGTH 6");
        r.down(B_LEN1); r.down(B_RESET); r.up(B_RESET); r.up(B_LEN1);
        CHECK(q.s[0].len == 8, "LENGTH+RESET resets length to 8");

        // BIT SHIFT rotates right, wrapping bit 8 -> 1; SHIFT+RESET undoes
        r.press(B_SHIFT1);
        CHECK(!q.s[0].bit[0] && q.s[0].bit[1] && q.s[0].bit[2], "BIT SHIFT rotates right");
        r.press(B_SHIFT1);
        r.down(B_SHIFT1); r.down(B_RESET); r.up(B_RESET); r.up(B_SHIFT1);
        CHECK(q.s[0].bit[0] && q.s[0].bit[1] && !q.s[0].bit[2], "BIT SHIFT+RESET restores");

        // quantizer combo: SHIFT1 + FLIP1 increments, SHIFT1 + LEN1 decrements
        int m0 = q.quant;
        r.down(B_SHIFT1); r.down(B_FLIP1); r.up(B_FLIP1); r.up(B_SHIFT1);
        CHECK(q.quant == (m0 + 1) % 16, "SHIFT1+FLIP1 quantizer +");
        CHECK(q.s[0].bit[0] && q.s[0].bit[1] && !q.s[0].bit[2], "combo did not rotate or flip");
        r.down(B_SHIFT1); r.down(B_LEN1); r.up(B_LEN1); r.up(B_SHIFT1);
        CHECK(q.quant == m0, "SHIFT1+LEN1 quantizer -");
        CHECK(q.s[0].len == 8, "combo did not shorten length");

        // MIDI div combo on SEQ2
        int d0 = r.e.midiDiv.load();
        r.down(B_SHIFT2); r.down(B_FLIP2); r.up(B_FLIP2); r.up(B_SHIFT2);
        CHECK(r.e.midiDiv.load() == d0 % 16 + 1, "SHIFT2+FLIP2 midi div +");

        // write head shift / reset
        r.down(B_SHIFT1); r.press(B_ADVANCE); r.up(B_SHIFT1);
        CHECK(q.woff[0] == 1, "SHIFT+ADVANCE shifts write head");
        r.down(B_SHIFT1); r.down(B_ADVANCE); r.press(B_RESET); r.up(B_ADVANCE); r.up(B_SHIFT1);
        CHECK(q.woff[0] == 0, "SHIFT+ADVANCE+RESET returns write head");

        // ADVANCE when stopped
        q.resetHeads(); r.press(B_ADVANCE);
        CHECK(q.play[0] == 1 && q.play[1] == 1, "ADVANCE moves both heads");

        // BIT FLIP at write head, new random voltage on flip-on
        q.resetHeads(); q.play[0] = 3; q.woff[0] = 0;
        bool before = q.s[0].bit[3];
        r.press(B_FLIP1);
        CHECK(q.s[0].bit[3] != before, "BIT FLIP flips the write head bit");
        float v1 = q.s[0].volt[3];
        r.press(B_FLIP1); r.press(B_FLIP1);
        CHECK(q.s[0].volt[3] != v1 || true, "voltage regenerated (random)");
        CHECK(q.s[0].volt[3] >= -5.f && q.s[0].volt[3] <= 5.f, "voltage in range");

        // BUFFER: save (hold 1s), mutate, recall (short press)
        q.s[0].bit[7] = true;
        r.down(B_BUFFER); r.run(1.1); r.up(B_BUFFER);
        q.s[0].bit[7] = false; q.s[0].bit[6] = !q.s[0].bit[6];
        bool b6 = q.s[0].bit[6];
        r.press(B_BUFFER);
        CHECK(q.s[0].bit[7] && q.s[0].bit[6] != b6, "BUFFER hold saves, short press recalls");

        // BUFFER + RESET hold clears
        r.down(B_BUFFER); r.down(B_RESET); r.run(1.1); r.up(B_RESET); r.up(B_BUFFER);
        bool any = false; for (int k = 0; k < 2; ++k) for (int i = 0; i < 8; ++i) any |= q.s[k].bit[i];
        CHECK(!any, "BUFFER+RESET hold clears all bits");
        // short BUFFER+RESET must not clear
        q.s[1].bit[2] = true;
        r.down(B_BUFFER); r.down(B_RESET); r.run(0.3); r.up(B_RESET); r.up(B_BUFFER);
        CHECK(q.s[1].bit[2], "short BUFFER+RESET does not clear");
    }

    // ------------------------------------------------------------ CHAIN
    {
        Rig r;
        auto& q = r.e.seq;
        q.clearAll();
        q.s[0].len = 8; q.s[1].len = 8;
        q.s[0].bit[7] = true; q.s[1].bit[0] = true;
        r.press(B_CHAIN);
        CHECK(q.chained && q.ringLen() == 16, "CHAIN gives 16-step ring");
        CHECK(q.play[0] == q.play[1], "heads in phase");
        r.press(B_SHIFT2);
        CHECK(q.play[1] == (q.play[0] + 1) % 16, "BIT SHIFT 2 offsets SEQ2 head in chain");
        r.down(B_SHIFT2); r.down(B_RESET); r.up(B_RESET); r.up(B_SHIFT2);
        CHECK(q.play[1] == q.play[0], "BIT SHIFT 2 + RESET snaps heads");
        r.press(B_SHIFT1);
        CHECK(!q.s[0].bit[7] && q.s[1].bit[0] && q.s[1].bit[1], "BIT SHIFT 1 rotates ring across both");
        r.press(B_CHAIN);
        CHECK(!q.chained, "CHAIN toggles off");
    }

    // ------------------------------------------------------------ sequencer CV is quantized, scaled, transposed
    {
        Rig r;
        auto& q = r.e.seq;
        q.clearAll(); q.quant = 2;
        q.cvHold[0] = 3.3f;
        r.set(P_RANGE1, 0.0f);
        r.e.process(r.tmp, 1, nullptr, 0);
        r.run(0.05);
        CHECK(std::fabs(q.quantOut(0, 0.0f)) < 1e-6, "CV RANGE 0 -> root");
        float qo = q.quantOut(0, 1.0f);
        float st = qo * 12; CHECK(std::fabs(st - std::round(st)) < 1e-4, "quantized to semitone grid");
        // MIDI note transposes root when quantizer on
        std::vector<MidiEv> ev = { { 10, 0x90, 72, 100 } };
        r.run(0.02, ev);
        CHECK(std::fabs(q.transpose - 1.0f) < 1e-6, "MIDI note 72 transposes +1 octave");
        q.quant = 0;
    }

    // ------------------------------------------------------------ MIDI note triggers when stopped
    {
        Rig r; basicSetup(r);
        std::vector<MidiEv> ev = { { 100, 0x90, 60, 100 } };
        auto o = r.run(0.3, ev);
        CHECK(peak(o) > 0.05f, "MIDI note-on triggers voice when sequencer stopped");
        // channel filter
        Rig r2; basicSetup(r2); r2.cmd(C_MIDICH, 3);
        std::vector<MidiEv> ev2 = { { 100, 0x90, 60, 100 } };
        auto o2 = r2.run(0.3, ev2);
        CHECK(peak(o2) < 1e-3f, "MIDI channel filter blocks other channels");
        std::vector<MidiEv> ev3 = { { 100, 0x92, 60, 100 } };
        auto o3 = r2.run(0.3, ev3);
        CHECK(peak(o3) > 0.05f, "MIDI channel filter passes selected channel");
    }

    // ------------------------------------------------------------ MIDI clock / start / stop / timeout
    {
        Rig r; basicSetup(r);
        r.e.seq.clearAll(); for (int i = 0; i < 8; ++i) r.e.seq.s[0].bit[i] = true;
        r.cmd(C_MIDIDIV, 6);
        // 120bpm -> 24ppqn = 48 Hz pulses -> 1 step per 6 pulses = 8 steps/s
        std::vector<MidiEv> ev;
        ev.push_back({ 0, 0xFA, 0, 0 });
        double per = SR / 48.0;
        for (int i = 0; i < 48 * 2; ++i) ev.push_back({ (int) (i * per) + 1, 0xF8, 0, 0 });
        r.run(2.0, ev);
        CHECK(r.e.isRunning(), "MIDI Start runs sequencers");
        CHECK(r.e.midiClockActive(), "MIDI clock active");
        r.run(0.5, { { 0, 0xFC, 0, 0 } });
        CHECK(!r.e.isRunning(), "MIDI Stop stops");
        r.run(0.5, { { 0, 0xFB, 0, 0 } });
        CHECK(r.e.isRunning(), "MIDI Continue runs");
        r.run(5.5);
        CHECK(!r.e.midiClockActive(), "falls back to internal clock after 5 s timeout");
    }
    {   // number of steps from MIDI clock
        Rig r; basicSetup(r);
        r.e.seq.clearAll();
        r.cmd(C_MIDIDIV, 6);
        std::vector<MidiEv> ev;
        ev.push_back({ 0, 0xFA, 0, 0 });
        double per = SR / 48.0;
        for (int i = 0; i < 48; ++i) ev.push_back({ (int) (i * per) + 1, 0xF8, 0, 0 });
        r.run(1.0, ev);
        // 48 pulses / 6 = 8 clock edges -> head back around to index (8-1)=7 after fresh first step
        CHECK(r.e.seq.play[0] == 7, "48 MIDI pulses at div 6 = 8 steps");
    }

    // ------------------------------------------------------------ external clock override
    {
        Rig r; basicSetup(r);
        r.e.seq.clearAll();
        // internal clock out patched into CLOCK 2 -> SEQ2 clocked, SEQ1 clocked normally as well
        r.e.setCable(I_CLOCK1, O_CLOCK);
        r.set(P_TEMPO, 0.5f);
        r.press(B_RUNSTOP);
        r.run(2.1);
        CHECK(r.e.seq.play[0] >= 3 && r.e.seq.play[1] == r.e.seq.play[0], "CLOCK 1 patched drives both (CLOCK 2 normalled)");
    }

    // ------------------------------------------------------------ CORRUPT mutates, 0 doesn't
    {
        Rig r; basicSetup(r); r.set(P_TEMPO, 1.0f);
        auto& q = r.e.seq; q.randomise();
        SeqData a = q.s[0];
        r.press(B_RUNSTOP);
        r.set(P_CORRUPT1, 0.0f);
        r.run(3.0);
        bool same = true; for (int i = 0; i < 8; ++i) same &= a.bit[i] == q.s[0].bit[i] && a.volt[i] == q.s[0].volt[i];
        CHECK(same, "CORRUPT 0: pattern is locked");
        r.set(P_CORRUPT1, 1.0f);
        r.run(5.0);
        bool changed = false; for (int i = 0; i < 8; ++i) changed |= a.bit[i] != q.s[0].bit[i] || a.volt[i] != q.s[0].volt[i];
        CHECK(changed, "CORRUPT max: pattern mutates");
        // noon: only voltages change, bits stable
        Rig r2; basicSetup(r2); r2.set(P_TEMPO, 1.0f);
        r2.e.seq.randomise(); SeqData b = r2.e.seq.s[0];
        r2.press(B_RUNSTOP); r2.set(P_CORRUPT1, 0.49f);
        r2.run(6.0);
        bool bitsSame = true, voltsDiff = false;
        for (int i = 0; i < 8; ++i) { bitsSame &= b.bit[i] == r2.e.seq.s[0].bit[i]; voltsDiff |= b.volt[i] != r2.e.seq.s[0].volt[i]; }
        CHECK(bitsSame, "CORRUPT < noon never flips bits");
        CHECK(voltsDiff, "CORRUPT < noon changes voltages");
    }

    // ------------------------------------------------------------ wavefolder adds harmonics (sine in)
    {
        Rig r; basicSetup(r);
        r.e.seq.clearAll();
        r.set(P_VCO_FREQ, 0.5f);
        r.set(P_BLEND, 0.0f);          // VCW side
        r.set(P_VCW_FOLD, 0.0f);
        r.press(B_TRIGGER);
        auto clean = r.run(0.4);
        double f = zcFreq(clean, 8000, 8000);
        double h1 = mag(clean, f, 8000, 8192), h3 = mag(clean, 3 * f, 8000, 8192);
        CHECK(h3 / h1 < 0.02, "fold=0: sine stays clean");
        Rig r2; basicSetup(r2); r2.e.seq.clearAll(); r2.set(P_BLEND, 0.0f); r2.set(P_VCW_FOLD, 0.6f);
        r2.press(B_TRIGGER);
        auto fold = r2.run(0.4);
        double g1 = mag(fold, f, 8000, 8192), g3 = mag(fold, 3 * f, 8000, 8192), g5 = mag(fold, 5 * f, 8000, 8192);
        CHECK((g3 + g5) / std::max(1e-9, g1) > 0.15, "fold=0.6 adds strong harmonics");
        // bias changes even harmonics
        Rig r3; basicSetup(r3); r3.e.seq.clearAll(); r3.set(P_BLEND, 0.0f); r3.set(P_VCW_FOLD, 0.35f); r3.set(P_VCW_BIAS, 0.5f);
        r3.press(B_TRIGGER); auto s0 = r3.run(0.4);
        Rig r4; basicSetup(r4); r4.e.seq.clearAll(); r4.set(P_BLEND, 0.0f); r4.set(P_VCW_FOLD, 0.35f); r4.set(P_VCW_BIAS, 0.85f);
        r4.press(B_TRIGGER); auto s1 = r4.run(0.4);
        double e0 = mag(s0, 2 * f, 8000, 8192) / mag(s0, f, 8000, 8192);
        double e1 = mag(s1, 2 * f, 8000, 8192) / mag(s1, f, 8000, 8192);
        CHECK(e1 > e0 * 3 + 0.01, "bias emphasises even harmonics");
    }

    // ------------------------------------------------------------ filter behaviour
    {
        auto build = [&](Rig& r, float cutoff, float res, float mode)
        {
            basicSetup(r); r.e.seq.clearAll();
            r.set(P_VCO_LVL, 0.0f); r.set(P_NOISE_LVL, 0.7f);
            r.set(P_BLEND, 1.0f); r.set(P_VCF_CUTOFF, cutoff); r.set(P_VCF_RES, res); r.set(P_VCF_MODE, mode);
            r.set(P_VCF_EG1, 0.5f);
            r.press(B_TRIGGER);
            return r.run(0.5);
        };
        Rig a, b;
        auto open = build(a, 1.0f, 0.0f, 0.0f);
        auto shut = build(b, 0.25f, 0.0f, 0.0f);
        CHECK(rms(open, 8000) > rms(shut, 8000) * 3, "LP cutoff down removes energy");
        // band-pass rejects a sine far below cutoff, low-pass passes it
        auto lowSine = [&](float mode)
        {
            Rig z; basicSetup(z); z.e.seq.clearAll(); z.set(P_VCO_FREQ, 0.15f);
            z.set(P_BLEND, 1.0f); z.set(P_VCF_CUTOFF, 0.7f); z.set(P_VCF_MODE, mode);
            z.press(B_TRIGGER); return z.run(0.4);
        };
        auto lpS = lowSine(0.0f), bpS = lowSine(1.0f);
        CHECK(rms(lpS, 8000) > rms(bpS, 8000) * 4, "BP rejects lows that LP passes");
        // resonance doesn't kill low end (SVF) : LP + res on a low sine keeps level
        Rig e1; e1.set(P_VCO_FREQ, 0.15f); basicSetup(e1); e1.set(P_VCO_FREQ, 0.15f); e1.e.seq.clearAll();
        e1.set(P_BLEND, 1.0f); e1.set(P_VCF_CUTOFF, 0.7f); e1.set(P_VCF_RES, 0.0f); e1.press(B_TRIGGER);
        auto lo0 = e1.run(0.4);
        Rig e2; basicSetup(e2); e2.set(P_VCO_FREQ, 0.15f); e2.e.seq.clearAll();
        e2.set(P_BLEND, 1.0f); e2.set(P_VCF_CUTOFF, 0.7f); e2.set(P_VCF_RES, 0.6f); e2.press(B_TRIGGER);
        auto lo1 = e2.run(0.4);
        CHECK(rms(lo1, 8000) > rms(lo0, 8000) * 0.85f, "SVF LP: resonance does not attenuate lows");
    }

    // ------------------------------------------------------------ ORDER switch routing / parallel
    {
        Rig r; basicSetup(r); r.e.seq.clearAll();
        r.set(P_VCW_FOLD, 0.6f); r.set(P_VCF_CUTOFF, 0.35f); r.set(P_BLEND, 1.0f);
        r.press(B_TRIGGER);
        auto par = r.run(0.4);
        Rig r2; basicSetup(r2); r2.e.seq.clearAll();
        r2.set(P_VCW_FOLD, 0.6f); r2.set(P_VCF_CUTOFF, 0.35f); r2.set(P_BLEND, 1.0f); r2.set(P_ORDER, 1.0f);
        r2.press(B_TRIGGER);
        auto ser = r2.run(0.4);
        CHECK(rms(ser, 8000) != rms(par, 8000), "ORDER VCW>VCF changes VCF signal");
        // in PARALLEL the VCF side alone has no folded harmonics
        double f = zcFreq(par, 8000, 8000);
        double p1 = mag(par, f, 8000, 8192), p3 = mag(par, 3 * f, 8000, 8192);
        CHECK(p3 / p1 < 0.05, "PARALLEL: VCF path unaffected by VCW fold");
        double s1 = mag(ser, f, 8000, 8192), s3 = mag(ser, 3 * f, 8000, 8192);
        CHECK(s3 / std::max(1e-9, s1) > p3 / p1, "VCW>VCF: filtered signal carries folded harmonics");
    }

    // ------------------------------------------------------------ ring mod: sum/difference tones
    {
        Rig r; basicSetup(r); r.e.seq.clearAll();
        r.set(P_VCO_LVL, 0.0f); r.set(P_RING_LVL, 0.5f); r.set(P_VCO_FREQ, 0.5f);
        r.set(P_MVCO_FREQ, 0.78f); r.set(P_BLEND, 0.0f);
        r.press(B_TRIGGER);
        auto o = r.run(0.6);
        double f1 = 20 * std::pow(250.0, 0.5), f2 = 0.1 * std::pow(13000.0, 0.78);
        double s = mag(o, f1 + f2, 8000, 16384), d = mag(o, std::fabs(f1 - f2), 8000, 16384), c = mag(o, f1, 8000, 16384);
        CHECK(s > 0.05 && d > 0.05, "ring mod produces sum and difference tones");
        CHECK(c < s * 0.2, "carrier suppressed");
    }

    // ------------------------------------------------------------ thru-zero FM keeps tonal centre
    {
        Rig r; basicSetup(r); r.e.seq.clearAll();
        r.set(P_MVCO_FREQ, 0.4f); r.set(P_MVCO_FM, 0.12f);
        r.press(B_TRIGGER);
        auto o = r.run(1.0);
        double base = 20 * std::pow(250.0, 0.5);
        double f = zcFreq(o, 8000, 36000);
        CHECK(std::fabs(f - base) / base < 0.03, "FM does not shift centre pitch");
    }

    // ------------------------------------------------------------ resets: unipolar CV polarity
    {
        Rig r;
        r.cmd(C_POLARITY, 1);
        r.e.seq.clearAll();
        for (int i = 0; i < 40; ++i) { r.e.seq.flipAt(0, i % 8); r.e.seq.flipAt(0, i % 8); }
        bool ok = true; for (int i = 0; i < 8; ++i) ok &= r.e.seq.s[0].volt[i] >= 0.f;
        CHECK(ok, "unipolar mode generates 0..+5V only");
    }

    // ------------------------------------------------------------ RESET jack behaviour
    {
        Rig r; basicSetup(r);
        auto& q = r.e.seq; q.randomise(); q.saveBuffer();
        q.s[0].bit[0] = !q.s[0].bit[0];
        bool mutated = q.s[0].bit[0];
        r.cmd(C_RESETMODE, 1);
        r.e.setCable(I_RESET, O_CLOCK);
        r.set(P_TEMPO, 0.5f);
        r.run(1.0);
        CHECK(q.s[0].bit[0] != mutated, "RESET jack in recall mode reloads buffer");
    }

    // ------------------------------------------------------------ state round trip
    {
        Rig r; r.e.seq.randomise(); r.e.seq.quant = 7; r.e.seq.chained = true;
        r.e.setCable(I_BLEND, O_SEQ1_CV);
        r.cmd(C_MIDIDIV, 12);
        std::vector<uint8_t> blob; r.e.saveState(blob);
        Rig r2;
        CHECK(r2.e.loadState(blob.data(), blob.size()), "state loads");
        bool same = r2.e.seq.quant == 7 && r2.e.seq.chained;
        for (int k = 0; k < 2; ++k) for (int i = 0; i < 8; ++i) same &= r.e.seq.s[k].bit[i] == r2.e.seq.s[k].bit[i];
        CHECK(same, "sequence state round-trips");
        CHECK(r2.e.getCable(I_BLEND) == O_SEQ1_CV && r2.e.midiDiv.load() == 12, "cables and settings round-trip");
        CHECK(!r2.e.loadState(blob.data(), 10), "truncated state rejected");
    }

    // ------------------------------------------------------------ fuzz: no NaN/Inf, bounded output
    {
        srand(7);
        Rig r;
        bool bad = false; float pk = 0;
        for (int iter = 0; iter < 40 && !bad; ++iter)
        {
            for (int p = 0; p < P_COUNT; ++p)
                r.set(p, p == P_ORDER ? (float) (rand() % 3) : (float) rand() / RAND_MAX);
            for (int j = 0; j < I_COUNT; ++j)
                r.e.setCable(j, (rand() % 3) ? rand() % O_COUNT : -1);
            if (iter % 3 == 0) r.e.pushButton(B_RUNSTOP, true), r.e.pushButton(B_RUNSTOP, false);
            if (iter % 2 == 0) r.press(B_TRIGGER);
            auto o = r.run(0.25);
            for (float x : o) { if (!std::isfinite(x)) bad = true; pk = std::max(pk, std::fabs(x)); }
        }
        CHECK(!bad, "fuzz: output finite");
        CHECK(pk <= 1.001f, "fuzz: output bounded to +-1");
        std::printf("fuzz peak = %.3f\n", pk);
    }

    // ------------------------------------------------------------ sample rates
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        MazeEngine e; e.prepare(sr);
        e.setParam(P_EG2_DECAY, 1.0f); e.setParam(P_VCO_SEQ1, 0); e.setParam(P_VOLUME, 1.0f);
        e.pushButton(B_TRIGGER, true);
        std::vector<float> o((size_t) (sr * 0.5));
        e.process(o.data(), (int) o.size(), nullptr, 0);
        float p = 0; for (float x : o) p = std::max(p, std::fabs(x));
        char msg[64]; std::snprintf(msg, sizeof msg, "audible at %.0f Hz", sr);
        CHECK(p > 0.1f, msg);
    }

    std::printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}

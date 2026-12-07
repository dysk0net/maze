// maze - engine implementation. (c) dyskonnekt.
#include "MazeEngine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace maze
{
static constexpr float kPi = 3.14159265358979f;

static inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static inline float bip(float p) { return (p - 0.5f) * 2.0f; }          // 0..1 -> -1..1

static double besselI0(double x)
{
    double s = 1, t = 1;
    for (int k = 1; k < 50; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
    return s;
}

MazeEngine::MazeEngine()
{
    for (int i = 0; i < P_COUNT; ++i) target[i].store(paramTable()[i].def);
    for (auto& c : cable) c.store(-1);
    for (auto& l : ledOut) l.store(0);
    for (auto& h : heldFlag) h.store(false);
    for (auto& t : trigLed) t.store(0);
    for (int i = 0; i < I_COUNT; ++i) cab[i] = -1;
    seq.rng.seed(0xC0FFEEu ^ (uint32_t) (uintptr_t) this);
    noiseRng.seed(0x1234567u);
    seq.randomise();
    prepare(44100.0);
}

void MazeEngine::prepare(double sr)
{
    hostSr = sr;
    os = sr <= 50000.0 ? 4 : (sr <= 100000.0 ? 2 : 1);
    fs = sr * os;
    invFs = (float) (1.0 / fs);
    smoothA = 1.0f - std::exp(-1.0f / (0.004f * (float) fs));

    // Kaiser-windowed sinc decimation filter
    const int taps = os == 1 ? 1 : 64 * os + 1;
    firK.assign((size_t) taps, 0.0f);
    if (os == 1) firK[0] = 1.0f;
    else
    {
        const double fc = 0.5 * 0.93 / os;                 // cycles / internal sample
        const double beta = 9.0;
        double sum = 0;
        for (int i = 0; i < taps; ++i)
        {
            double m = i - (taps - 1) * 0.5;
            double sinc = m == 0 ? 2 * fc : std::sin(2 * kPi * fc * m) / (kPi * m);
            double r = 2.0 * i / (taps - 1) - 1.0;
            double w = besselI0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / besselI0(beta);
            firK[(size_t) i] = (float) (sinc * w);
            sum += firK[(size_t) i];
        }
        for (auto& k : firK) k = (float) (k / sum);
    }
    hist.assign(firK.size(), 0.0f);
    histPos = 0;
    latency = os == 1 ? 0 : (int) ((taps - 1) / 2 / os);

    for (int i = 0; i < P_COUNT; ++i) cur[i] = target[i].load();
    svfS1 = svfS2 = 0;
}

bool MazeEngine::setCable(int inJack, int outJack)
{
    if (inJack < 0 || inJack >= I_COUNT || inJack == I_MIDI) return false;
    if (outJack >= O_COUNT) return false;
    cable[inJack].store(outJack < 0 ? -1 : outJack);
    return true;
}

// ---------------------------------------------------------------------------
// UI -> audio commands
// ---------------------------------------------------------------------------
void MazeEngine::drain()
{
    UiCmd c;
    while (cmds.pop(c))
    {
        switch (c.type)
        {
            case C_BUTTON: if (c.b) buttonDown(c.a); else buttonUp(c.a); break;
            case C_QUANT:
                seq.quant = std::clamp(c.a, 0, 15);
                setOverlay(2, seq.quant, 1.4f);
                break;
            case C_SAVEBUF: seq.saveBuffer(); setOverlay(4, 0, 0.9f); break;
            case C_RECALL: seq.recallBuffer(); break;
            case C_CLEAR: seq.clearAll(); setOverlay(5, 0, 0.9f); break;
            case C_MIDIDIV: midiDiv.store(std::clamp(c.a, 1, 16)); setOverlay(3, midiDiv.load() - 1, 1.4f); break;
            case C_MIDICH: midiChannel.store(std::clamp(c.a, 0, 16)); setOverlay(6, midiChannel.load(), 1.4f); break;
            case C_RESETMODE: resetMode.store(c.a ? 1 : 0); break;
            case C_POLARITY: cvPolarity.store(c.a ? 1 : 0); break;
            case C_RANDOMISE: seq.randomise(); break;
            default: break;
        }
    }
}

void MazeEngine::setOverlay(int type, int arg, float seconds)
{
    ovType = type; ovArg = arg;
    ovTotal = ovLeft = (long) (seconds * hostSr);
}

void MazeEngine::doReset()
{
    seq.resetHeads();
}

static inline int seqOfBtn(int id) { return id >= B_LEN2 ? 1 : 0; }

void MazeEngine::buttonDown(int id)
{
    held[id] = true;
    consumed[id] = false;
    heldFlag[id].store(true);

    auto doQuant = [&](int d)
    {
        seq.quant = (seq.quant + d + 16) % 16;
        setOverlay(2, seq.quant, 1.4f);
    };
    auto doDiv = [&](int d)
    {
        midiDiv.store(((midiDiv.load() - 1 + d + 16) % 16) + 1);
        setOverlay(3, midiDiv.load() - 1, 1.4f);
    };
    auto combo = [&](int a, int b) { consumed[a] = consumed[b] = true; };

    switch (id)
    {
        case B_TRIGGER: manualTrigPending = true; break;
        case B_RUNSTOP: running = !running; break;
        case B_CHAIN:
            seq.chained = !seq.chained;
            seq.rot[0] = seq.rot[1] = 0;
            if (seq.chained)
            {
                int L = seq.ringLen();
                seq.play[0] %= L;
                seq.play[1] = seq.play[0];   // heads set in phase
                seq.woff[0] %= L; seq.woff[1] %= L;
            }
            else
            {
                seq.play[0] %= seq.s[0].len; seq.play[1] %= seq.s[1].len;
                seq.woff[0] %= seq.s[0].len; seq.woff[1] %= seq.s[1].len;
            }
            break;
        case B_RESET:
        {
            for (int n = 0; n < 2; ++n)
            {
                int sh = n ? B_SHIFT2 : B_SHIFT1, ln = n ? B_LEN2 : B_LEN1;
                if (held[sh] && held[B_ADVANCE]) { seq.resetWriteHead(n); consumed[sh] = consumed[B_ADVANCE] = consumed[id] = true; return; }
                if (held[ln]) { seq.resetLength(n); combo(ln, id); return; }
                if (held[sh]) { seq.unrotate(n); combo(sh, id); return; }
            }
            if (held[B_BUFFER]) { clearArmed = true; bufferHold = 0; combo(B_BUFFER, id); return; }
            doReset();
            break;
        }
        case B_ADVANCE:
        {
            for (int n = 0; n < 2; ++n)
            {
                int sh = n ? B_SHIFT2 : B_SHIFT1;
                if (held[sh]) { seq.shiftWriteHead(n); combo(sh, id); return; }
            }
            if (!running)
            {
                bool t[2] = { false, false };
                const bool noFlip[2] = { false, false };
                seq.advanceBoth(t, tgt[P_CORRUPT1], tgt[P_CORRUPT2], noFlip);
                fireSeqTriggersFromButtons(t);
            }
            break;
        }
        case B_BUFFER: bufferHold = 0; break;
        case B_LEN1: case B_LEN2:
        {
            int n = seqOfBtn(id), sh = n ? B_SHIFT2 : B_SHIFT1;
            if (held[B_RESET]) { seq.resetLength(n); combo(id, B_RESET); }
            else if (held[sh]) { if (n == 0) doQuant(-1); else doDiv(-1); combo(id, sh); }
            break;
        }
        case B_SHIFT1: case B_SHIFT2:
        {
            int n = seqOfBtn(id);
            int ln = n ? B_LEN2 : B_LEN1, fl = n ? B_FLIP2 : B_FLIP1;
            if (held[B_RESET]) { seq.unrotate(n); combo(id, B_RESET); }
            else if (held[B_ADVANCE]) { seq.shiftWriteHead(n); combo(id, B_ADVANCE); }
            else if (held[ln]) { if (n == 0) doQuant(-1); else doDiv(-1); combo(id, ln); }
            else if (held[fl]) { if (n == 0) doQuant(+1); else doDiv(+1); combo(id, fl); }
            break;
        }
        case B_FLIP1: case B_FLIP2:
        {
            int n = seqOfBtn(id), sh = n ? B_SHIFT2 : B_SHIFT1;
            if (held[sh]) { if (n == 0) doQuant(+1); else doDiv(+1); combo(id, sh); }
            else seq.flipWrite(n);
            break;
        }
        default: break;
    }
}

void MazeEngine::buttonUp(int id)
{
    bool wasHeld = held[id];
    held[id] = false;
    heldFlag[id].store(false);
    if (!wasHeld) return;
    switch (id)
    {
        case B_LEN1: case B_LEN2:
            if (!consumed[id]) { int n = seqOfBtn(id); seq.cycleLength(n); setOverlay(1, n, 1.2f); }
            break;
        case B_SHIFT1: case B_SHIFT2:
            if (!consumed[id]) seq.bitShift(seqOfBtn(id));
            break;
        case B_BUFFER:
            if (!consumed[id] && bufferHold < (long) hostSr) seq.recallBuffer();
            clearArmed = false;
            break;
        case B_RESET:
            clearArmed = false;
            break;
        default: break;
    }
}

void MazeEngine::updateHolds(int n)
{
    if (held[B_BUFFER] && !consumed[B_BUFFER] && !clearArmed)
    {
        bufferHold += n;
        if (bufferHold >= (long) hostSr)
        {
            seq.saveBuffer();
            consumed[B_BUFFER] = true;
            setOverlay(4, 0, 0.9f);
        }
    }
    else if (clearArmed && held[B_BUFFER] && held[B_RESET])
    {
        bufferHold += n;
        if (bufferHold >= (long) hostSr)
        {
            seq.clearAll();
            clearArmed = false;
            setOverlay(5, 0, 0.9f);
        }
    }
    if (ovLeft > 0) ovLeft = std::max(0L, ovLeft - n);
}

void MazeEngine::fireSeqTriggersFromButtons(const bool t[2])
{
    const int len = (int) (0.005 * fs);
    float mix = cur[P_EG_TRIG_MIX];
    float v1 = std::min(1.0f, 2.0f * (1.0f - mix)), v2 = std::min(1.0f, 2.0f * mix);
    float v = std::max(t[0] ? v1 : 0.0f, t[1] ? v2 : 0.0f);
    if (t[0]) trigPulse[0] = len;
    if (t[1]) trigPulse[1] = len;
    if (v > 0) trigEnv(v, !patched(I_EG2_TRIG));
}

void MazeEngine::trigEnv(float vel, bool toEg2)
{
    eg1.trigger(vel);
    if (toEg2) eg2.trigger(vel);
}

// ---------------------------------------------------------------------------
// MIDI
// ---------------------------------------------------------------------------
void MazeEngine::handleMidi(const MidiEv& e)
{
    const uint8_t st = e.status;
    if (st >= 0xF8)                       // realtime
    {
        if (st == 0xF8)
        {
            if (!midiClockMode) { midiClockMode = true; }
            midiTimeout = (long) (5.0 * fs);
            const int div = std::max(1, midiDiv.load());
            if (midiPulse % div == 0) midiEdgePending = true;
            midiPulse = (midiPulse + 1) % div;
        }
        else if (st == 0xFA)              // start: reset + run
        {
            if (midiClockMode) midiTimeout = (long) (5.0 * fs);
            doReset();
            running = true;
            midiPulse = 0;
        }
        else if (st == 0xFB)              // continue
        {
            if (midiClockMode) midiTimeout = (long) (5.0 * fs);
            running = true;
        }
        else if (st == 0xFC)              // stop
        {
            if (midiClockMode) midiTimeout = (long) (5.0 * fs);
            running = false;
        }
        return;
    }
    if (midiClockMode) midiTimeout = (long) (5.0 * fs);
    if (st == 0xF2)                       // song position pointer: only 0 is honoured
    {
        if (e.d1 == 0 && e.d2 == 0) { doReset(); midiPulse = 0; }
        return;
    }
    int ch = midiChannel.load();
    if ((st & 0xF0) == 0x90 && e.d2 > 0 && (ch == 0 || (st & 0x0F) == ch - 1))
    {
        if (seq.quant > 0) seq.transpose = ((int) e.d1 - 60) / 12.0f;
        if (!running) manualTrigPending = true;      // plays like a keyboard
    }
}

// ---------------------------------------------------------------------------
// Block processing
// ---------------------------------------------------------------------------
void MazeEngine::process(float* out, int n, const MidiEv* ev, int nev)
{
    while (lock.test_and_set(std::memory_order_acquire)) {}

    drain();
    for (int i = 0; i < P_COUNT; ++i) tgt[i] = target[i].load(std::memory_order_relaxed);
    for (int i = 0; i < I_COUNT; ++i) cab[i] = cable[i].load(std::memory_order_relaxed);
    seq.unipolar = cvPolarity.load() != 0;

    int pos = 0, e = 0;
    while (pos < n)
    {
        int next = n;
        if (e < nev) next = std::clamp(ev[e].pos, pos, n);
        if (next > pos) { render(out + pos, next - pos); updateHolds(next - pos); pos = next; }
        while (e < nev && std::clamp(ev[e].pos, 0, n) <= pos) { handleMidi(ev[e]); ++e; }
    }
    if (n == 0) updateHolds(0);
    publish();
    lock.clear(std::memory_order_release);
}

void MazeEngine::publish()
{
    uint8_t l[16];
    if (ovLeft > 0 && ovType != 0)
    {
        for (auto& c : l) c = LED_OFF;
        switch (ovType)
        {
            case 1: for (int i = 0; i < seq.s[ovArg].len; ++i) l[ovArg * 8 + i] = LED_GREEN; break;
            case 2: for (auto& c : l) c = LED_GREEN; l[std::clamp(ovArg, 0, 15)] = LED_RED; break;
            case 3: for (auto& c : l) c = LED_YELLOW; l[std::clamp(ovArg, 0, 15)] = LED_RED; break;
            case 6:
                for (auto& c : l) c = ovArg == 0 ? LED_GREEN : LED_RED;
                if (ovArg > 0) l[ovArg - 1] = LED_GREEN;
                break;
            case 4: case 5:
            {
                double el = (double) (ovTotal - ovLeft) / hostSr;
                bool on = ((int) (el / 0.15)) % 2 == 0;
                for (auto& c : l) c = on ? (ovType == 4 ? LED_GREEN : LED_ORANGE) : LED_OFF;
                break;
            }
            default: break;
        }
    }
    else seq.leds(l);
    for (int i = 0; i < 16; ++i) ledOut[(size_t) i].store(l[i], std::memory_order_relaxed);

    runningFlag.store(running);
    chainedFlag.store(seq.chained);
    quantFlag.store(seq.quant);
    midiClockFlag.store(midiClockMode);
    clockLed.store(clockPulse > 0 ? 1.0f : 0.0f);
    trigLed[0].store(trigPulse[0] > 0 ? 1.0f : 0.0f);
    trigLed[1].store(trigPulse[1] > 0 ? 1.0f : 0.0f);
}

void MazeEngine::render(float* out, int n)
{
    const int K = (int) firK.size();
    for (int i = 0; i < n; ++i)
    {
        float y = 0;
        for (int o = 0; o < os; ++o)
        {
            hist[(size_t) histPos] = tick();
            histPos = (histPos + 1) % K;
        }
        if (os == 1) y = hist[(size_t) ((histPos + K - 1) % K)];
        else
        {
            // newest sample is at histPos-1; kernel is symmetric
            int idx = histPos;
            for (int k = 0; k < K; ++k)
            {
                y += hist[(size_t) idx] * firK[(size_t) k];
                if (++idx == K) idx = 0;
            }
        }
        if (!std::isfinite(y)) { y = 0; svfS1 = svfS2 = 0; eg1.v = eg2.v = 0; }
        out[i] = y;
    }
}

float MazeEngine::quantCached(int k, QCache& c, float range)
{
    if (c.hold != seq.cvHold[k] || c.range != range || c.tr != seq.transpose || c.q != seq.quant)
    {
        c.hold = seq.cvHold[k]; c.range = range; c.tr = seq.transpose; c.q = seq.quant;
        c.val = seq.quantOut(k, range);
    }
    return c.val;
}

// ---------------------------------------------------------------------------
// One internal-rate sample of the whole instrument
// ---------------------------------------------------------------------------
float MazeEngine::tick()
{
    // ---- smooth the panel ------------------------------------------------------
    for (int i = 0; i < P_COUNT; ++i) cur[i] += (tgt[i] - cur[i]) * smoothA;
    const int order = (int) (tgt[P_ORDER] + 0.5f);

    // ---- clock ---------------------------------------------------------------------
    bool baseEdge = false;
    if (midiClockMode)
    {
        if (midiEdgePending) { baseEdge = true; midiEdgePending = false; }
        if (--midiTimeout <= 0) { midiClockMode = false; midiEdgePending = false; }
    }
    else
    {
        float hz = 0.25f * std::pow(64.0f, cur[P_TEMPO]);
        clockPhase += hz * invFs;
        if (clockPhase >= 1.0f) { clockPhase -= 1.0f; baseEdge = true; }
    }
    if (baseEdge) clockPulse = (int) (0.005 * fs);

    bool clk1 = patched(I_CLOCK1) ? schClk1.rise(jackIn(I_CLOCK1)) : baseEdge;
    bool clk2 = patched(I_CLOCK2) ? schClk2.rise(jackIn(I_CLOCK2))
                                  : (patched(I_CLOCK1) ? clk1 : baseEdge);

    // ---- digital inputs ---------------------------------------------------------------
    if (patched(I_BITFLIP1) && schFlip1.rise(jackIn(I_BITFLIP1))) seq.flipWrite(0);
    if (patched(I_BITFLIP2) && schFlip2.rise(jackIn(I_BITFLIP2))) seq.flipWrite(1);
    if (patched(I_RESET) && schReset.rise(jackIn(I_RESET)))
    {
        doReset();
        if (resetMode.load() == 1) seq.recallBuffer();
    }

    // ---- sequencers -----------------------------------------------------------------------
    bool t1 = false, t2 = false;
    const int pulseLen = (int) (0.005 * fs);
    if (running)
    {
        if (clk1) seq.step(0, t1, tgt[P_CORRUPT1], held[B_FLIP1] && !held[B_SHIFT1]);
        if (clk2) seq.step(1, t2, tgt[P_CORRUPT2], held[B_FLIP2] && !held[B_SHIFT2]);
    }
    if (t1) trigPulse[0] = pulseLen;
    if (t2) trigPulse[1] = pulseLen;

    // ---- envelope triggering ---------------------------------------------------------------
    const bool eg2Patched = patched(I_EG2_TRIG);
    if (t1 || t2)
    {
        float mix = cur[P_EG_TRIG_MIX];
        float v1 = std::min(1.0f, 2.0f * (1.0f - mix)), v2 = std::min(1.0f, 2.0f * mix);
        float v = std::max(t1 ? v1 : 0.0f, t2 ? v2 : 0.0f);
        if (v > 0.001f) trigEnv(v, !eg2Patched);
    }
    bool trigNode = manualTrigPending;
    manualTrigPending = false;
    if (patched(I_TRIGGER) && schTrig.rise(jackIn(I_TRIGGER))) trigNode = true;
    if (trigNode) { trigEnv(1.0f, !eg2Patched); manualTrigPulse = pulseLen; }
    if (eg2Patched && schEg2.rise(jackIn(I_EG2_TRIG))) eg2.trigger(1.0f);

    // ---- envelopes ------------------------------------------------------------------------------
    auto runEnv = [&](Env& e, float decayParam)
    {
        if (e.rising)
        {
            e.v += (e.peak - e.v) * (1.0f - std::exp(-1.0f / (0.0002f * (float) fs)));
            if (e.v >= e.peak * 0.995f) { e.v = e.peak; e.rising = false; }
        }
        else
        {
            float T = 0.01f * std::pow(600.0f, decayParam);       // ~10 ms .. 6 s
            float tau = T / 4.6f;
            e.v *= std::exp(-invFs / tau);
            if (e.v < 1e-5f) e.v = 0;
        }
    };
    runEnv(eg1, cur[P_EG1_DECAY]);
    runEnv(eg2, cur[P_EG2_DECAY]);

    // ---- sequencer CV ---------------------------------------------------------------------
    const float rng1 = cur[P_RANGE1], rng2 = cur[P_RANGE2];
    const float q1 = quantCached(0, qc[0], rng1);
    const float q2 = quantCached(1, qc[1], rng2);
    const float r1 = seq.rawOut(0, rng1);
    const float r2 = seq.rawOut(1, rng2);

    // ---- oscillators ----------------------------------------------------------------------
    const float qtz = 0.96f;
    float a1 = cur[P_VCO_SEQ1];
    float seqV1 = a1 >= qtz ? q1 : r1 * (a1 / qtz);
    float vcoOct = std::log2(20.0f) + cur[P_VCO_FREQ] * std::log2(250.0f)
                 + bip(cur[P_VCO_EG1]) * eg1.v + seqV1
                 + (patched(I_VCO_1VOCT) ? jackIn(I_VCO_1VOCT) : 0.0f);
    float fVco = std::exp2(clampf(vcoOct, -2.0f, 16.0f));
    const float nyq = 0.45f * (float) fs;
    fVco = std::min(fVco, nyq);

    float a2 = cur[P_MVCO_SEQ2];
    float seqV2 = a2 >= qtz ? q2 : r2 * (a2 / qtz);
    float mOct = std::log2(0.1f) + cur[P_MVCO_FREQ] * std::log2(13000.0f)
               + bip(cur[P_MVCO_EG1]) * eg1.v + seqV2
               + (patched(I_MVCO_1VOCT) ? jackIn(I_MVCO_1VOCT) : 0.0f);
    float fMod = std::min(std::exp2(clampf(mOct, -8.0f, 16.0f)), nyq);

    // MOD VCO (triangle, sync-able)
    if (patched(I_MVCO_SYNC) && schSync.rise(jackIn(I_MVCO_SYNC) * 1.0f)) ph2 = 0;
    ph2 += fMod * invFs;
    ph2 -= std::floor(ph2);
    float tri = ph2 < 0.25f ? 4 * ph2 : (ph2 < 0.75f ? 2 - 4 * ph2 : 4 * ph2 - 4);
    mvcoOut = 5.0f * tri;

    // VCO (sine) with thru-zero linear FM from the MOD VCO
    float fm = cur[P_MVCO_FM];
    float dev = fm * fm * 6.0f * fVco;
    ph1 += (fVco + dev * tri) * invFs;
    ph1 -= std::floor(ph1);
    float vco = 5.0f * std::sin(2.0f * kPi * ph1);

    float ring = vco * mvcoOut * 0.2f;

    // noise with tone control
    float w = noiseRng.uni() * 2.0f - 1.0f;
    noiseLp += 0.06f * (w - noiseLp);
    noiseLp2 += 0.28f * (w - noiseLp2);
    float low = noiseLp * 3.2f, high = (w - noiseLp2) * 1.4f;
    float tone = cur[P_NOISE_TONE];
    float noise = clampf(5.0f * 1.5f * (low * (1.0f - tone) + high * tone), -5.0f, 5.0f);

    // saturating mixer (noon = unity, overdrive above)
    auto lvl = [](float p) { return p <= 0.5f ? p * 2.0f : 1.0f + (p - 0.5f) * 6.0f; };
    float mixer = softclip(
        softclip(vco * lvl(cur[P_VCO_LVL]), 6.0f) + softclip(mvcoOut * lvl(cur[P_MVCO_LVL]), 6.0f)
        + softclip(ring * lvl(cur[P_RING_LVL]), 6.0f) + softclip(noise * lvl(cur[P_NOISE_LVL]), 6.0f), 8.0f);

    // utility mixer
    float u1 = patched(I_UMIX1) ? jackIn(I_UMIX1) : ring;
    float u2 = patched(I_UMIX2) ? jackIn(I_UMIX2) : 0.0f;
    float umix = u1 * cur[P_UMIX1_LVL] + u2;

    // ---- parallel voice paths ------------------------------------------------------------------------
    auto doVcw = [&](float in)
    {
        float cv = patched(I_VCW_FOLD) ? jackIn(I_VCW_FOLD) : eg1.v;
        float f = cur[P_VCW_FOLD] + cv * bip(cur[P_VCW_EG1]) * 0.125f
                + q1 * cur[P_VCW_SEQ1] * 0.2f;
        f = clampf(f, 0.0f, 1.0f);
        float a = 0.02f + 40.0f * f * f;
        float x = in * 0.2f + bip(cur[P_VCW_BIAS]) * 0.8f;
        float y = std::sin(a * x) / std::min(a, 1.0f) * 5.0f;
        // remove the DC the bias creates
        float d = y - vcwDcX + 0.9995f * vcwDcY;
        vcwDcX = y; vcwDcY = d;
        return d;
    };
    auto doVcf = [&](float in)
    {
        float cv = patched(I_VCF_CUTOFF) ? jackIn(I_VCF_CUTOFF) : eg1.v;
        float oct = std::log2(20.0f) + cur[P_VCF_CUTOFF] * 10.0f + cv * bip(cur[P_VCF_EG1])
                  + q2 * cur[P_VCF_SEQ2];
        float fc = clampf(std::exp2(oct), 10.0f, std::min(22000.0f, 0.45f * (float) fs));
        float g = std::tan(kPi * fc * invFs);
        float r = cur[P_VCF_RES];
        float k = std::max(0.002f, 2.0f * std::pow(1.0f - r * 0.995f, 1.5f));
        float hp = (in - (k + g) * svfS1 - svfS2) / (1.0f + k * g + g * g);
        float bp = g * hp + svfS1;
        svfS1 = softclip(g * hp + bp, 14.0f);
        float lp = g * bp + svfS2;
        svfS2 = softclip(g * bp + lp, 14.0f);
        float m = cur[P_VCF_MODE];
        return lp * (1.0f - m) + bp * k * m;
    };

    float vcwIn, vcfIn;
    if (order == 2)      // VCF -> VCW
    {
        vcfIn = patched(I_VCF_IN) ? jackIn(I_VCF_IN) : mixer;
        vcfCore = doVcf(vcfIn);
        vcwIn = patched(I_VCW_IN) ? jackIn(I_VCW_IN) : vcfCore;
        vcwCore = doVcw(vcwIn);
    }
    else
    {
        vcwIn = patched(I_VCW_IN) ? jackIn(I_VCW_IN) : mixer;
        vcwCore = doVcw(vcwIn);
        vcfIn = patched(I_VCF_IN) ? jackIn(I_VCF_IN) : (order == 1 ? vcwCore : mixer);
        vcfCore = doVcf(vcfIn);
    }

    float vcaW = clampf((patched(I_VCW_VCA_CV) ? jackIn(I_VCW_VCA_CV) : eg2.v) * 0.125f, 0.0f, 1.2f);
    float vcaF = clampf((patched(I_VCF_VCA_CV) ? jackIn(I_VCF_VCA_CV) : eg2.v) * 0.125f, 0.0f, 1.2f);
    float bl = clampf(cur[P_BLEND] + (patched(I_BLEND) ? jackIn(I_BLEND) * 0.1f : 0.0f), 0.0f, 1.0f);
    float vol = cur[P_VOLUME];
    float vca = (vcwCore * vcaW * (1.0f - bl) + vcfCore * vcaF * bl) * vol * vol;

    // ---- jack outputs ------------------------------------------------------------------------------------
    outv[O_VCA] = vca;
    outv[O_MVCO] = mvcoOut;
    outv[O_NOISE] = noise;
    outv[O_MIXER] = mixer;
    outv[O_EG1] = eg1.v;
    outv[O_EG2] = eg2.v;
    outv[O_UMIX] = umix;
    outv[O_SEQ1_CV] = q1;
    outv[O_SEQ2_CV] = q2;
    outv[O_SEQ1_TRIG] = trigPulse[0] > 0 ? 5.0f : 0.0f;
    outv[O_SEQ2_TRIG] = trigPulse[1] > 0 ? 5.0f : 0.0f;
    outv[O_CLOCK] = clockPulse > 0 ? 5.0f : 0.0f;
    for (int i = 0; i < O_COUNT; ++i) prevOut[i] = outv[i];
    if (clockPulse > 0) --clockPulse;
    if (trigPulse[0] > 0) --trigPulse[0];
    if (trigPulse[1] > 0) --trigPulse[1];
    if (manualTrigPulse > 0) --manualTrigPulse;

    // ---- to the host: Eurorack level -> DAW level, soft ceiling, DC block ----------------------------
    float y = softclip(vca * 0.16f, 1.0f);   // 5 V peak = -2 dBFS, linear below 0.8
    float o = y - dcInX + 0.9995f * dcInY;
    dcInX = y; dcInY = o;
    return o;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
namespace
{
struct W
{
    std::vector<uint8_t>& v;
    void u8(uint8_t x) { v.push_back(x); }
    void i32(int32_t x) { for (int i = 0; i < 4; ++i) v.push_back((uint8_t) (x >> (8 * i))); }
    void f32(float x) { int32_t b; std::memcpy(&b, &x, 4); i32(b); }
};
struct R
{
    const uint8_t* p; size_t n, i = 0; bool ok = true;
    uint8_t u8() { if (i + 1 > n) { ok = false; return 0; } return p[i++]; }
    int32_t i32() { if (i + 4 > n) { ok = false; return 0; } int32_t x = 0; for (int k = 0; k < 4; ++k) x |= (int32_t) p[i + k] << (8 * k); i += 4; return x; }
    float f32() { int32_t b = i32(); float x; std::memcpy(&x, &b, 4); return x; }
};
void wSeq(W& w, const SeqData& s) { w.i32(s.len); for (int i = 0; i < 8; ++i) { w.u8(s.bit[i]); w.f32(s.volt[i]); } }
void rSeq(R& r, SeqData& s)
{
    s.len = std::clamp((int) r.i32(), 1, 8);
    for (int i = 0; i < 8; ++i) { s.bit[i] = r.u8() != 0; float v = r.f32(); s.volt[i] = std::isfinite(v) ? clampf(v, -5.f, 5.f) : 0.f; }
}
} // namespace

void MazeEngine::saveState(std::vector<uint8_t>& out)
{
    while (lock.test_and_set(std::memory_order_acquire)) {}
    out.clear();
    W w { out };
    w.i32(0x455A414D); w.i32(1);
    wSeq(w, seq.s[0]); wSeq(w, seq.s[1]);
    w.u8(seq.chained); w.i32(seq.quant);
    for (int k = 0; k < 2; ++k) { w.i32(seq.play[k]); w.i32(seq.woff[k]); w.i32(seq.rot[k]); w.f32(seq.cvHold[k]); }
    wSeq(w, seq.buffer.s[0]); wSeq(w, seq.buffer.s[1]);
    w.i32(seq.buffer.quant); w.u8(seq.buffer.chained); w.i32(seq.buffer.woff[0]); w.i32(seq.buffer.woff[1]);
    w.i32(midiChannel.load()); w.i32(midiDiv.load()); w.i32(resetMode.load()); w.i32(cvPolarity.load());
    for (int i = 0; i < I_COUNT; ++i) w.i32(cable[i].load());
    lock.clear(std::memory_order_release);
}

bool MazeEngine::loadState(const uint8_t* d, size_t n)
{
    R r { d, n };
    if (r.i32() != 0x455A414D || r.i32() != 1) return false;
    SeqPair t = seq;
    rSeq(r, t.s[0]); rSeq(r, t.s[1]);
    t.chained = r.u8() != 0; t.quant = std::clamp((int) r.i32(), 0, 15);
    for (int k = 0; k < 2; ++k) { t.play[k] = r.i32(); t.woff[k] = r.i32(); t.rot[k] = r.i32(); t.cvHold[k] = r.f32(); }
    rSeq(r, t.buffer.s[0]); rSeq(r, t.buffer.s[1]);
    t.buffer.quant = std::clamp((int) r.i32(), 0, 15); t.buffer.chained = r.u8() != 0;
    t.buffer.woff[0] = r.i32(); t.buffer.woff[1] = r.i32();
    int ch = r.i32(), dv = r.i32(), rm = r.i32(), pol = r.i32();
    int cb[I_COUNT];
    for (int i = 0; i < I_COUNT; ++i) cb[i] = r.i32();
    if (!r.ok) return false;
    for (int k = 0; k < 2; ++k)
    {
        int sp = t.span(k);
        t.play[k] = ((t.play[k] % sp) + sp) % sp;
        t.woff[k] = ((t.woff[k] % sp) + sp) % sp;
        t.rot[k] = std::max(0, t.rot[k]);
        t.fresh[k] = true;
        if (!std::isfinite(t.cvHold[k])) t.cvHold[k] = 0;
    }
    while (lock.test_and_set(std::memory_order_acquire)) {}
    seq = t;
    midiChannel.store(std::clamp(ch, 0, 16)); midiDiv.store(std::clamp(dv, 1, 16));
    resetMode.store(rm ? 1 : 0); cvPolarity.store(pol ? 1 : 0);
    for (int i = 0; i < I_COUNT; ++i)
        cable[i].store((i == I_MIDI || cb[i] < 0 || cb[i] >= O_COUNT) ? -1 : cb[i]);
    lock.clear(std::memory_order_release);
    return true;
}
} // namespace maze

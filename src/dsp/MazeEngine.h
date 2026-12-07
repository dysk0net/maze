// maze - audio / control engine. No JUCE dependency so it can be unit-tested.
// (c) dyskonnekt.
#pragma once
#include "MazeCommon.h"
#include "Sequencer.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace maze
{
struct MidiEv
{
    int pos;            // sample offset inside the block
    uint8_t status, d1, d2;
};

// lock-free single producer / single consumer queue for UI -> audio commands
struct UiCmd { int type = 0, a = 0, b = 0; };

class CmdQueue
{
public:
    bool push(const UiCmd& c)
    {
        uint32_t w = wr.load(std::memory_order_relaxed);
        uint32_t nx = (w + 1) % N;
        if (nx == rd.load(std::memory_order_acquire)) return false;
        buf[w] = c;
        wr.store(nx, std::memory_order_release);
        return true;
    }
    bool pop(UiCmd& c)
    {
        uint32_t r = rd.load(std::memory_order_relaxed);
        if (r == wr.load(std::memory_order_acquire)) return false;
        c = buf[r];
        rd.store((r + 1) % N, std::memory_order_release);
        return true;
    }
private:
    static constexpr uint32_t N = 512;
    UiCmd buf[N];
    std::atomic<uint32_t> wr { 0 }, rd { 0 };
};

enum CmdType { C_BUTTON = 1, C_QUANT, C_SAVEBUF, C_RECALL, C_CLEAR, C_MIDIDIV, C_MIDICH,
               C_RESETMODE, C_POLARITY, C_RANDOMISE };

class MazeEngine
{
public:
    MazeEngine();

    void prepare(double hostSampleRate);
    int  latencySamples() const { return latency; }

    // ---- control surface (message thread) -------------------------------------
    void setParam(int id, float v) { target[id].store(v, std::memory_order_relaxed); }
    float getParam(int id) const { return target[id].load(std::memory_order_relaxed); }

    bool setCable(int inJack, int outJack);      // outJack < 0 -> unplug
    int  getCable(int inJack) const { return cable[inJack].load(); }
    void clearCables() { for (auto& c : cable) c.store(-1); }

    void pushButton(int b, bool down) { cmds.push({ C_BUTTON, b, down ? 1 : 0 }); }
    void pushCmd(int type, int a = 0, int b = 0) { cmds.push({ type, a, b }); }

    // ---- audio ---------------------------------------------------------------------
    void process(float* out, int n, const MidiEv* ev, int nev);

    // ---- display (message thread) -----------------------------------------
    void readLeds(uint8_t out[16]) const { for (int i = 0; i < 16; ++i) out[i] = ledOut[i].load(std::memory_order_relaxed); }
    bool isRunning() const { return runningFlag.load(); }
    bool isChained() const { return chainedFlag.load(); }
    int  quantMode() const { return quantFlag.load(); }
    bool midiClockActive() const { return midiClockFlag.load(); }
    bool buttonHeld(int b) const { return heldFlag[b].load(); }
    float clockLedLevel() const { return clockLed.load(); }
    float trigLedLevel(int k) const { return trigLed[k].load(); }

    // ---- settings (persisted) ------------------------------------------------
    std::atomic<int> midiChannel { 0 };      // 0 = OMNI, 1..16
    std::atomic<int> midiDiv { 6 };          // 1..16 (24 PPQN dividers)
    std::atomic<int> resetMode { 0 };        // 0 reset only, 1 reset + recall buffer
    std::atomic<int> cvPolarity { 0 };       // 0 bipolar +-5V, 1 unipolar 0..5V

    // ---- state ---------------------------------------------------------------
    void saveState(std::vector<uint8_t>& out);
    bool loadState(const uint8_t* data, size_t size);

    // exposed for tests / UI
    SeqPair seq;

private:
    struct Env
    {
        float v = 0, peak = 0;
        bool  rising = false;
        void trigger(float vel) { peak = 8.0f * vel; rising = true; }
    };
    struct Schmitt
    {
        bool s = false;
        bool rise(float v)
        {
            if (!s && v > 2.5f) { s = true; return true; }
            if (s && v < 1.2f) s = false;
            return false;
        }
    };
    struct QCache { float hold = 1e9f, range = 1e9f, tr = 1e9f; int q = -1; float val = 0; };

    // helpers
    void render(float* out, int n);
    float tick();
    void handleMidi(const MidiEv& e);
    void drain();
    void buttonDown(int id);
    void buttonUp(int id);
    void updateHolds(int n);
    void publish();
    void fireSeqTriggersFromButtons(const bool t[2]);
    void setOverlay(int type, int arg, float seconds);
    void trigEnv(float vel1, bool toEg2);
    float quantCached(int k, QCache& c, float range);
    void doReset();

    bool patched(int j) const { return cab[j] >= 0; }
    float jackIn(int j) const { return prevOut[cab[j]]; }
    // exactly linear up to 80 % of `lim`, then a smooth tanh knee towards `lim`
    static float softclip(float x, float lim)
    {
        const float k = 0.8f * lim, ax = std::fabs(x);
        if (ax <= k) return x;
        float y = k + (lim - k) * std::tanh((ax - k) / (lim - k));
        return x < 0 ? -y : y;
    }

    // static config
    double hostSr = 44100, fs = 44100 * 4;
    int os = 4, latency = 0;
    float invFs = 1.0f / (44100.0f * 4);
    std::vector<float> firK;     // decimation FIR
    std::vector<float> hist;     // circular history
    int histPos = 0;

    // params
    std::array<std::atomic<float>, P_COUNT> target;
    float tgt[P_COUNT] {};
    float cur[P_COUNT] {};
    float smoothA = 0.01f;

    // cables
    std::array<std::atomic<int>, I_COUNT> cable;
    int cab[I_COUNT];
    float prevOut[O_COUNT] {};
    float outv[O_COUNT] {};

    CmdQueue cmds;
    std::atomic_flag lock = ATOMIC_FLAG_INIT;

    // transport / clock
    bool running = false;
    float clockPhase = 0;
    bool midiClockMode = false;
    long midiTimeout = 0;
    bool midiEdgePending = false;
    int midiPulse = 0;
    int clockPulse = 0, trigPulse[2] = { 0, 0 }, midiTrigPulse = 0, manualTrigPulse = 0;
    bool manualTrigPending = false;
    Schmitt schClk1, schClk2, schFlip1, schFlip2, schReset, schTrig, schEg2, schSync;

    // buttons
    bool held[B_COUNT] {};
    bool consumed[B_COUNT] {};
    long bufferHold = 0;
    bool clearArmed = false;
    // overlay
    int ovType = 0, ovArg = 0;
    long ovLeft = 0, ovTotal = 0;

    // voice
    Env eg1, eg2;
    float ph1 = 0, ph2 = 0;
    float mvcoOut = 0;
    float noiseLp = 0, noiseLp2 = 0;
    float svfS1 = 0, svfS2 = 0;
    float vcfCore = 0, vcwCore = 0;
    float dcInX = 0, dcInY = 0, dcOutX = 0, dcOutY = 0;
    float vcwDcX = 0, vcwDcY = 0;
    QCache qc[2];

    // display
    std::array<std::atomic<uint8_t>, 16> ledOut;
    std::atomic<bool> runningFlag { false }, chainedFlag { false }, midiClockFlag { false };
    std::atomic<int> quantFlag { 2 };
    std::array<std::atomic<bool>, B_COUNT> heldFlag;
    std::atomic<float> clockLed { 0 };
    std::array<std::atomic<float>, 2> trigLed;
    Rng noiseRng;
};
} // namespace maze

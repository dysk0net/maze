#pragma once
#include <JuceHeader.h>
#include "DSP/Modules.h"
#include "PatchBay.h"
#include "Sequencer.h"

namespace maze
{
// ---------------------------------------------------------------------------
// Parameter snapshot (pulled from the APVTS each block)
// ---------------------------------------------------------------------------
struct Params
{
    float vcoFreq = 0.0f, modVcoFreq = 0.0f;      // volts +-5
    float fmAmt = 0.0f;
    float vcoEg1Amt = 0.0f, modVcoEg1Amt = 0.0f;  // bipolar +-1
    float seq1Amt = 0.0f, seq2Amt = 0.0f;         // 0..1 (1.0 = QTZ)
    float vcoLvl = 1.0f, modVcoLvl = 0.0f, ringLvl = 0.0f, noiseLvl = 0.0f;
    float noiseTone = 0.5f;
    float vcwFold = 0.0f, vcwBias = 0.0f, vcwEg1Amt = 0.0f, vcwSeq1Amt = 0.0f;
    float vcfCutoffKnob = 0.5f, vcfRes = 0.2f, vcfMode = 0.0f;
    float vcfEg1Amt = 0.0f, vcfSeq2Amt = 0.0f;
    float blendKnob = 0.0f;                        // -1 .. +1
    float eg1Decay = 0.3f, eg2Decay = 0.4f;
    float umix1Lvl = 0.8f;
    float volume = 0.8f;
    int   order = 0;                               // 0 parallel, 1 VCW->VCF, 2 VCF->VCW
    bool  runStop = false;
    float tempo = 120.0f;
    int   seq1Len = 8, seq2Len = 8;
    int   seq1Scale = 1, seq2Scale = 2;
    int   seq1Range = 5, seq2Range = 5;
    float seq1Prob = 0.0f, seq2Prob = 0.0f;
    bool  freeze1 = false, freeze2 = false, link16 = false;
    int   syncMode = 0;                            // 0 internal, 1 DAW, 2 MIDI
    int   midiChannel = 0;                         // 0 = omni
};

// Per-block inputs handed to the engine by the processor.
// All patch-sourced values are pre-scaled: CV in volts (+-5),
// audio inputs already converted to +-1.
struct BlockIO
{
    float cvIn[patch::numIns] = {};                // volts
    bool  patched[patch::numIns] = {};             // cable inserted? (breaks normal)

    float seq1CV = 0.0f, seq2CV = 0.0f;            // current step volts
    bool  seq1Stepped = false, seq2Stepped = false;

    float midiNoteVolts = 0.0f;
    bool  midiGate = false, midiGateRising = false;
    bool  manualTrigger = false;
    bool  runStarted = false;
    float dawBpm = 120.0f;
    bool  dawPlaying = false;
};

// ---------------------------------------------------------------------------
// The voice: oscillators -> saturating mixer -> VCW / VCF (ORDER) -> path
// VCAs -> BLEND -> VOLUME, with EG1/EG2 and the two generative sequencers.
// ---------------------------------------------------------------------------
class SynthEngine
{
public:
    void setPatchBay (PatchBay* pb)      { patchBay = pb; }
    void setSequencers (SequencerPair* s){ seqs = s; }

    void prepare (double sampleRate, int maxBlock);
    void render (juce::AudioBuffer<float>& buffer, const Params& p, const BlockIO& io);

    // patch output node values (volts), refreshed every block
    float node[patch::numOuts] = {};

    std::atomic<int>  displayStep1 { 0 };
    std::atomic<int>  displayStep2 { 0 };
    std::atomic<bool> displayRunning { false };

private:
    double sr = 44100.0;

    PatchBay* patchBay = nullptr;
    SequencerPair* seqs = nullptr;

    SineOsc vco;
    TriangleOsc modVco;
    ToneNoise noise;
    WaveFolder folder;
    StateVariableFilter svf;
    DecayEG eg1, eg2;

    Smoother cutoffSm, foldSm, blendSm;

    // patch-input edge detection state
    float prevTrigIn = 0.0f, prevEg2Trig = 0.0f, prevReset = 0.0f;

    bool rising (float prev, float v) const { return prev <= 2.5f && v > 2.5f; }

    float eg1Level = 0.0f, eg2Level = 0.0f;
    float lastMod = 0.0f, lastNoise = 0.0f, lastMix = 0.0f, lastUm = 0.0f;
    float clockPhase = 0.0f;
};
} // namespace maze

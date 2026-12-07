// maze - parallel generative semi-modular synth (VST3)
// (c) dyskonnekt. Personal project.
//
// Shared enums / tables for the engine and the UI.
#pragma once
#include <cstdint>

namespace maze
{
// ---------------------------------------------------------------------------
// Panel parameters (knobs). Values are normalised 0..1 unless noted.
// Bipolar attenuverters use 0.5 = centre (12 o'clock) = zero.
// ---------------------------------------------------------------------------
enum ParamId
{
    P_VCO_FREQ = 0,
    P_VCO_EG1,        // bipolar
    P_VCO_SEQ1,       // 0..1, last detent = QTZ
    P_MVCO_FREQ,
    P_MVCO_EG1,       // bipolar
    P_MVCO_SEQ2,      // 0..1, last detent = QTZ
    P_MVCO_FM,

    P_VCO_LVL,
    P_RING_LVL,
    P_MVCO_LVL,
    P_NOISE_LVL,
    P_NOISE_TONE,

    P_VCW_FOLD,
    P_VCW_BIAS,       // bipolar
    P_VCW_EG1,        // bipolar (EG1 / CV attenuverter)
    P_VCW_SEQ1,

    P_VCF_CUTOFF,
    P_VCF_RES,
    P_VCF_MODE,       // 0 = LP .. 1 = BP
    P_VCF_EG1,        // bipolar (EG1 / CV attenuverter)
    P_VCF_SEQ2,

    P_BLEND,
    P_ORDER,          // 0 PARALLEL, 1 VCW>VCF, 2 VCF>VCW  (stored as 0..2)
    P_UMIX1_LVL,
    P_VOLUME,

    P_TEMPO,
    P_EG_TRIG_MIX,
    P_EG1_DECAY,
    P_EG2_DECAY,
    P_CORRUPT1,
    P_CORRUPT2,
    P_RANGE1,
    P_RANGE2,

    P_COUNT
};

struct ParamInfo
{
    const char* id;
    const char* name;
    float def;   // default (normalised, or index for ORDER)
    float maxv;  // 1 for knobs, 2 for ORDER
};

inline const ParamInfo* paramTable()
{
    static const ParamInfo t[P_COUNT] = {
        { "vcoFreq",   "VCO Frequency",       0.50f, 1.f },
        { "vcoEg1",    "VCO EG1 Amt",         0.50f, 1.f },
        { "vcoSeq1",   "VCO SEQ1 Amt",        1.00f, 1.f },
        { "mvcoFreq",  "MOD VCO Frequency",   0.42f, 1.f },
        { "mvcoEg1",   "MOD VCO EG1 Amt",     0.50f, 1.f },
        { "mvcoSeq2",  "MOD VCO SEQ2 Amt",    0.00f, 1.f },
        { "mvcoFm",    "MOD VCO FM Amt",      0.00f, 1.f },

        { "vcoLvl",    "VCO Level",           0.50f, 1.f },
        { "ringLvl",   "RING MOD Level",      0.00f, 1.f },
        { "mvcoLvl",   "MOD VCO Level",       0.00f, 1.f },
        { "noiseLvl",  "NOISE Level",         0.00f, 1.f },
        { "noiseTone", "NOISE Tone",          0.50f, 1.f },

        { "vcwFold",   "VCW Fold",            0.00f, 1.f },
        { "vcwBias",   "VCW Bias",            0.50f, 1.f },
        { "vcwEg1",    "VCW EG1/CV Amt",      0.50f, 1.f },
        { "vcwSeq1",   "VCW SEQ1 Amt",        0.00f, 1.f },

        { "vcfCutoff", "VCF Cutoff",          1.00f, 1.f },
        { "vcfRes",    "VCF Resonance",       0.00f, 1.f },
        { "vcfMode",   "Filter Mode (LP-BP)", 0.00f, 1.f },
        { "vcfEg1",    "VCF EG1/CV Amt",      0.50f, 1.f },
        { "vcfSeq2",   "VCF SEQ2 Amt",        0.00f, 1.f },

        { "blend",     "BLEND",               0.50f, 1.f },
        { "order",     "ORDER",               0.00f, 2.f },
        { "umix1Lvl",  "U MIX 1 Level",       0.00f, 1.f },
        { "volume",    "VOLUME",              0.60f, 1.f },

        { "tempo",     "TEMPO",               0.50f, 1.f },
        { "egTrigMix", "EG TRIG MIX",         0.50f, 1.f },
        { "eg1Decay",  "EG1 Decay",           0.35f, 1.f },
        { "eg2Decay",  "EG2 (VCA) Decay",     0.50f, 1.f },
        { "corrupt1",  "SEQ1 CORRUPT",        0.00f, 1.f },
        { "corrupt2",  "SEQ2 CORRUPT",        0.00f, 1.f },
        { "range1",    "SEQ1 CV RANGE",       0.35f, 1.f },
        { "range2",    "SEQ2 CV RANGE",       0.35f, 1.f },
    };
    return t;
}

// ---------------------------------------------------------------------------
// Patch bay: 20 inputs + 12 outputs = 32 jacks (3.5 mm on the original).
// ---------------------------------------------------------------------------
enum InJack
{
    I_VCO_1VOCT = 0, I_MVCO_SYNC, I_MVCO_1VOCT, I_BLEND,
    I_VCW_IN, I_VCW_FOLD, I_VCW_VCA_CV,
    I_VCF_IN, I_VCF_CUTOFF, I_VCF_VCA_CV,
    I_UMIX1, I_UMIX2,
    I_EG2_TRIG, I_CLOCK1, I_BITFLIP1, I_CLOCK2, I_BITFLIP2,
    I_MIDI, I_TRIGGER, I_RESET,
    I_COUNT
};

enum OutJack
{
    O_VCA = 0, O_MVCO, O_NOISE, O_MIXER, O_EG1, O_EG2, O_UMIX,
    O_SEQ1_CV, O_SEQ1_TRIG, O_SEQ2_CV, O_SEQ2_TRIG, O_CLOCK,
    O_COUNT
};

inline const char* inJackName(int i)
{
    static const char* n[I_COUNT] = {
        "VCO 1V/OCT", "M VCO SYNC", "M VCO 1V/OCT", "BLEND",
        "VCW IN", "VCW FOLD", "VCW VCA CV",
        "VCF IN", "CUTOFF", "VCF VCA CV",
        "U MIX 1 (RING)", "U MIX 2",
        "EG2 TRIG", "CLOCK 1", "BIT FLIP 1", "CLOCK 2", "BIT FLIP 2",
        "MIDI", "TRIGGER", "RESET" };
    return n[i];
}

inline const char* outJackName(int i)
{
    static const char* n[O_COUNT] = {
        "VCA", "M VCO", "NOISE", "MIXER", "EG1", "EG2", "U MIX 1+2",
        "SEQ1 CV", "SEQ1 TRIG", "SEQ2 CV", "SEQ2 TRIG", "CLOCK" };
    return n[i];
}

// ---------------------------------------------------------------------------
// Front-panel buttons (they behave momentarily; combos need several held).
// ---------------------------------------------------------------------------
enum Button
{
    B_TRIGGER = 0, B_RUNSTOP, B_RESET, B_ADVANCE, B_BUFFER, B_CHAIN,
    B_LEN1, B_SHIFT1, B_FLIP1,
    B_LEN2, B_SHIFT2, B_FLIP2,
    B_COUNT
};

// Quantizer modes (1..16 in the manual: SEQ1 bits 1-8 then SEQ2 bits 1-8)
inline const char* quantName(int i)
{
    static const char* n[16] = {
        "Unquantized", "Chromatic", "Major", "Pentatonic", "Melodic Minor",
        "Harmonic Minor", "Diminished 6th", "Whole Tone", "Hirajoshi Pentatonic",
        "7 Sus 4 (1 4 5 b7)", "Major 7th (1 3 5 7)", "Major 13th (1 3 5 6 7 9)",
        "Minor 7th (1 b3 5 b7)", "Minor 11th (1 b3 4 5 b7 9)", "Hang Drum Tuning",
        "Quads Tuning (Minor 3rds)" };
    return n[i];
}

// LED colour codes published by the engine for the 16 sequencer LEDs
enum LedCode : uint8_t
{
    LED_OFF = 0, LED_RED = 1, LED_GREEN = 2, LED_ORANGE = 3, LED_YELLOW = 4,
    LED_WRITE_FLAG = 0x10 // OR-ed in: write head sits here (UI blinks it)
};
} // namespace maze

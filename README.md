# maze

**maze** is a Windows **VST3** instrument by **dyskonnekt**: a parallel, generative, semi-modular
synthesizer with a fully working 32-point patch bay. Personal project.

It follows the *feature set* of a well-known parallel generative hardware synth, but uses its own
faceplate, knob, key and jack designs, its own name, and its own DSP. Nothing is copied from any
manufacturer's artwork.

## Feature set

| Section | What it does |
|---|---|
| **VCO** | Sine oscillator, 1 V/oct, FREQ + EG1 AMT (bipolar) + SEQ1 AMT (last detent = **QTZ**, quantized) |
| **MOD VCO** | Triangle oscillator, audio to LFO range, sync input, FREQ + EG1 AMT + SEQ2 AMT (QTZ), thru-zero **FM AMT** into the VCO |
| **Ring mod / Noise** | Ring mod VCO x MOD VCO; noise with TONE |
| **Mixer** | VCO, MOD VCO, RING, NOISE; unity at 12 o'clock, overdrives above |
| **VCW** | Wavefolder: FOLD, BIAS, EG1/CV AMT (attenuverter), SEQ1 AMT |
| **VCF** | State-variable filter LP to BP morph (FILTER MODE), RESONANCE up to self-oscillation, EG1/CV AMT, SEQ2 AMT |
| **BLEND / ORDER** | Crossfades VCW and VCF paths; ORDER = PARALLEL / VCW>VCF / VCF>VCW; each path has its own VCA (EG2) |
| **EGs** | EG1 and EG2 decay envelopes; **EG TRIG MIX** sets how hard SEQ1 vs SEQ2 triggers hit |
| **U MIX** | Utility mixer (U MIX 1 normalled to RING, U MIX 2) |
| **Clock** | TEMPO knob, MIDI clock (24 PPQN, divider 1-16, 5 s time-out back to internal), Start/Stop/Continue/SPP 0 |
| **SEQ1 + SEQ2** | 8-bit generative shift-register style sequencers: play head + write head, LENGTH 1-8, BIT SHIFT, BIT FLIP, CORRUPT (voltage drift below noon, bit flips above), CV RANGE, 16 quantizer scales, ADVANCE, RESET, BUFFER save/recall/clear, **CHAIN SEQ** (one 16-step ring) |
| **Patch bay** | 20 inputs + 12 outputs, drag cables, normalled connections break when you plug in |
| **MIDI** | Note-on transposes the quantizer root; triggers the voice when the sequencers are stopped; channel select |

All panel key combos work (see **SETUP > Panel key combos**). On a mouse, **Shift-click or right-click**
a key to latch it, then click its partner.

Knob positions, the sequencer contents, BUFFER, quantizer, settings and all patch cables are stored in
the plug-in state (project/preset).

### Patch bay

Inputs: VCO 1V/OCT, M VCO SYNC, M VCO 1V/OCT, BLEND, VCW IN, VCW FOLD, VCW VCA CV, VCF IN, CUTOFF,
VCF VCA CV, U MIX 1, U MIX 2, EG2 TRIG, CLOCK 1, BIT FLIP 1, CLOCK 2, BIT FLIP 2, MIDI, TRIGGER, RESET.
Outputs: VCA, M VCO, NOISE, MIXER, EG1, EG2, U MIX 1+2, SEQ1 CV, SEQ1 TRIG, SEQ2 CV, SEQ2 TRIG, CLOCK.

Normalling: VCW FOLD/CUTOFF <- EG1, both VCA CVs <- EG2, U MIX 1 <- RING, VCW IN/VCF IN <- MIXER
(or the other filter, per ORDER), CLOCK 1 <- internal/MIDI clock, CLOCK 2 <- CLOCK 1, EG2 TRIG <- sequencer
triggers and TRIGGER. Outputs may feed many inputs; an input takes one cable. Feedback patches are allowed
(one sample of delay on the cable).

## Assumptions (things I could not verify from the manual text alone)

- **Panel layout:** every knob, key, LED window, the ORDER lever and all 32 jacks sit at the positions measured from a photo of the hardware panel (the editor's coordinate space is that photo, 1278 x 532). Artwork, knobs, keys and typography are original.
- **Ranges not published:** VCO 20 Hz - 5 kHz, MOD VCO 0.1 Hz - 1.3 kHz, TEMPO 0.25 - 16 steps/s, EG decay about 10 ms - 6 s, cutoff 20 Hz - 20 kHz.
- **Quantizer scales 1-16:** Unquantized, Chromatic, Major, Pentatonic (major), Melodic minor, Harmonic minor,
  Diminished (whole-half), Whole tone, Hirajoshi, 7sus4, maj7, maj13, min7, min11, Hang drum (D kurd/minor), Quads (minor 3rds).
- **MIDI jack** is the plug-in's own MIDI input (shown with an activity lamp), so it cannot take a cable.
- No audio input bus: the patch bay is internal. Only the VCA output leaves the plug-in (mono, copied to stereo).
- Sound is my own model (4x oversampled), tuned by ear and measurement, not a circuit clone.

## Build

CI (`.github/workflows/windows-vst3.yml`) builds `maze.vst3` on a Windows runner and runs the engine tests;
download it from the workflow's *Artifacts*. Copy the `maze.vst3` folder to `C:\Program Files\Common Files\VST3`.

Locally (Visual Studio + CMake):

    cmake -S . -B build -A x64
    cmake --build build --config Release --target maze_VST3
    ctest --test-dir build -C Release

`MAZE_JUCE_DIR=<path>` uses a local JUCE checkout instead of downloading JUCE 8.0.9.
The DSP lives in `src/dsp` with no JUCE dependency (`tests/engine_test.cpp` covers 88 behaviours:
quantizer, sequencer, combos, patch bay, MIDI, clocking, wavefolder, filter, state, fuzzing).

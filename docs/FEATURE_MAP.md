# maze <-> reference architecture: feature map

Every panel control and patch point of the reference instrument is present.

| Reference section      | maze control(s)                                                        |
|------------------------|------------------------------------------------------------------------|
| VCO (sine)             | VCO FREQUENCY, EG1 AMT (bipolar), SEQ1 AMT (0..QTZ)                   |
| MOD VCO (triangle)     | MOD VCO FREQUENCY, EG1 AMT (bipolar), SEQ2 AMT (0..QTZ), SYNC input   |
| MOD->VCO FM            | FM AMT (thru-zero)                                                     |
| Ring mod               | RING MOD LVL (no overdrive), output to U MIX 1 (normalled)            |
| Noise                  | NOISE LVL, NOISE TONE (dark..bright tilt)                              |
| Mixer                  | VCO/MOD/NOISE LVL overdrive above 12 o'clock (tanh saturation)         |
| VCW                    | VCW FOLD, VCW BIAS, EG1/CV AMT (attenverter), SEQ1 AMT                 |
| VCF                    | CUTOFF, RESONANCE, FILTER MODE (LP..BP), EG1/CV AMT, SEQ2 AMT          |
| Blend/Amplifiers       | BLEND (voltage controllable), ORDER (parallel / VCW>VCF / VCF>VCW), VOLUME |
| Envelopes              | EG1 DECAY, EG2 DECAY (decay-only, ~10 ms - 5 s), bipolar EG1 amounts   |
| U MIX                  | U MIX 1 LVL (IN1 normalled to RING MOD), IN2 fixed unity, 1+2 output   |
| Sequencer transport    | RUN/STOP, TRIGGER, TEMPO; external CLOCK 1/2, RESET, TRIGGER jacks     |
| Sequencer A/B          | 8 BIT buttons (random +/-5 V), BIT SHIFT, REROLL, FREEZE (buffer), length 1-8, LINK (16 steps), 16 scales, CV RANGE 1-10 oct, probability |
| Patchbay               | all 12 outputs + all 20 inputs with identical labels and normalled paths |
| MIDI                   | note in (plays both VCOs when SEQ AMT at QTZ), clock/transport, channel select |

Patch points (labels as on the reference):
- OUTPUTS: VCA, M VCO, NOISE, MIXER, EG1, EG2, U MIX 1+2, SEQ1 CV, SEQ1 TRIG, SEQ2 CV, SEQ2 TRIG, CLOCK
- INPUTS: VCO 1V/OCT, M VCO SYNC, M VCO 1V/OCT, BLEND, VCW IN, VCW FOLD, VCW VCA CV, VCF IN, CUTOFF, VCF VCA CV, U MIX 1 (RING), U MIX 2, EG2 TRIG, CLOCK 1, BIT FLIP 1, CLOCK 2, BIT FLIP 2, MIDI, TRIGGER, RESET

Normalled connections reproduced:
- VCW FOLD <- EG1 (broken by patch cable; attenuverted by EG1/CV AMT)
- VCW VCA CV / VCF VCA CV <- EG2 (broken by patch cable)
- U MIX 1 <- RING MOD
- CLOCK 1 / CLOCK 2 <- master clock; RESET <- RUN/STOP reset
- TRIGGER button and MIDI gate always available as EG2/sequencer triggers

## Intentional software adaptations

- Patch signals are exchanged at control rate (per audio block) rather than
  sample rate; internally normalled audio paths (osc->mixer->VCW/VCF, FM, ring
  mod) remain sample-accurate.
- "MIDI" jack maps to the plugin MIDI input port with selectable channel
  (Omni/1-16), which is the software equivalent of the TRS MIDI jack.
- Panel state and patch cables persist in the DAW session (the hardware stores
  nothing; a plugin must).

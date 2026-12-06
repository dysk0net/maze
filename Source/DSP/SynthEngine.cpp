#include "DSP/SynthEngine.h"

namespace maze
{
void SynthEngine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    vco.reset(); modVco.reset(); svf.reset();
    eg1.env = eg2.env = 0.0f;
    for (int i = 0; i < patch::numOuts; ++i) node[i] = 0.0f;
}

void SynthEngine::render (juce::AudioBuffer<float>& buffer, const Params& p, const BlockIO& io)
{
    const int n = buffer.getNumSamples();
    const float dt = (float) (1.0 / sr);
    const bool running = p.runStop || io.dawPlaying;

    // ---- transport / trigger logic ---------------------------------------
    const bool trigRising  = rising (prevTrigIn,  io.cvIn[patch::inTrigger]);
    const bool eg2Rising   = rising (prevEg2Trig, io.cvIn[patch::inEg2Trig]);
    const bool resetRising = rising (prevReset,   io.cvIn[patch::inReset]);
    prevTrigIn  = io.cvIn[patch::inTrigger];
    prevEg2Trig = io.cvIn[patch::inEg2Trig];
    prevReset   = io.cvIn[patch::inReset];

    if (io.runStarted || resetRising)
        seqs->reset();

    if (io.manualTrigger || trigRising || io.midiGateRising || eg2Rising || io.runStarted)
    {
        eg1.trigger();
        eg2.trigger();
    }
    else
    {
        if (io.seq1Stepped) eg1.trigger();   // TRIG outs pump the envelopes per step
        if (io.seq2Stepped) eg2.trigger();
    }

    displayRunning = running;

    // ---- resolve patch inputs --------------------------------------------
    const float vcwIn = io.patched[patch::inVcwIn] ? io.cvIn[patch::inVcwIn] * 0.2f : 0.0f;
    const float vcfIn = io.patched[patch::inVcfIn] ? io.cvIn[patch::inVcfIn] * 0.2f : 0.0f;
    const float foldCv = io.patched[patch::inVcwFold] ? io.cvIn[patch::inVcwFold] : 0.0f;
    const float cutoffCv = io.patched[patch::inCutoff] ? io.cvIn[patch::inCutoff] : 0.0f;
    const float blendCv = io.patched[patch::inBlend] ? io.cvIn[patch::inBlend] * 0.1f : 0.0f;
    const float vcwVca = io.patched[patch::inVcwVca] ? io.cvIn[patch::inVcwVca] * 0.2f : -1.0f;
    const float vcfVca = io.patched[patch::inVcfVca] ? io.cvIn[patch::inVcfVca] * 0.2f : -1.0f;
    const float um1 = io.patched[patch::inUMix1] ? io.cvIn[patch::inUMix1] * 0.2f : -1.0f;
    const float um2 = io.patched[patch::inUMix2] ? io.cvIn[patch::inUMix2] * 0.2f : 0.0f;

    // ---- sequencer -> destination voltages ---------------------------------
    const bool qtz1 = p.seq1Amt >= 0.999f;
    const bool qtz2 = p.seq2Amt >= 0.999f;

    const float seq1Pitch = qtz1 ? io.seq1CV : io.seq1CV * p.seq1Amt;
    const float seq2Pitch = qtz2 ? io.seq2CV : io.seq2CV * p.seq2Amt;

    const float vcoVolts = p.vcoFreq + seq1Pitch + eg1Level * p.vcoEg1Amt * 5.0f
                           + io.midiNoteVolts + io.cvIn[patch::inVcoPitch];
    const float modVolts = p.modVcoFreq + seq2Pitch + eg1Level * p.modVcoEg1Amt * 5.0f
                           + io.midiNoteVolts + io.cvIn[patch::inMVcoPitch];

    // ---- per-sample voice ---------------------------------------------------
    float* out = buffer.getWritePointer (0);

    for (int i = 0; i < n; ++i)
    {
        eg1Level = eg1.process (p.eg1Decay, dt);
        eg2Level = eg2.process (p.eg2Decay, dt);

        // oscillators -------------------------------------------------------
        const float vcoBase = 110.0f * std::pow (2.0f, vcoVolts);
        const float modHz = modVolts >= 0.0f ? 55.0f * std::pow (2.0f, modVolts)
                                             : 55.0f * std::pow (2.0f, modVolts * 2.2f);
        const float mod = modVco.process (modHz, (float) sr,
                                          io.cvIn[patch::inMVcoSync] > 2.5f);
        lastMod = mod;

        // thru-zero FM: instantaneous freq may pass through 0
        const float fmDepth = p.fmAmt * vcoBase * 1.5f;
        const float sine = vco.process (vcoBase + fmDepth * mod, (float) sr);

        const float nz = noise.process (p.noiseTone, (float) sr);
        lastNoise = nz;
        const float ring = sine * mod;

        // saturating mixer (ring excluded from overdrive) ---------------------
        float mix = saturateChannel (sine, p.vcoLvl)
                  + saturateChannel (mod, p.modVcoLvl)
                  + saturateChannel (nz, p.noiseLvl)
                  + ring * p.ringLvl;
        mix = std::tanh (mix * 1.1f);
        lastMix = mix;

        // path inputs (patch cable breaks the normal) -------------------------
        const float vcwSignal = io.patched[patch::inVcwIn] ? vcwIn : mix;
        const float vcfSignal = io.patched[patch::inVcfIn] ? vcfIn : mix;

        // control amounts -------------------------------------------------------
        float foldTarget = p.vcwFold
                         + (io.patched[patch::inVcwFold] ? foldCv * p.vcwEg1Amt
                                                         : eg1Level * p.vcwEg1Amt)
                         + io.seq1CV * p.vcwSeq1Amt * 0.2f;
        foldTarget = juce::jlimit (0.0f, 1.0f, foldTarget);

        const float cutoffCV = eg1Level * p.vcfEg1Amt * 5.0f
                             + cutoffCv
                             + io.seq2CV * p.vcfSeq2Amt * 0.2f;   // seq2 pre-quantized at QTZ
        const float fc = juce::jlimit (20.0f, 18000.0f,
                                       20.0f * std::pow (2.0f, p.vcfCutoffKnob * 9.8f + cutoffCV));
        const float res = juce::jlimit (0.0f, 0.95f, p.vcfRes);

        // ORDER routing ----------------------------------------------------------
        float vcwOut, vcfOut;
        if (p.order == 0)       // parallel
        {
            vcwOut = folder.process (vcwSignal, foldSm.next (foldTarget, dt), p.vcwBias);
            vcfOut = svf.process (vcfSignal, fc, res, p.vcfMode, (float) sr);
        }
        else if (p.order == 1)  // VCW -> VCF
        {
            vcwOut = folder.process (vcwSignal, foldSm.next (foldTarget, dt), p.vcwBias);
            vcfOut = svf.process (vcwOut, fc, res, p.vcfMode, (float) sr);
        }
        else                    // VCF -> VCW
        {
            vcfOut = svf.process (vcfSignal, fc, res, p.vcfMode, (float) sr);
            vcwOut = folder.process (vcfOut, foldSm.next (foldTarget, dt), p.vcwBias);
        }

        // path VCAs (EG2 normalled; patch CV overrides) ---------------------------
        const float g1 = vcwVca >= 0.0f ? juce::jlimit (0.0f, 1.0f, vcwVca)
                                        : eg2Level;
        const float g2 = vcfVca >= 0.0f ? juce::jlimit (0.0f, 1.0f, vcfVca)
                                        : eg2Level;
        vcwOut *= g1;
        vcfOut *= g2;

        // voltage-controlled BLEND -------------------------------------------------
        const float b = blendSm.next (
            juce::jlimit (0.0f, 1.0f, p.blendKnob * 0.5f + 0.5f + blendCv), dt);
        float sample = (1.0f - b) * vcwOut + b * vcfOut;

        // utility mixer tap (patch output; IN1 normalled to RING MOD) --------------
        lastUm = (um1 >= 0.0f ? um1 : ring * p.umix1Lvl) + um2;

        out[i] = sample * p.volume * 1.2f;
    }

    // fill remaining channels with the mono voice
    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, n);

    // ---- patch output nodes (volts) ------------------------------------------
    node[patch::outVCA]      = out[n - 1] * 5.0f;
    node[patch::outMVCO]     = lastMod * 5.0f;
    node[patch::outNoise]    = lastNoise * 5.0f;
    node[patch::outMixer]    = lastMix * 5.0f;
    node[patch::outEG1]      = eg1Level * 5.0f;
    node[patch::outEG2]      = eg2Level * 5.0f;
    node[patch::outUMix]     = lastUm * 5.0f;
    node[patch::outSeq1CV]   = io.seq1CV;
    node[patch::outSeq1Trig] = io.seq1Stepped ? 5.0f : 0.0f;
    node[patch::outSeq2CV]   = io.seq2CV;
    node[patch::outSeq2Trig] = io.seq2Stepped ? 5.0f : 0.0f;
    node[patch::outClock]    = running ? 5.0f : 0.0f;

    displayStep1 = seqs->a.currentStep();
    displayStep2 = seqs->b.currentStep();
}
} // namespace maze

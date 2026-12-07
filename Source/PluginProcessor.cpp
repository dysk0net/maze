#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace maze
{
static juce::String pid (const char* n) { return juce::String (n); }

juce::AudioProcessorValueTreeState::ParameterLayout MazeAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;

    auto f = [] (const char* id, const char* name, float min, float max, float def)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                            juce::NormalisableRange<float> (min, max), def);
    };
    auto bip = [&] (const char* id, const char* name, float def = 0.0f)
    {
        return f (id, name, -1.0f, 1.0f, def);
    };
    auto amt = [&] (const char* id, const char* name)
    {
        return f (id, name, 0.0f, 1.0f, 0.0f);
    };
    auto lvl = [&] (const char* id, const char* name, float def)
    {
        return f (id, name, 0.0f, 2.0f, def);   // unity at 12 o'clock, overdrive past
    };
    auto tgl = [] (juce::String id, juce::String name, bool def = false)
{
    return std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { id, 1 }, name, def);
};
    auto ch = [&] (const char* id, const char* name, juce::StringArray s, int def)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, s, def);
    };

    // oscillators
    v.push_back (f ("vcoFreq",      "VCO Frequency", -5.0f, 5.0f, 0.0f));
    v.push_back (f ("modVcoFreq",   "MOD VCO Frequency", -5.0f, 5.0f, -1.0f));
    v.push_back (amt ("fmAmt",      "MOD->VCO FM Amt"));
    v.push_back (bip ("vcoEg1Amt",  "VCO EG1 Amt"));
    v.push_back (bip ("modVcoEg1Amt", "MOD VCO EG1 Amt"));
    v.push_back (amt ("seq1Amt",    "VCO SEQ1 Amt"));
    v.push_back (amt ("seq2Amt",    "MOD VCO SEQ2 Amt"));

    // mixer
    v.push_back (lvl ("vcoLvl",   "VCO Lvl", 1.0f));
    v.push_back (lvl ("modVcoLvl", "MOD VCO Lvl", 0.0f));
    v.push_back (f ("ringLvl",   "Ring Mod Lvl", 0.0f, 1.0f, 0.0f));
    v.push_back (lvl ("noiseLvl", "Noise Lvl", 0.0f));
    v.push_back (amt ("noiseTone", "Noise Tone"));

    // wavefolder
    v.push_back (amt ("vcwFold",    "VCW Fold"));
    v.push_back (bip ("vcwBias",    "VCW Bias"));
    v.push_back (bip ("vcwEg1Amt",  "VCW EG1/CV Amt"));
    v.push_back (amt ("vcwSeq1Amt", "VCW SEQ1 Amt"));

    // filter
    v.push_back (amt ("vcfCutoff",   "VCF Cutoff"));
    v.push_back (amt ("vcfRes",      "VCF Resonance"));
    v.push_back (amt ("vcfMode",     "VCF Filter Mode"));
    v.push_back (bip ("vcfEg1Amt",   "VCF EG1/CV Amt"));
    v.push_back (amt ("vcfSeq2Amt",  "VCF SEQ2 Amt"));

    // blend / amps
    v.push_back (bip ("blend", "Blend"));
    v.push_back (ch ("order", "Order", { "Parallel", "VCW -> VCF", "VCF -> VCW" }, 0));
    v.push_back (f ("volume", "Volume", 0.0f, 1.25f, 0.8f));
    v.push_back (amt ("umix1Lvl", "U MIX 1 Lvl"));

    // envelopes
    v.push_back (amt ("eg1Decay", "EG1 Decay"));
    v.push_back (amt ("eg2Decay", "EG2 Decay"));

    // transport
    v.push_back (tgl ("runStop", "Run/Stop"));
    v.push_back (f ("tempo", "Tempo", 20.0f, 300.0f, 120.0f));

    // sequencer A
    v.push_back (f ("seq1Len", "SEQ1 Length", 1.0f, 8.0f, 8.0f));
    v.push_back (ch ("seq1Scale", "SEQ1 Scale", juce::StringArray (scaleNames, 16), 1));
    v.push_back (f ("seq1Range", "SEQ1 CV Range", 1.0f, 10.0f, 5.0f));
    v.push_back (amt ("seq1Prob", "SEQ1 Probability"));
    v.push_back (tgl ("freeze1", "SEQ1 Freeze"));
    // sequencer B
    v.push_back (f ("seq2Len", "SEQ2 Length", 1.0f, 8.0f, 8.0f));
    v.push_back (ch ("seq2Scale", "SEQ2 Scale", juce::StringArray (scaleNames, 16), 2));
    v.push_back (f ("seq2Range", "SEQ2 CV Range", 1.0f, 10.0f, 5.0f));
    v.push_back (amt ("seq2Prob", "SEQ2 Probability"));
    v.push_back (tgl ("freeze2", "SEQ2 Freeze"));
    v.push_back (tgl ("link16", "Link (16 steps)"));

    // bits (step on/off) -- default pattern: a few bits on
    for (int i = 0; i < 8; ++i)
        v.push_back (tgl (("seq1Bit" + juce::String (i)).toRawUTF8(), "SEQ1 Bit " + juce::String (i + 1),
                          i == 0 || i == 3 || i == 6));
    for (int i = 0; i < 8; ++i)
        v.push_back (tgl (("seq2Bit" + juce::String (i)).toRawUTF8(), "SEQ2 Bit " + juce::String (i + 1),
                          i == 1 || i == 4 || i == 7));

    // global
    v.push_back (ch ("syncMode", "Sync", { "Internal", "DAW", "MIDI Clock" }, 1));
    v.push_back (f ("midiChannel", "MIDI Channel", 0.0f, 16.0f, 0.0f));  // 0 = omni

    return { v.begin(), v.end() };
}

MazeAudioProcessor::MazeAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParameterLayout())
{
    engine.setPatchBay (&patchBay);
    engine.setSequencers (&seqs);
}

juce::AudioProcessorEditor* MazeAudioProcessor::createEditor()
{
    return new MazeAudioProcessorEditor (*this);
}

bool MazeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MazeAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
}

Params MazeAudioProcessor::pullParams()
{
    Params p;
    auto g = [&] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    p.vcoFreq = g ("vcoFreq");            p.modVcoFreq = g ("modVcoFreq");
    p.fmAmt = g ("fmAmt");
    p.vcoEg1Amt = g ("vcoEg1Amt");        p.modVcoEg1Amt = g ("modVcoEg1Amt");
    p.seq1Amt = g ("seq1Amt");            p.seq2Amt = g ("seq2Amt");
    p.vcoLvl = g ("vcoLvl");              p.modVcoLvl = g ("modVcoLvl");
    p.ringLvl = g ("ringLvl");            p.noiseLvl = g ("noiseLvl");
    p.noiseTone = g ("noiseTone");
    p.vcwFold = g ("vcwFold");            p.vcwBias = g ("vcwBias");
    p.vcwEg1Amt = g ("vcwEg1Amt");        p.vcwSeq1Amt = g ("vcwSeq1Amt");
    p.vcfCutoffKnob = g ("vcfCutoff");    p.vcfRes = g ("vcfRes");
    p.vcfMode = g ("vcfMode");            p.vcfEg1Amt = g ("vcfEg1Amt");
    p.vcfSeq2Amt = g ("vcfSeq2Amt");
    p.blendKnob = g ("blend");            p.order = (int) g ("order");
    p.volume = g ("volume");              p.umix1Lvl = g ("umix1Lvl");
    p.eg1Decay = g ("eg1Decay");          p.eg2Decay = g ("eg2Decay");
    p.runStop = g ("runStop") > 0.5f;     p.tempo = g ("tempo");
    p.seq1Len = juce::roundToInt (g ("seq1Len"));
    p.seq2Len = juce::roundToInt (g ("seq2Len"));
    p.seq1Scale = juce::roundToInt (g ("seq1Scale"));
    p.seq2Scale = juce::roundToInt (g ("seq2Scale"));
    p.seq1Range = juce::roundToInt (g ("seq1Range"));
    p.seq2Range = juce::roundToInt (g ("seq2Range"));
    p.seq1Prob = g ("seq1Prob");          p.seq2Prob = g ("seq2Prob");
    p.freeze1 = g ("freeze1") > 0.5f;     p.freeze2 = g ("freeze2") > 0.5f;
    p.link16 = g ("link16") > 0.5f;
    p.syncMode = juce::roundToInt (g ("syncMode"));
    p.midiChannel = juce::roundToInt (g ("midiChannel"));
    return p;
}

void MazeAudioProcessor::updateBitsFromParams()
{
    seqs.a.setFrozen (apvts.getRawParameterValue ("freeze1")->load() > 0.5f);
    seqs.b.setFrozen (apvts.getRawParameterValue ("freeze2")->load() > 0.5f);
    seqs.a.setProbability (apvts.getRawParameterValue ("seq1Prob")->load());
    seqs.b.setProbability (apvts.getRawParameterValue ("seq2Prob")->load());
    seqs.a.setLength (juce::roundToInt (apvts.getRawParameterValue ("seq1Len")->load()));
    seqs.b.setLength (juce::roundToInt (apvts.getRawParameterValue ("seq2Len")->load()));

    for (int i = 0; i < 8; ++i)
    {
        float b1 = apvts.getRawParameterValue (("seq1Bit" + juce::String (i)).toRawUTF8())->load();
        float b2 = apvts.getRawParameterValue (("seq2Bit" + juce::String (i)).toRawUTF8())->load();
        if (b1 != prevBit1[(size_t) i])
        {
            seqs.a.setBit (i, b1 > 0.5f, seqs.a.frozen);
            prevBit1[(size_t) i] = b1;
        }
        if (b2 != prevBit2[(size_t) i])
        {
            seqs.b.setBit (i, b2 > 0.5f, seqs.b.frozen);
            prevBit2[(size_t) i] = b2;
        }
    }
}

void MazeAudioProcessor::bitShift (int which)   { (which == 0 ? seqs.a : seqs.b).bitShift(); }
void MazeAudioProcessor::reRoll (int which)     { (which == 0 ? seqs.a : seqs.b).reRoll(); }

void MazeAudioProcessor::advanceSequencers (const Params& p, BlockIO& io, float dt)
{
    seqs.setLengths (p.seq1Len, p.seq2Len);
    const bool ext1 = patchBay.inputPatched (patch::inClock1);
    const bool ext2 = patchBay.inputPatched (patch::inClock2);

    const bool flipRise1 = prevFlip1 <= 2.5f && io.cvIn[patch::inBitFlip1] > 2.5f;
    const bool flipRise2 = prevFlip2 <= 2.5f && io.cvIn[patch::inBitFlip2] > 2.5f;
    prevFlip1 = io.cvIn[patch::inBitFlip1];
    prevFlip2 = io.cvIn[patch::inBitFlip2];

    if (p.runStop)
        seqs.advance (dt, p.tempo, ext1, io.cvIn[patch::inClock1], ext2, io.cvIn[patch::inClock2],
                      flipRise1, flipRise2, p.link16, io.seq1Stepped, io.seq2Stepped);
    else
    {
        seqs.reset();
        io.seq1Stepped = io.seq2Stepped = false;
        prevFlip1 = prevFlip2 = 0.0f;
    }

    const bool qtz1 = p.seq1Amt >= 0.999f, qtz2 = p.seq2Amt >= 0.999f;
    io.seq1CV = seqs.a.currentValue (qtz1, p.seq1Scale, p.seq1Range);
    io.seq2CV = seqs.b.currentValue (qtz2, p.seq2Scale, p.seq2Range);
}

void MazeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    Params p = pullParams();
    updateBitsFromParams();

    BlockIO io;
    const float dt = (float) (buffer.getNumSamples() / getSampleRate());

    // ---- MIDI ---------------------------------------------------------------
    io.midiGate = midiGate;
    io.midiGateRising = midiGate && ! prevMidiGate;
    prevMidiGate = midiGate;
    io.midiNoteVolts = midiNoteVolts;

    for (const auto& m : midi)
    {
        const auto msg = m.getMessage();
        if (p.midiChannel != 0 && msg.getChannel() != p.midiChannel)
            continue;

        if (msg.isNoteOn())  { midiNoteVolts = ((float) msg.getNoteNumber() - 45.0f) / 12.0f; midiGate = true; }
        if (msg.isNoteOff()) { midiGate = false; }
        if (msg.isMidiClock() && p.syncMode == 2)
        {
            // 24 ppqn -> beat phase
            midiClockPhase += 1.0 / 24.0;
            if (midiClockPhase >= 1.0) { midiClockPhase -= 1.0; seqs.a.stepOnce(); seqs.b.stepOnce(); }
        }
        if (msg.isMidiStart()) { seqs.reset(); midiClockPhase = 0.0; }
    }

    // ---- playhead / DAW sync ---------------------------------------------------
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (pos->getBpm().hasValue())     io.dawBpm = (float) *pos->getBpm();
            io.dawPlaying = pos->getIsPlaying();
        }
    }
    if (p.syncMode == 0) io.dawPlaying = false;                 // internal: ignore DAW
    if (p.syncMode == 1) p.tempo = io.dawBpm;                   // DAW: tempo from host

    // run edge detection
    io.runStarted = p.runStop && ! prevRunStop;
    prevRunStop = p.runStop;

    // ---- patch input node values --------------------------------------------
    // Normalled sources are provided by the engine; patched inputs pull from
    // output nodes (one block of latency, control rate).
    for (int i = 0; i < patch::numIns; ++i)
    {
        io.patched[i] = patchBay.inputPatched (i);
        io.cvIn[i] = 0.0f;
        if (! io.patched[i])
            continue;
        for (int o = 0; o < patch::numOuts; ++o)
            if (patchBay.isConnected (o, i))
                io.cvIn[i] += engine.node[o];   // sum stacked cables
    }

    // sequencer bits that need edge detection live here
    advanceSequencers (p, io, dt);

    // TRIGGER button from the editor
    io.manualTrigger = manualTriggerRequest.exchange (false);

    engine.render (buffer, p, io);
}

void MazeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    patchBay.saveTo (state);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void MazeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        patchBay.loadFrom (state);
        apvts.replaceState (state);
    }
}

} // namespace maze

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new maze::MazeAudioProcessor();
}

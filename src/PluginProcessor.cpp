// maze - JUCE plugin shell. (c) dyskonnekt.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

using namespace maze;

static juce::String formatParam (int id, float v)
{
    auto hz = [] (double f) { return f >= 1000.0 ? juce::String (f / 1000.0, 2) + " kHz" : juce::String (f, f < 10.0 ? 2 : 1) + " Hz"; };
    auto bipolar = [] (float x) { return (x >= 0.5f ? "+" : "") + juce::String (juce::roundToInt ((x - 0.5f) * 200.0f)) + "%"; };
    switch (id)
    {
        case P_VCO_FREQ:    return hz (20.0 * std::pow (250.0, v));
        case P_MVCO_FREQ:   return hz (0.1 * std::pow (13000.0, v));
        case P_VCF_CUTOFF:  return hz (20.0 * std::pow (1024.0, v));
        case P_TEMPO:       return juce::String (0.25 * std::pow (64.0, v), 2) + " steps/s";
        case P_EG1_DECAY:
        case P_EG2_DECAY:   return juce::String (0.01 * std::pow (600.0, v), 2) + " s";
        case P_VCO_EG1: case P_MVCO_EG1: case P_VCW_BIAS: case P_VCW_EG1: case P_VCF_EG1:
            return bipolar (v);
        case P_VCO_SEQ1: case P_MVCO_SEQ2:
            return v >= 0.96f ? juce::String ("QTZ") : juce::String (juce::roundToInt (v / 0.96f * 100.0f)) + "%";
        default:            return juce::String (juce::roundToInt (v * 100.0f)) + "%";
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout MazeProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < P_COUNT; ++i)
    {
        const auto& p = paramTable()[i];
        juce::ParameterID pid { p.id, 1 };
        if (i == P_ORDER)
        {
            layout.add (std::make_unique<juce::AudioParameterChoice> (
                pid, p.name, juce::StringArray { "PARALLEL", "VCW > VCF", "VCF > VCW" }, 0));
        }
        else
        {
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                pid, p.name, juce::NormalisableRange<float> (0.0f, 1.0f), p.def,
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([i] (float v, int) { return formatParam (i, v); })));
        }
    }
    return layout;
}

MazeProcessor::MazeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "maze", createLayout())
{
    for (int i = 0; i < P_COUNT; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue (paramTable()[i].id);
}

bool MazeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto o = l.getMainOutputChannelSet();
    return o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo();
}

void MazeProcessor::prepareToPlay (double sr, int)
{
    engine.prepare (sr);
    setLatencySamples (engine.latencySamples());
}

void MazeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();
    if (nch == 0 || n == 0) return;

    for (int i = 0; i < P_COUNT; ++i)
        engine.setParam (i, raw[(size_t) i]->load());

    int nev = 0;
    for (const auto meta : midi)
    {
        if (nev >= (int) midiScratch.size()) break;
        const auto* d = meta.data;
        const int sz = meta.numBytes;
        if (sz < 1 || d[0] == 0xF0) continue;   // ignore sysex
        midiScratch[(size_t) nev++] = { meta.samplePosition, d[0], sz > 1 ? d[1] : (uint8_t) 0, sz > 2 ? d[2] : (uint8_t) 0 };
    }

    float* out = buffer.getWritePointer (0);
    engine.process (out, n, midiScratch.data(), nev);
    for (int c = 1; c < nch; ++c)
        juce::FloatVectorOperations::copy (buffer.getWritePointer (c), out, n);
    midi.clear();
}

juce::AudioProcessorEditor* MazeProcessor::createEditor() { return new MazeEditor (*this); }

void MazeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml == nullptr) return;
    std::vector<uint8_t> blob;
    engine.saveState (blob);
    xml->setAttribute ("engine", juce::Base64::toBase64 (blob.data(), blob.size()));
    xml->setAttribute ("uiW", editorWidth);
    xml->setAttribute ("uiH", editorHeight);
    copyXmlToBinary (*xml, dest);
}

void MazeProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    editorWidth = juce::jlimit (640, 2560, xml->getIntAttribute ("uiW", 1280));
    editorHeight = juce::jlimit (300, 1200, xml->getIntAttribute ("uiH", 600));
    if (xml->hasAttribute ("engine"))
    {
        juce::MemoryOutputStream mo;
        if (juce::Base64::convertFromBase64 (mo, xml->getStringAttribute ("engine")))
            engine.loadState (static_cast<const uint8_t*> (mo.getData()), mo.getDataSize());
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MazeProcessor(); }

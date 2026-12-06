#pragma once
#include <JuceHeader.h>
#include "DSP/SynthEngine.h"
#include "PatchBay.h"
#include "Sequencer.h"

namespace maze
{
class MazeAudioProcessor : public juce::AudioProcessor
{
public:
    MazeAudioProcessor();
    ~MazeAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "maze"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // shared non-parameter state
    PatchBay patchBay;
    SequencerPair seqs;
    SynthEngine engine;

    // editor -> processor one-shot commands (consumed by processBlock)
    std::atomic<bool> manualTriggerRequest { false };
    void requestTrigger() { manualTriggerRequest = true; }
    void bitShift (int which);
    void reRoll (int which);

    float patchNodeValue (int outId) const { return engine.node[outId]; }
    void persistPatch() { patchBay.writeTo (apvts.state); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    Params pullParams();
    void updateBitsFromParams();
    void advanceSequencers (const Params& p, BlockIO& io, float dt);

    std::array<float, 8> prevBit1 {}, prevBit2 {};
    float prevFlip1 = 0.0f, prevFlip2 = 0.0f;

    // MIDI state
    float midiNoteVolts = 0.0f;
    bool  midiGate = false, prevMidiGate = false;
    bool  midiClockPrev = false;
    double midiClockPhase = 0.0;

    bool prevRunStop = false;
    juce::Random rng { juce::Random::getSystemRandom().nextInt64() };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MazeAudioProcessor)
};
} // namespace maze

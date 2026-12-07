// maze - JUCE plugin shell. (c) dyskonnekt.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/MazeEngine.h"
#include <array>

class MazeProcessor : public juce::AudioProcessor
{
public:
    MazeProcessor();
    ~MazeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "maze"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "maze"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    maze::MazeEngine engine;
    int editorWidth = 1280, editorHeight = 600;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::array<std::atomic<float>*, maze::P_COUNT> raw {};
    std::array<maze::MidiEv, 2048> midiScratch {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MazeProcessor)
};

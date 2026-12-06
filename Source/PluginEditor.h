#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "UI/MazeLookAndFeel.h"
#include "UI/PatchPanel.h"

namespace maze
{
using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& st, const juce::String& paramID,
          const juce::String& text, float def);
    void resized() override;
private:
    juce::Slider slider;
    juce::Label  label;
    std::unique_ptr<SliderAttachment> att;
};

class MazeAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    MazeAudioProcessorEditor (MazeAudioProcessor&);
    ~MazeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint(); }
    Knob& addKnob (const char* id, const juce::String& label, float def, juce::Rectangle<int> r);
    void drawSection (juce::Graphics&, juce::Rectangle<int>, const juce::String& title);

    MazeAudioProcessor& proc;
    MazeLookAndFeel laf;
    PatchPanel patchPanel;
    std::vector<std::unique_ptr<Knob>> knobs;

    juce::ToggleButton runStop { "RUN/STOP" }, freeze1 { "FREEZE" }, freeze2 { "FREEZE" },
                       link { "LINK 16" };
    std::unique_ptr<ButtonAttachment> runAtt, frz1Att, frz2Att, linkAtt;
    std::array<juce::ToggleButton, 8> bit1, bit2;
    std::array<std::unique_ptr<ButtonAttachment>, 16> bitAtts;

    juce::TextButton trigger { "TRIGGER" }, shift1 { "BIT SHIFT" }, roll1 { "REROLL" },
                     shift2 { "BIT SHIFT" }, roll2 { "REROLL" }, initPatch { "INIT PATCH" };

    juce::ComboBox orderBox, syncBox, scale1Box, scale2Box, midiBox;
    std::unique_ptr<ComboAttachment> orderAtt, syncAtt, scale1Att, scale2Att, midiAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MazeAudioProcessorEditor)
};
} // namespace maze

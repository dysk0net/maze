// maze - editor. (c) dyskonnekt.
#pragma once
#include "PluginProcessor.h"
#include "ui/Look.h"

class MazeEditor : public juce::AudioProcessorEditor
{
public:
    explicit MazeEditor (MazeProcessor&);
    ~MazeEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override { }

private:
    class Content;
    MazeProcessor& proc;
    mazeui::MazeLook look;
    std::unique_ptr<Content> content;
    juce::TooltipWindow tooltip { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MazeEditor)
};

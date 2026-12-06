#include "PluginEditor.h"

namespace maze
{
Knob::Knob (juce::AudioProcessorValueTreeState& st, const juce::String& paramID,
            const juce::String& text, float def)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.setDoubleClickReturnValue (true, def);
    addAndMakeVisible (slider);
    att = std::make_unique<SliderAttachment> (st, paramID, slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::Font().withHeight (12.0f));
    label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.8f));
    addAndMakeVisible (label);
}

void Knob::resized()
{
    label.setBounds (0, 0, getWidth(), 15);
    slider.setBounds (0, 14, getWidth(), getHeight() - 14);
}

MazeAudioProcessorEditor::MazeAudioProcessorEditor (MazeAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), patchPanel (proc)
{
    setLookAndFeel (&laf);
    setSize (1280, 860);

    auto& st = proc.apvts;
    auto K = [&] (const char* id, const juce::String& t, float d, juce::Rectangle<int> r)
             -> Knob& { return addKnob (id, t, d, r); };

    // sources
    K ("vcoFreq", "VCO FREQ", 0, { 20, 100, 74, 88 });
    K ("vcoEg1Amt", "EG1 AMT", 0, { 20, 200, 74, 88 });
    K ("seq1Amt", "SEQ1 AMT", 0, { 20, 300, 74, 88 });
    K ("modVcoFreq", "MOD FREQ", -1, { 110, 100, 74, 88 });
    K ("modVcoEg1Amt", "EG1 AMT", 0, { 110, 200, 74, 88 });
    K ("seq2Amt", "SEQ2 AMT", 0, { 110, 300, 74, 88 });
    K ("fmAmt", "FM AMT", 0, { 200, 100, 74, 88 });

    // mixer
    K ("vcoLvl", "VCO", 1, { 300, 100, 74, 88 });
    K ("modVcoLvl", "MOD", 0, { 300, 200, 74, 88 });
    K ("ringLvl", "RING", 0, { 300, 300, 74, 88 });
    K ("noiseLvl", "NOISE", 0, { 300, 400, 74, 88 });
    K ("noiseTone", "TONE", 0.5f, { 300, 500, 74, 88 });

    // wavefolder
    K ("vcwFold", "FOLD", 0, { 400, 100, 74, 88 });
    K ("vcwBias", "BIAS", 0, { 400, 200, 74, 88 });
    K ("vcwEg1Amt", "EG1/CV", 0, { 400, 300, 74, 88 });
    K ("vcwSeq1Amt", "SEQ1", 0, { 400, 400, 74, 88 });

    // filter
    K ("vcfCutoff", "CUTOFF", 0.5f, { 500, 100, 74, 88 });
    K ("vcfRes", "RES", 0.2f, { 500, 200, 74, 88 });
    K ("vcfMode", "LP <> BP", 0, { 500, 300, 74, 88 });
    K ("vcfEg1Amt", "EG1/CV", 0, { 500, 400, 74, 88 });
    K ("vcfSeq2Amt", "SEQ2", 0, { 500, 500, 74, 88 });

    // blend / amps / envelopes
    K ("blend", "BLEND", 0, { 600, 100, 74, 88 });
    K ("volume", "VOLUME", 0.8f, { 600, 200, 74, 88 });
    K ("umix1Lvl", "U MIX 1", 0.8f, { 600, 300, 74, 88 });
    K ("eg1Decay", "EG1 DECAY", 0.3f, { 600, 400, 74, 88 });
    K ("eg2Decay", "EG2 DECAY", 0.4f, { 600, 500, 74, 88 });

    // transport + sequencer knobs
    K ("tempo", "TEMPO", 120, { 20, 690, 74, 88 });
    K ("seq1Len", "LEN", 8, { 300, 690, 64, 84 });
    K ("seq1Range", "RANGE", 5, { 372, 690, 64, 84 });
    K ("seq1Prob", "PROB", 0, { 444, 690, 64, 84 });
    K ("seq2Len", "LEN", 8, { 700, 690, 64, 84 });
    K ("seq2Range", "RANGE", 5, { 772, 690, 64, 84 });
    K ("seq2Prob", "PROB", 0, { 844, 690, 64, 84 });

    addAndMakeVisible (runStop);
    runAtt = std::make_unique<ButtonAttachment> (st, "runStop", runStop);
    runStop.setBounds (20, 640, 100, 28);

    addAndMakeVisible (trigger);
    trigger.setBounds (130, 640, 100, 28);
    trigger.onClick = [this] { proc.requestTrigger(); };

    addAndMakeVisible (freeze1);
    frz1Att = std::make_unique<ButtonAttachment> (st, "freeze1", freeze1);
    freeze1.setBounds (300, 640, 80, 24);
    addAndMakeVisible (freeze2);
    frz2Att = std::make_unique<ButtonAttachment> (st, "freeze2", freeze2);
    freeze2.setBounds (700, 640, 80, 24);
    addAndMakeVisible (link);
    linkAtt = std::make_unique<ButtonAttachment> (st, "link16", link);
    link.setBounds (390, 640, 90, 24);

    auto wire = [&] (juce::TextButton& b, juce::Rectangle<int> r, std::function<void()> fn)
    { addAndMakeVisible (b); b.setBounds (r); b.onClick = std::move (fn); };
    wire (shift1, { 488, 640, 84, 24 }, [this] { proc.bitShift (0); });
    wire (roll1,  { 578, 640, 84, 24 }, [this] { proc.reRoll (0); });
    wire (shift2, { 888, 640, 84, 24 }, [this] { proc.bitShift (1); });
    wire (roll2,  { 978, 640, 84, 24 }, [this] { proc.reRoll (1); });
    wire (initPatch, { 1064, 640, 100, 24 }, [this]
          { proc.patchBay.clear(); proc.persistPatch(); patchPanel.repaint(); });

    for (int i = 0; i < 8; ++i)
    {
        addAndMakeVisible (bit1[(size_t) i]);
        bit1[(size_t) i].setButtonText (juce::String (i + 1));
        bit1[(size_t) i].setBounds (300 + i * 33, 800, 30, 26);
        bitAtts[(size_t) i] = std::make_unique<ButtonAttachment> (
            st, "seq1Bit" + juce::String (i), bit1[(size_t) i]);

        addAndMakeVisible (bit2[(size_t) i]);
        bit2[(size_t) i].setButtonText (juce::String (i + 1));
        bit2[(size_t) i].setBounds (700 + i * 33, 800, 30, 26);
        bitAtts[(size_t) (i + 8)] = std::make_unique<ButtonAttachment> (
            st, "seq2Bit" + juce::String (i), bit2[(size_t) i]);
    }

    orderBox.addItemList ({ "Parallel", "VCW -> VCF", "VCF -> VCW" }, 1);
    addAndMakeVisible (orderBox);
    orderBox.setBounds (694, 200, 96, 22);
    orderAtt = std::make_unique<ComboAttachment> (st, "order", orderBox);

    syncBox.addItemList ({ "Internal", "DAW", "MIDI Clock" }, 1);
    addAndMakeVisible (syncBox);
    syncBox.setBounds (20, 800, 90, 22);
    syncAtt = std::make_unique<ComboAttachment> (st, "syncMode", syncBox);

    scale1Box.addItemList (juce::StringArray (scaleNames, 16), 1);
    addAndMakeVisible (scale1Box);
    scale1Box.setBounds (520, 730, 110, 22);
    scale1Att = std::make_unique<ComboAttachment> (st, "seq1Scale", scale1Box);

    scale2Box.addItemList (juce::StringArray (scaleNames, 16), 1);
    addAndMakeVisible (scale2Box);
    scale2Box.setBounds (920, 730, 110, 22);
    scale2Att = std::make_unique<ComboAttachment> (st, "seq2Scale", scale2Box);

    midiBox.addItem ("OMNI", 1);
    for (int ch = 1; ch <= 16; ++ch) midiBox.addItem (juce::String (ch), ch + 1);
    addAndMakeVisible (midiBox);
    midiBox.setBounds (120, 800, 90, 22);
    midiAtt = std::make_unique<ComboAttachment> (st, "midiChannel", midiBox);

    addAndMakeVisible (patchPanel);
    patchPanel.setBounds (960, 60, 300, 560);

    startTimerHz (15);
}

MazeAudioProcessorEditor::~MazeAudioProcessorEditor() { setLookAndFeel (nullptr); }

Knob& MazeAudioProcessorEditor::addKnob (const char* id, const juce::String& label,
                                         float def, juce::Rectangle<int> r)
{
    knobs.push_back (std::make_unique<Knob> (proc.apvts, id, label, def));
    addAndMakeVisible (*knobs.back());
    knobs.back()->setBounds (r);
    return *knobs.back();
}

void MazeAudioProcessorEditor::drawSection (juce::Graphics& g, juce::Rectangle<int> r,
                                            const juce::String& title)
{
    g.setColour (MazeLookAndFeel::panelC());
    g.fillRoundedRectangle (r.toFloat(), 6.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r.toFloat(), 6.0f, 1.0f);
    g.setColour (MazeLookAndFeel::accent().withAlpha (0.9f));
    g.setFont (13.0f);
    g.drawText (title.toUpperCase(), r.reduced (8, 5), juce::Justification::topLeft);
}

void MazeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff12151a));

    // header
    g.setColour (MazeLookAndFeel::accent());
    g.setFont (36.0f);
    g.drawText ("MAZE", 20, 8, 200, 44, juce::Justification::left);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.setFont (13.0f);
    g.drawText ("dysk0net  |  parallel generative synthesizer", 220, 22, 400, 20,
                juce::Justification::left);

    // procedural motif: nested rounded rectangles with a gap, original artwork
    {
        auto c = juce::Point<float> (620.0f, 30.0f);
        for (int i = 5; i >= 1; --i)
        {
            const float s = (float) i * 8.0f;
            g.setColour (MazeLookAndFeel::accent().withAlpha (0.10f + 0.03f * (float) (5 - i)));
            g.drawRoundedRectangle (c.x - s * 2.2f, c.y - s * 0.5f, s * 4.4f, s, 4.0f, 1.0f);
        }
        g.setColour (MazeLookAndFeel::accent2().withAlpha (0.8f));
        g.fillEllipse (c.x - 3.0f, c.y - 3.0f, 6.0f, 6.0f);
    }

    drawSection (g, { 12, 60, 272, 548 }, "Sources");
    drawSection (g, { 292, 60, 92, 548 }, "Mixer");
    drawSection (g, { 392, 60, 92, 548 }, "Wavefolder");
    drawSection (g, { 492, 60, 92, 548 }, "Filter");
    drawSection (g, { 592, 60, 200, 548 }, "Blend / Amps / EG");
    drawSection (g, { 12, 616, 920, 236 }, "Transport + Sequencers");

    // sequencer step LEDs: amber = active bit, teal = currently playing step
    for (int row = 0; row < 2; ++row)
    {
        const int x0 = row == 0 ? 300 : 700;
        const int step = row == 0 ? proc.engine.displayStep1.load()
                                  : proc.engine.displayStep2.load();
        const bool running = proc.engine.displayRunning.load();
        for (int i = 0; i < 8; ++i)
        {
            const bool on = proc.apvts.getRawParameterValue (
                "seq" + juce::String (row + 1) + "Bit" + juce::String (i))->load() > 0.5f;
            const auto c = juce::Point<float> ((float) (x0 + i * 33 + 15), 792.0f);
            const juce::Colour col = running && i == step ? MazeLookAndFeel::accent()
                                     : (on ? MazeLookAndFeel::accent2().withAlpha (0.7f)
                                           : juce::Colours::white.withAlpha (0.15f));
            g.setColour (col);
            g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
        }
    }
}

void MazeAudioProcessorEditor::resized() {}
} // namespace maze

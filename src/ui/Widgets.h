// maze - panel widgets. (c) dyskonnekt.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Look.h"
#include "../dsp/MazeEngine.h"

namespace mazeui
{
// ---- rotary knob bound to an APVTS parameter --------------------------------------
class KnobWidget : public juce::Component
{
public:
    enum Kind { Normal = 0, Bipolar = 1, Qtz = 2 };

    KnobWidget (juce::AudioProcessorValueTreeState& apvts, int pid, const juce::String& lbl,
                Kind k, juce::Colour accent)
        : label (lbl), kind (k)
    {
        auto* p = apvts.getParameter (maze::paramTable()[pid].id);
        jassert (p != nullptr);
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                    juce::MathConstants<float>::pi * 2.75f, true);
        slider.setMouseDragSensitivity (170);
        slider.getProperties().set ("accent", (int) accent.getARGB());
        slider.getProperties().set ("kind", (int) k);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        attach = std::make_unique<juce::SliderParameterAttachment> (*p, slider, nullptr);
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        addAndMakeVisible (slider);
        setTooltip (p->getName (64));
    }

    void setTooltip (const juce::String& t) { slider.setTooltip (t); }

    void resized() override
    {
        const int s = juce::jmin (getWidth() - 8, getHeight() - 14);
        slider.setBounds ((getWidth() - s) / 2, 0, s, s);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (pal::silk);
        g.setFont (font (10.5f, true));
        g.drawFittedText (label, 0, getHeight() - 14, getWidth(), 14, juce::Justification::centred, 1, 0.8f);
        if (kind == Qtz)
        {
            g.setColour (pal::silkDim);
            g.setFont (font (8.5f, true));
            g.drawText ("QTZ", getWidth() / 2 + 14, getHeight() - 29, 28, 10, juce::Justification::centredLeft);
        }
    }

private:
    juce::Slider slider;
    juce::String label;
    Kind kind;
    std::unique_ptr<juce::SliderParameterAttachment> attach;
};

// ---- momentary key (shift/right-click latches it, so combos are playable with a mouse) ----
class PadButton : public juce::Component
{
public:
    PadButton (maze::MazeEngine& e, int id, const juce::String& text, juce::Colour accent)
        : eng (e), btn (id), label (text), col (accent)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void mouseDown (const juce::MouseEvent& ev) override
    {
        if (ev.mods.isRightButtonDown() || ev.mods.isShiftDown())
        {
            latched = ! latched;
            eng.pushButton (btn, latched);
            return;
        }
        if (latched) { latched = false; eng.pushButton (btn, false); return; }
        pressedByMouse = true;
        eng.pushButton (btn, true);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (pressedByMouse) { pressedByMouse = false; eng.pushButton (btn, false); }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const bool down = eng.buttonHeld (btn) || pressedByMouse || latched;
        bool lit = down;
        if (btn == maze::B_RUNSTOP) lit = lit || eng.isRunning();
        if (btn == maze::B_CHAIN)   lit = lit || eng.isChained();

        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (r.translated (0, 2.0f), 6.0f);
        auto top = down ? juce::Colour (0xff222a36) : juce::Colour (0xff343e4d);
        g.setGradientFill (juce::ColourGradient (top.brighter (0.12f), r.getX(), r.getY(),
                                                  top.darker (0.35f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r.withTrimmedBottom (down ? 0.0f : 1.5f), 6.0f);
        g.setColour (latched ? col : juce::Colour (0xff0b0e12));
        g.drawRoundedRectangle (r.withTrimmedBottom (down ? 0.0f : 1.5f), 6.0f, latched ? 1.8f : 1.0f);

        // indicator lamp
        auto lamp = juce::Rectangle<float> (r.getCentreX() - 9.0f, r.getY() + 6.0f, 18.0f, 4.0f);
        g.setColour (lit ? col : col.withMultipliedBrightness (0.25f).withAlpha (0.55f));
        g.fillRoundedRectangle (lamp, 2.0f);
        if (lit)
        {
            g.setColour (col.withAlpha (0.25f));
            g.fillRoundedRectangle (lamp.expanded (3.0f, 2.0f), 4.0f);
        }

        g.setColour (pal::silk);
        g.setFont (font (10.5f, true));
        g.drawFittedText (label, getLocalBounds().withTrimmedTop (12).reduced (3, 0),
                          juce::Justification::centred, 2, 0.85f);
    }

private:
    maze::MazeEngine& eng;
    int btn;
    juce::String label;
    juce::Colour col;
    bool latched = false, pressedByMouse = false;
};

// ---- eight sequencer bit LEDs ----------------------------------------------------------
class LedRow : public juce::Component
{
public:
    LedRow (maze::MazeEngine& e, int rowIndex) : eng (e), row (rowIndex) {}

    void paint (juce::Graphics& g) override
    {
        uint8_t l[16];
        eng.readLeds (l);
        const bool blink = (juce::Time::getMillisecondCounter() / 160) % 2 == 0;
        const float w = (float) getWidth() / 8.0f;
        for (int i = 0; i < 8; ++i)
        {
            const uint8_t code = l[row * 8 + i];
            const bool wr = (code & maze::LED_WRITE_FLAG) != 0;
            juce::Colour c;
            switch (code & 0x0F)
            {
                case maze::LED_RED:    c = juce::Colour (0xffff3b30); break;
                case maze::LED_GREEN:  c = juce::Colour (0xff35e06b); break;
                case maze::LED_ORANGE: c = juce::Colour (0xffffa021); break;
                case maze::LED_YELLOW: c = juce::Colour (0xffffe14d); break;
                default:               c = juce::Colour (0xff2a2f38); break;
            }
            auto cell = juce::Rectangle<float> ((float) i * w, 0.0f, w, (float) getHeight() - 12.0f).reduced (4.0f, 2.0f);
            auto d = juce::Rectangle<float> (16.0f, 16.0f).withCentre (cell.getCentre());
            const bool lit = (code & 0x0F) != 0;
            if (lit)
            {
                g.setColour (c.withAlpha (0.22f));
                g.fillEllipse (d.expanded (5.0f));
            }
            g.setColour (c);
            g.fillEllipse (d);
            g.setColour (juce::Colours::white.withAlpha (lit ? 0.35f : 0.06f));
            g.fillEllipse (d.reduced (4.5f).translated (-1.5f, -1.5f));
            if (wr && blink)
            {
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.drawEllipse (d.expanded (3.0f), 1.6f);
            }
            g.setColour (pal::silkDim);
            g.setFont (font (9.0f));
            g.drawText (juce::String (i + 1), (int) (i * w), getHeight() - 12, (int) w, 12, juce::Justification::centred);
        }
    }

private:
    maze::MazeEngine& eng;
    int row;
};

// ---- 3 position selector (ORDER) bound to a choice parameter ---------------------------
class OrderSwitch : public juce::Component
{
public:
    OrderSwitch (juce::AudioProcessorValueTreeState& apvts, juce::Colour accent)
        : col (accent)
    {
        param = apvts.getParameter (maze::paramTable()[maze::P_ORDER].id);
        attach = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
        {
            index = juce::jlimit (0, 2, juce::roundToInt (v));
            repaint();
        }, nullptr);
        attach->sendInitialUpdate();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = juce::jlimit (0, 2, (int) ((float) e.x / ((float) getWidth() / 3.0f)));
        attach->beginGesture();
        attach->setValueAsPartOfGesture ((float) i);
        attach->endGesture();
    }

    void paint (juce::Graphics& g) override
    {
        static const char* names[3] = { "PARALLEL", "VCW>VCF", "VCF>VCW" };
        auto r = getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (14.0f);
        g.setColour (juce::Colour (0xff0c0f14));
        g.fillRoundedRectangle (r, 6.0f);
        const float w = r.getWidth() / 3.0f;
        auto seg = juce::Rectangle<float> (r.getX() + w * (float) index, r.getY(), w, r.getHeight()).reduced (2.0f);
        g.setGradientFill (juce::ColourGradient (col.withMultipliedBrightness (0.8f), seg.getX(), seg.getY(),
                                                  col.withMultipliedBrightness (0.4f), seg.getX(), seg.getBottom(), false));
        g.fillRoundedRectangle (seg, 5.0f);
        g.setFont (font (8.6f, true));
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (i == index ? juce::Colours::black : pal::silk);
            g.drawFittedText (names[i], juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).toNearestInt(),
                              juce::Justification::centred, 1, 0.8f);
        }
        g.setColour (pal::silk);
        g.setFont (font (10.5f, true));
        g.drawText ("ORDER", 0, getHeight() - 14, getWidth(), 14, juce::Justification::centred);
    }

private:
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attach;
    juce::Colour col;
    int index = 0;
};
} // namespace mazeui

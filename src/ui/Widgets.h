// maze - panel widgets. (c) dyskonnekt.
// Labels are printed on the faceplate by the editor, widgets only draw the control itself.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Look.h"
#include "../dsp/MazeEngine.h"

namespace mazeui
{
// ---- rotary knob bound to an APVTS parameter ------------------------------------------
class KnobWidget : public juce::Component
{
public:
    enum Kind { Normal = 0, Bipolar = 1, Qtz = 2 };

    KnobWidget (juce::AudioProcessorValueTreeState& apvts, int pid, Kind k, juce::Colour accent)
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
        slider.setTooltip (p->getName (64));
        addAndMakeVisible (slider);
    }

    void resized() override { slider.setBounds (getLocalBounds()); }

private:
    juce::Slider slider;
    std::unique_ptr<juce::SliderParameterAttachment> attach;
};

// ---- round momentary key (shift/right-click latches it, so combos are playable with a mouse)
class RoundKey : public juce::Component
{
public:
    RoundKey (maze::MazeEngine& e, int id, juce::Colour accent) : eng (e), btn (id), col (accent)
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

    bool hitTest (int x, int y) override
    {
        auto c = getLocalBounds().toFloat().getCentre();
        return c.getDistanceFrom ({ (float) x, (float) y }) <= (float) getWidth() * 0.5f;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const bool down = eng.buttonHeld (btn) || pressedByMouse || latched;
        bool lit = down;
        if (btn == maze::B_RUNSTOP) lit = lit || eng.isRunning();
        if (btn == maze::B_CHAIN)   lit = lit || eng.isChained();

        if (lit)
        {
            g.setColour (col.withAlpha (0.22f));
            g.fillEllipse (r.expanded (3.0f));
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (r.translated (0, down ? 1.0f : 2.0f));
        auto top = down ? juce::Colour (0xff222a36) : juce::Colour (0xff3a4556);
        g.setGradientFill (juce::ColourGradient (top.brighter (0.15f), r.getX(), r.getY(),
                                                  top.darker (0.4f), r.getX(), r.getBottom(), false));
        auto cap = down ? r.reduced (1.0f) : r.withTrimmedBottom (1.5f);
        g.fillEllipse (cap);
        g.setColour (lit ? col : juce::Colour (0xff0b0e12));
        g.drawEllipse (cap, lit ? 2.2f : 1.2f);
        const float d = r.getWidth() * 0.34f;
        g.setColour (lit ? col : col.withMultipliedBrightness (0.3f).withAlpha (0.6f));
        g.fillEllipse (cap.getCentreX() - d * 0.5f, cap.getCentreY() - d * 0.5f, d, d);
        if (latched)
        {
            g.setColour (pal::silk);
            g.drawEllipse (cap.reduced (4.0f), 1.0f);
        }
    }

private:
    maze::MazeEngine& eng;
    int btn;
    juce::Colour col;
    bool latched = false, pressedByMouse = false;
};

// ---- the eight bit LEDs of one sequencer, inside a pill-shaped window --------------------
class LedPill : public juce::Component
{
public:
    LedPill (maze::MazeEngine& e, int rowIndex) : eng (e), row (rowIndex) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0xff0a0d12));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (pal::panelEdge.brighter (0.25f));
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.4f);

        uint8_t l[16];
        eng.readLeds (l);
        const bool blink = (juce::Time::getMillisecondCounter() / 160) % 2 == 0;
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
            const bool lit = (code & 0x0F) != 0;
            const float cx = 15.0f + 25.0f * (float) i, cy = (float) getHeight() * 0.5f;
            if (lit)
            {
                g.setColour (c.withAlpha (0.22f));
                g.fillEllipse (cx - 11, cy - 11, 22, 22);
            }
            g.setColour (c);
            g.fillEllipse (cx - 7, cy - 7, 14, 14);
            g.setColour (juce::Colours::white.withAlpha (lit ? 0.35f : 0.06f));
            g.fillEllipse (cx - 3.5f, cy - 4.5f, 6, 6);
            if (wr && blink)
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.drawEllipse (cx - 9.5f, cy - 9.5f, 19, 19, 1.5f);
            }
        }
    }

    bool hitTest (int, int) override { return false; }

private:
    maze::MazeEngine& eng;
    int row;
};

// ---- ORDER: three position lever (up VCW>VCF, right PARALLEL, down VCF>VCW) -----------------
class OrderSwitch : public juce::Component
{
public:
    OrderSwitch (juce::AudioProcessorValueTreeState& apvts, juce::Colour accent) : col (accent)
    {
        param = apvts.getParameter (maze::paramTable()[maze::P_ORDER].id);
        attach = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
        {
            index = juce::jlimit (0, 2, juce::roundToInt (v));
            repaint();
        }, nullptr);
        attach->sendInitialUpdate();
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const float dy = e.position.y - (float) getHeight() * 0.5f;
        const int target = dy < -7.0f ? 1 : (dy > 7.0f ? 2 : 0);   // 1 = VCW>VCF (up), 2 = VCF>VCW (down)
        attach->beginGesture();
        attach->setValueAsPartOfGesture ((float) target);
        attach->endGesture();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        const auto c = r.getCentre();
        g.setColour (juce::Colour (0xff0c0f14));
        g.fillEllipse (r);
        g.setColour (juce::Colour (0xff3a4250));
        g.drawEllipse (r, 1.4f);
        // lever
        const float len = r.getWidth() * 0.42f;
        juce::Point<float> tip = index == 1 ? juce::Point<float> (c.x, c.y - len)
                               : index == 2 ? juce::Point<float> (c.x, c.y + len)
                                            : juce::Point<float> (c.x + len, c.y);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawLine ({ c.translated (0, 1.5f), tip.translated (0, 1.5f) }, 7.0f);
        g.setColour (col);
        g.drawLine ({ c, tip }, 6.0f);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillEllipse (tip.x - 3, tip.y - 3, 6, 6);
        g.setColour (juce::Colour (0xff1a2029));
        g.fillEllipse (c.x - 4, c.y - 4, 8, 8);
    }

private:
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attach;
    juce::Colour col;
    int index = 0;
};
} // namespace mazeui

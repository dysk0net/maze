#pragma once
#include <JuceHeader.h>

namespace maze
{
class MazeLookAndFeel : public juce::LookAndFeel_V4
{
public:
    static juce::Colour accent()  { return juce::Colour (0xff35e0c0); }
    static juce::Colour accent2() { return juce::Colour (0xffffb14d); }
    static juce::Colour panelC()  { return juce::Colour (0xff1e2229); }

    MazeLookAndFeel()
    {
        setColour (juce::ComboBox::backgroundColourId, panelC().brighter (0.1f));
        setColour (juce::ComboBox::textColourId, juce::Colours::white);
        setColour (juce::ComboBox::outlineColourId, juce::Colours::white.withAlpha (0.2f));
        setColour (juce::PopupMenu::backgroundColourId, panelC().brighter (0.05f));
        setColour (juce::PopupMenu::textColourId, juce::Colours::white);
        setColour (juce::TextButton::buttonColourId, panelC().brighter (0.15f));
        setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.8f));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (5.0f);
        const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.48f;
        const auto c = bounds.getCentre();
        const float a  = start + pos * (end - start);          // rotary angle (0 = up, clockwise)
        const float a0 = start - juce::MathConstants<float>::halfPi;   // arc angles (3 o'clock origin)
        const float a1 = end   - juce::MathConstants<float>::halfPi;
        const float av = a     - juce::MathConstants<float>::halfPi;

        juce::Path track;
        track.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.strokePath (track, juce::PathStrokeType (3.0f));

        juce::Path filled;
        filled.addCentredArc (c.x, c.y, r, r, 0.0f, a0, av, true);
        g.setColour (accent2());
        g.strokePath (filled, juce::PathStrokeType (3.0f));

        if (s.getMinimum() < 0.0f && s.getMaximum() > 0.0f)   // center detent
        {
            const float mid = a0 + 0.5f * (a1 - a0);
            juce::Path tick;
            tick.addCentredArc (c.x, c.y, r + 4.0f, r + 4.0f, 0.0f, mid - 0.02f, mid + 0.02f, true);
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.strokePath (tick, juce::PathStrokeType (1.5f));
        }

        const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
        g.setColour (juce::Colours::white);
        g.drawLine (juce::Line<float> (c, c + dir * (r - 5.0f)), 2.5f);

        g.setColour (panelC().brighter (0.35f));
        g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (b.getToggleState() ? accent().withAlpha (0.22f) : panelC().brighter (0.12f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (b.getToggleState() ? accent() : juce::Colours::white.withAlpha (0.22f));
        g.drawRoundedRectangle (r, 4.0f, 1.2f);

        auto led = r.removeFromLeft (r.getHeight()).reduced (5.0f);
        if (b.getToggleState())
        {
            g.setColour (accent().withAlpha (0.35f));
            g.fillEllipse (led.expanded (3.0f));
        }
        g.setColour (b.getToggleState() ? accent() : juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (led);

        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.setFont (12.0f);
        g.drawText (b.getButtonText(), r.reduced (4.0f, 0.0f), juce::Justification::centredLeft);
    }
};
} // namespace maze

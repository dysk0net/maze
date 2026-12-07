// maze - faceplate palette + custom controls look. (c) dyskonnekt.
// Deliberately NOT a copy of any commercial panel: own colours, own knob, own keys.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace mazeui
{
namespace pal
{
    const juce::Colour plate     { 0xff10141a };
    const juce::Colour plateHi   { 0xff161c24 };
    const juce::Colour panel     { 0xff181e27 };
    const juce::Colour panelEdge { 0xff2a3341 };
    const juce::Colour silk      { 0xffd9d3c4 };
    const juce::Colour silkDim   { 0xff868c97 };
    const juce::Colour osc       { 0xff39d0c3 };
    const juce::Colour mixer     { 0xffffb454 };
    const juce::Colour vcw       { 0xfff06292 };
    const juce::Colour vcf       { 0xff6ea8ff };
    const juce::Colour out       { 0xffb4e05c };
    const juce::Colour seq1      { 0xffff8a4c };
    const juce::Colour seq2      { 0xffc58bff };
    const juce::Colour xport     { 0xffe8e8ea };
}

inline juce::Font font (float h, bool bold = false)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Point<float> polar (juce::Point<float> c, float r, float a)
{
    return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
}

class MazeLook : public juce::LookAndFeel_V4
{
public:
    MazeLook()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff141922));
        setColour (juce::PopupMenu::textColourId, pal::silk);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2c3b52));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xee0b0e13));
        setColour (juce::BubbleComponent::outlineColourId, pal::panelEdge);
        setColour (juce::TooltipWindow::textColourId, pal::silk);
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff141922));
        setColour (juce::AlertWindow::textColourId, pal::silk);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff232c39));
    }

    juce::Font getPopupMenuFont() override { return font (14.0f); }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider& s) override
    {
        const auto accent = juce::Colour ((juce::uint32) (int) s.getProperties()["accent"]);
        const int kind = (int) s.getProperties()["kind"];   // 0 normal, 1 bipolar, 2 QTZ end-stop
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (1.0f);
        const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const bool big = R > 34.0f;
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const bool hot = s.isMouseOverOrDragging();

        // scale ticks
        const float tickIn = big ? 7.0f : 4.0f;
        for (int i = 0; i <= 10; ++i)
        {
            float a = a0 + (a1 - a0) * (float) i / 10.0f;
            bool major = (i == 0 || i == 10 || (kind == 1 && i == 5));
            g.setColour (pal::silkDim.withAlpha (major ? 0.95f : 0.5f));
            g.drawLine ({ polar (c, R, a), polar (c, R - (major ? tickIn + 2.0f : tickIn), a) }, major ? 1.5f : 1.0f);
        }
        if (kind == 2)   // QTZ detent zone
        {
            juce::Path z;
            z.addCentredArc (c.x, c.y, R - 0.5f, R - 0.5f, 0.0f, a0 + (a1 - a0) * 0.96f, a1, true);
            g.setColour (accent);
            g.strokePath (z, juce::PathStrokeType (2.4f));
        }

        // value ring
        const float rr = R - (big ? 11.0f : 4.5f);
        const float th = big ? 3.4f : 2.4f;
        juce::Path track;
        track.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0, a1, true);
        g.setColour (juce::Colour (0xff262d39));
        g.strokePath (track, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val;
        const float aMid = a0 + (a1 - a0) * 0.5f;
        if (kind == 1) val.addCentredArc (c.x, c.y, rr, rr, 0.0f, juce::jmin (aMid, ang), juce::jmax (aMid, ang), true);
        else           val.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0, juce::jmax (a0 + 0.001f, ang), true);
        g.setColour (accent.withMultipliedBrightness (hot ? 1.25f : 1.0f));
        g.strokePath (val, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // body: dark matte puck with a coloured cap
        const float br = rr - th - (big ? 4.0f : 1.2f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (c.x - br, c.y - br + 2.0f, br * 2, br * 2);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b4452), c.x - br * 0.6f, c.y - br * 0.8f,
                                                  juce::Colour (0xff12161c), c.x + br * 0.7f, c.y + br, false));
        g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
        g.setColour (juce::Colour (0xff060809));
        g.drawEllipse (c.x - br, c.y - br, br * 2, br * 2, 1.0f);
        const float cr = br * 0.68f;
        g.setGradientFill (juce::ColourGradient (accent.withMultipliedBrightness (0.55f), c.x - cr, c.y - cr,
                                                  accent.withMultipliedBrightness (0.22f), c.x + cr, c.y + cr, false));
        g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (c.x - cr + 1, c.y - cr + 1, cr * 2 - 2, cr * 2 - 2, 1.0f);

        // pointer
        g.setColour (juce::Colours::white.withAlpha (0.95f));
        g.drawLine ({ polar (c, br * 0.2f, ang), polar (c, br * 0.97f, ang) }, big ? 3.0f : 2.2f);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
        g.setColour (pal::panelEdge);
        g.drawRect (0, 0, w, h, 1);
    }
};
} // namespace mazeui

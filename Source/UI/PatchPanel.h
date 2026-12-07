#pragma once
#include <JuceHeader.h>
#include "MazeLookAndFeel.h"
#include "PatchBay.h"
#include "PluginProcessor.h"

namespace maze
{
class PatchPanel : public juce::Component, private juce::Timer
{
public:
    PatchPanel (MazeAudioProcessor& procIn) : proc (procIn) { startTimerHz (20); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (MazeLookAndFeel::panelC().darker (0.15f));
        auto area = getLocalBounds().reduced (6).toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.setFont (13.0f);
        g.drawText ("PATCHBAY", area.removeFromTop (20), juce::Justification::centredLeft);
        auto body = area.reduced (2, 4);
        auto outR = body.removeFromLeft (body.getWidth() / 2);
        auto inR  = body;

        for (int o = 0; o < patch::numOuts; ++o)
            for (int i = 0; i < patch::numIns; ++i)
                if (proc.patchBay.isConnected (o, i))
                    drawCable (g, jackPos (outR, true, o), jackPos (inR, false, i),
                               cableColour (o), 2.0f);

        if (dragOut >= 0)
            drawCable (g, jackPos (outR, true, dragOut), dragPos,
                       juce::Colours::white.withAlpha (0.5f), 1.5f);
        else if (dragIn >= 0)
            drawCable (g, jackPos (inR, false, dragIn), dragPos,
                       juce::Colours::white.withAlpha (0.5f), 1.5f);

        for (int o = 0; o < patch::numOuts; ++o) drawJack (g, outR, true, o);
        for (int i = 0; i < patch::numIns; ++i)  drawJack (g, inR, false, i);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto r = bodyRects();
        if (int o = jackAt (r.out, true, e.position); o >= 0) { dragOut = o; dragPos = e.position; return; }
        if (int i = jackAt (r.inR, false, e.position); i >= 0) { dragIn = i; dragPos = e.position; return; }

        for (int o = 0; o < patch::numOuts; ++o)
            for (int i = 0; i < patch::numIns; ++i)
                if (proc.patchBay.isConnected (o, i) && nearCable (r.out, r.inR, o, i, e.position))
                {
                    proc.patchBay.setConnected (o, i, false);
                    proc.persistPatch();
                    repaint();
                    return;
                }
    }

    void mouseDrag (const juce::MouseEvent& e) override { dragPos = e.position; repaint(); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        auto r = bodyRects();
        if (dragOut >= 0)
            if (int i = jackAt (r.inR, false, e.position); i >= 0)
            { proc.patchBay.toggle (dragOut, i); proc.persistPatch(); }
        if (dragIn >= 0)
            if (int o = jackAt (r.out, true, e.position); o >= 0)
            { proc.patchBay.toggle (o, dragIn); proc.persistPatch(); }
        dragOut = dragIn = -1;
        repaint();
    }

private:
    struct Rects { juce::Rectangle<float> out, inR; };

    Rects bodyRects() const
    {
        auto area = getLocalBounds().reduced (8).toFloat();
        area.removeFromTop (20.0f);
        Rects r; r.out = area.removeFromLeft (area.getWidth() * 0.5f); r.inR = area;
        return r;
    }

    void timerCallback() override { repaint(); }

    static juce::Colour cableColour (int o)
    {
        return juce::Colour::fromHSV (std::fmod (o * 0.17f, 1.0f), 0.75f, 0.95f, 1.0f);
    }

    static juce::Rectangle<float> rowRect (juce::Rectangle<float> col, int idx, int total)
    {
        const float h = col.getHeight() / (float) total;
        return { col.getX(), col.getY() + (float) idx * h, col.getWidth(), h };
    }

    juce::Point<float> jackPos (juce::Rectangle<float> col, bool output, int idx) const
    {
        auto r = rowRect (col, idx, output ? patch::numOuts : patch::numIns);
        return { output ? r.getRight() - 12.0f : r.getX() + 12.0f, r.getCentreY() };
    }

    void drawJack (juce::Graphics& g, juce::Rectangle<float> col, bool output, int idx)
    {
        auto r = rowRect (col, idx, output ? patch::numOuts : patch::numIns);
        auto c = jackPos (col, output, idx);
        const char* txt = output ? patch::outNames[idx] : patch::inNames[idx];
        const bool patched = ! output && proc.patchBay.inputPatched (idx);
        const bool live = output && std::abs (proc.patchNodeValue (idx)) > 0.5f;

        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.setFont (11.0f);
        auto tr = r.reduced (24.0f, 0.0f);
        g.drawText (txt, tr, output ? juce::Justification::centredRight
                                    : juce::Justification::centredLeft);

        if (live || patched)
        {
            g.setColour ((output ? cableColour (idx) : MazeLookAndFeel::accent()).withAlpha (0.3f));
            g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f);
        g.setColour (juce::Colours::white.withAlpha (output ? 0.85f : 0.5f));
        g.drawEllipse (c.x - 6.0f, c.y - 6.0f, 12.0f, 12.0f, 1.5f);
    }

    int jackAt (juce::Rectangle<float> col, bool output, juce::Point<float> pt) const
    {
        const int total = output ? patch::numOuts : patch::numIns;
        for (int i = 0; i < total; ++i)
            if (pt.getDistanceFrom (jackPos (col, output, i)) < 11.0f)
                return i;
        return -1;
    }

    static void drawCable (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b,
                           juce::Colour c, float w)
    {
        juce::Path p;
        p.startNewSubPath (a);
        p.cubicTo (a.translated (40.0f, 0.0f), b.translated (-40.0f, 0.0f), b);
        g.setColour (c.withAlpha (0.85f));
        g.strokePath (p, juce::PathStrokeType (w));
    }

    bool nearCable (juce::Rectangle<float> outR, juce::Rectangle<float> inR, int o, int i,
                    juce::Point<float> pt) const
    {
        const auto a = jackPos (outR, true, o), b = jackPos (inR, false, i);
        const auto c1 = a.translated (40.0f, 0.0f), c2 = b.translated (-40.0f, 0.0f);
        for (float t = 0.0f; t <= 1.0f; t += 0.05f)
        {
            const auto u = 1.0f - t;
            const auto pp = u*u*u*a + 3.0f*u*u*t*c1 + 3.0f*u*t*t*c2 + t*t*t*b;
            if (pt.getDistanceFrom (pp) < 5.0f) return true;
        }
        return false;
    }

    MazeAudioProcessor& proc;
    int dragOut = -1, dragIn = -1;
    juce::Point<float> dragPos;
};
} // namespace maze

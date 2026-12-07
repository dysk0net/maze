// maze - 32-point patch bay with drag-to-patch cables. (c) dyskonnekt.
#pragma once
#include "Look.h"
#include "../dsp/MazeEngine.h"
#include <vector>

namespace mazeui
{
class PatchBayView : public juce::Component
{
public:
    explicit PatchBayView (maze::MazeEngine& e) : eng (e)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void resized() override
    {
        jacks.clear();
        const float colW = (float) getWidth() / 4.0f;
        const float inTop = 52.0f, rowH = 54.0f;
        for (int i = 0; i < maze::I_COUNT; ++i)
            jacks.push_back ({ true, i, { colW * (0.5f + (float) (i % 4)), inTop + rowH * (float) (i / 4) + 14.0f } });
        const float outTop = inTop + rowH * 5.0f + 30.0f;
        for (int i = 0; i < maze::O_COUNT; ++i)
            jacks.push_back ({ false, i, { colW * (0.5f + (float) (i % 4)), outTop + rowH * (float) (i / 4) + 14.0f } });
        outHeaderY = inTop + rowH * 5.0f + 2.0f;
    }

    // ------------------------------------------------------------------ painting
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (pal::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (pal::panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

        g.setFont (font (11.5f, true));
        g.setColour (pal::osc);
        g.drawText ("PATCH BAY  -  INPUTS (20)", 12, 8, getWidth() - 24, 16, juce::Justification::centredLeft);
        g.setColour (pal::mixer);
        g.drawText ("OUTPUTS (12)", 12, (int) outHeaderY + 4, getWidth() - 24, 16, juce::Justification::centredLeft);
        g.setColour (pal::panelEdge);
        g.drawLine (10.0f, outHeaderY, (float) getWidth() - 10.0f, outHeaderY, 1.0f);
        g.setColour (pal::silkDim);
        g.setFont (font (9.0f));
        g.drawText ("drag output <-> input  |  right-click / double-click a jack: unplug",
                    12, 25, getWidth() - 24, 12, juce::Justification::centredLeft);

        for (size_t i = 0; i < jacks.size(); ++i) drawJack (g, (int) i);

        // existing cables
        for (int in = 0; in < maze::I_COUNT; ++in)
        {
            int src = eng.getCable (in);
            if (src < 0) continue;
            if (dragging && dragFixedOut == src && dragPickedInput == in) continue;
            drawCable (g, jackPos (false, src), jackPos (true, in), cableColour (src), 1.0f);
        }

        // cable being dragged
        if (dragging)
        {
            juce::Point<float> a = dragFixedOut >= 0 ? jackPos (false, dragFixedOut) : jackPos (true, dragFixedIn);
            drawCable (g, a, dragPos, dragFixedOut >= 0 ? cableColour (dragFixedOut) : pal::xport, 0.8f);
        }

        // hint line
        if (hover >= 0)
        {
            g.setColour (pal::silk);
            g.setFont (font (10.5f));
            g.drawFittedText (hintFor (jacks[(size_t) hover]), 10, getHeight() - 30, getWidth() - 20, 26,
                              juce::Justification::centredLeft, 2, 0.9f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (jackAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        int j = jackAt (e.position);
        dragging = false;
        if (j < 0) return;
        const Jack& k = jacks[(size_t) j];
        if (e.mods.isRightButtonDown() || e.getNumberOfClicks() > 1) { unplug (k); return; }

        dragFixedOut = dragFixedIn = -1; dragPickedInput = -1;
        if (k.isInput)
        {
            if (k.idx == maze::I_MIDI) return;
            int src = eng.getCable (k.idx);
            if (src >= 0)      // pick the cable up by its input end
            {
                dragFixedOut = src; dragPickedInput = k.idx;
                eng.setCable (k.idx, -1);
            }
            else dragFixedIn = k.idx;
        }
        else dragFixedOut = k.idx;
        dragging = true;
        dragPos = e.position;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        dragPos = e.position;
        setHover (jackAt (e.position));
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        dragging = false;
        int j = jackAt (e.position);
        if (j >= 0)
        {
            const Jack& k = jacks[(size_t) j];
            if (dragFixedOut >= 0 && k.isInput && k.idx != maze::I_MIDI) eng.setCable (k.idx, dragFixedOut);
            else if (dragFixedIn >= 0 && ! k.isInput) eng.setCable (dragFixedIn, k.idx);
        }
        dragFixedOut = dragFixedIn = dragPickedInput = -1;
        repaint();
    }

private:
    struct Jack { bool isInput; int idx; juce::Point<float> c; };

    juce::Point<float> jackPos (bool isInput, int idx) const
    {
        for (auto& j : jacks) if (j.isInput == isInput && j.idx == idx) return j.c;
        return {};
    }

    int jackAt (juce::Point<float> p) const
    {
        for (size_t i = 0; i < jacks.size(); ++i)
            if (jacks[i].c.getDistanceFrom (p) < 17.0f) return (int) i;
        return -1;
    }

    void setHover (int h) { if (h != hover) { hover = h; repaint(); } }

    void unplug (const Jack& k)
    {
        if (k.isInput) eng.setCable (k.idx, -1);
        else for (int i = 0; i < maze::I_COUNT; ++i) if (eng.getCable (i) == k.idx) eng.setCable (i, -1);
        repaint();
    }

    static juce::Colour cableColour (int outIdx)
    {
        static const juce::uint32 c[12] = { 0xffe25563, 0xff4fb3ff, 0xffb9c3cf, 0xffffb454, 0xff7be07b, 0xff59d7c8,
                                            0xffd48cff, 0xffff8a4c, 0xfff7e05a, 0xff8fa8ff, 0xfff06292, 0xffa6e05c };
        return juce::Colour (c[outIdx % 12]);
    }

    void drawJack (juce::Graphics& g, int ji)
    {
        const Jack& j = jacks[(size_t) ji];
        const auto c = j.c;
        const bool in = j.isInput;
        const bool patched = in ? eng.getCable (j.idx) >= 0
                                : [&] { for (int i = 0; i < maze::I_COUNT; ++i) if (eng.getCable (i) == j.idx) return true; return false; }();
        const juce::Colour ring = in ? pal::osc : pal::mixer;

        if (ji == hover)
        {
            g.setColour (ring.withAlpha (0.25f));
            g.fillEllipse (c.x - 18, c.y - 18, 36, 36);
        }
        // nut
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9ced6), c.x - 11, c.y - 11,
                                                  juce::Colour (0xff59606b), c.x + 11, c.y + 11, false));
        g.fillEllipse (c.x - 12, c.y - 12, 24, 24);
        g.setColour (ring);
        g.drawEllipse (c.x - 12, c.y - 12, 24, 24, 1.8f);
        g.setColour (juce::Colour (0xff05070a));
        g.fillEllipse (c.x - 6.5f, c.y - 6.5f, 13, 13);
        g.setColour (juce::Colour (0xff1a2029));
        g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7, 7);

        // activity lamps on a few outputs
        float lamp = 0;
        if (! in && j.idx == maze::O_CLOCK) lamp = eng.clockLedLevel();
        if (! in && j.idx == maze::O_SEQ1_TRIG) lamp = eng.trigLedLevel (0);
        if (! in && j.idx == maze::O_SEQ2_TRIG) lamp = eng.trigLedLevel (1);
        if (in && j.idx == maze::I_MIDI) lamp = eng.midiClockActive() ? 1.0f : 0.0f;
        if (lamp > 0 || (! in && (j.idx == maze::O_CLOCK || j.idx == maze::O_SEQ1_TRIG || j.idx == maze::O_SEQ2_TRIG)) || (in && j.idx == maze::I_MIDI))
        {
            g.setColour (lamp > 0 ? juce::Colour (0xff35e06b) : juce::Colour (0xff1e3b2a));
            g.fillEllipse (c.x + 9, c.y - 15, 5, 5);
        }

        const char* name = in ? maze::inJackName (j.idx) : maze::outJackName (j.idx);
        auto lab = juce::Rectangle<float> (c.x - 40, c.y + 14, 80, 13);
        if (! in)
        {
            g.setColour (pal::silk.withAlpha (patched ? 1.0f : 0.92f));
            g.fillRoundedRectangle (lab.reduced (6, 0), 3.0f);
            g.setColour (juce::Colour (0xff10141a));
        }
        else g.setColour (patched ? juce::Colours::white : pal::silk);
        g.setFont (font (9.5f, true));
        g.drawFittedText (name, lab.toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }

    static void drawCable (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour col, float alpha)
    {
        const float dist = a.getDistanceFrom (b);
        const float sag = 26.0f + dist * 0.28f;
        juce::Path p;
        p.startNewSubPath (a);
        p.cubicTo (a.translated (0, sag), b.translated (0, sag), b);
        g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
        g.strokePath (p, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (1.5f, 3.0f));
        g.setColour (col.darker (0.55f).withAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col.withAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white.withAlpha (0.28f * alpha));
        g.strokePath (p, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (-0.8f, -0.8f));
        for (auto e : { a, b })
        {
            g.setColour (juce::Colour (0xff20252d).withAlpha (alpha));
            g.fillEllipse (e.x - 9, e.y - 9, 18, 18);
            g.setColour (col.withAlpha (alpha));
            g.fillEllipse (e.x - 6, e.y - 6, 12, 12);
            g.setColour (juce::Colours::black.withAlpha (0.55f * alpha));
            g.fillEllipse (e.x - 2.5f, e.y - 2.5f, 5, 5);
        }
    }

    static juce::String hintFor (const Jack& j)
    {
        using namespace maze;
        if (j.isInput)
        {
            static const char* h[I_COUNT] = {
                "VCO 1V/OCT - in, -5..+5 V. Calibrated pitch CV, summed with VCO FREQUENCY.",
                "M VCO SYNC - in, gate 0..+5 V. Resets the MOD VCO on the rising edge.",
                "M VCO 1V/OCT - in, -5..+5 V. Calibrated pitch CV for the MOD VCO.",
                "BLEND - in, -5..+5 V. Sums with the BLEND knob.",
                "VCW IN - in, audio. Normalled to MIXER (or the VCF output with ORDER = VCF>VCW).",
                "VCW FOLD - in, -5..+5 V. Normalled to EG1; scaled by VCW EG1/CV AMT.",
                "VCW VCA CV - in, 0..+8 V. Normalled to EG2.",
                "VCF IN - in, audio. Normalled to MIXER (or the VCW output with ORDER = VCW>VCF).",
                "CUTOFF - in, -5..+5 V. Normalled to EG1; scaled by VCF EG1/CV AMT.",
                "VCF VCA CV - in, 0..+8 V. Normalled to EG2.",
                "U MIX 1 (RING) - in, audio/CV, DC coupled. Normalled to RING MOD; level = U MIX 1 LVL.",
                "U MIX 2 - in, audio/CV, DC coupled. Passes to U MIX 1+2 at unity.",
                "EG2 TRIG - in, gate 0..+10 V. Patching it frees EG2 from the sequencer triggers.",
                "CLOCK 1 - in, clock 0..+10 V. Normalled to the internal / MIDI clock.",
                "BIT FLIP 1 - in, gate. Flips the SEQ1 bit at the write head.",
                "CLOCK 2 - in, clock. Normalled to CLOCK 1's input.",
                "BIT FLIP 2 - in, gate. Flips the SEQ2 bit at the write head.",
                "MIDI - the plug-in's own MIDI input (clock, note-on, start/stop/continue). Not cable-patchable here.",
                "TRIGGER - in, gate 0..+10 V. Fires EG1 and EG2 (EG1 only if EG2 TRIG is patched).",
                "RESET - in, gate. Sends the play heads back to bit 1 (see SETUP for + buffer recall)." };
            return h[j.idx];
        }
        static const char* h[O_COUNT] = {
            "VCA - out, audio 10 Vpp, after VOLUME. This is also the plug-in's audio output.",
            "M VCO - out, triangle, -5..+5 V (audio or LFO rates).",
            "NOISE - out, audio, -5..+5 V, after NOISE TONE.",
            "MIXER - out, audio, the saturating mixer.",
            "EG1 - out, 0..+8 V decay envelope.",
            "EG2 - out, 0..+8 V decay envelope (normalled to both VCAs).",
            "U MIX 1+2 - out. U MIX 1 (level-controlled) + U MIX 2.",
            "SEQ1 CV - out, -5..+5 V, after CV RANGE and the quantizer.",
            "SEQ1 TRIG - out, 0..+5 V trigger when the play head hits an ON bit.",
            "SEQ2 CV - out, -5..+5 V, after CV RANGE and the quantizer.",
            "SEQ2 TRIG - out, 0..+5 V trigger when the play head hits an ON bit.",
            "CLOCK - out, 0..+5 V internal clock (follows MIDI clock when present)." };
        return h[j.idx];
    }

    maze::MazeEngine& eng;
    std::vector<Jack> jacks;
    float outHeaderY = 0;
    int hover = -1;
    bool dragging = false;
    int dragFixedOut = -1, dragFixedIn = -1, dragPickedInput = -1;
    juce::Point<float> dragPos;
};
} // namespace mazeui

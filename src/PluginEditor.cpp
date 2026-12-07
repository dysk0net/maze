// maze - editor implementation. (c) dyskonnekt.
//
// All control positions are in the coordinate space of the reference panel photo (1278 x 532 px),
// measured from the centre of each knob / key / LED window / jack. Visuals are original.
#include "PluginEditor.h"
#include "ui/Widgets.h"
#include "ui/PatchBay.h"

using namespace mazeui;
using namespace maze;

namespace
{
constexpr int kW = 1278, kH = 532;

const char* kCombos =
    "Hold two keys together. With a mouse: Shift-click or right-click a key to LATCH it,\n"
    "then click the second key. Click the latched key again to release it.\n\n"
    "LENGTH + RESET ................... length back to 8\n"
    "BIT SHIFT + RESET ................ rotate the bits back to where they were\n"
    "                                   (chained: SEQ2 BIT SHIFT + RESET snaps SEQ2 to SEQ1)\n"
    "BIT SHIFT + ADVANCE .............. write head 1 bit ahead of the play head\n"
    "BIT SHIFT + ADVANCE + RESET ...... write head back onto the play head\n"
    "SEQ1: BIT SHIFT + BIT FLIP / LENGTH ... quantizer scale  +  /  -   (16 scales)\n"
    "SEQ2: BIT SHIFT + BIT FLIP / LENGTH ... MIDI clock division  +  /  -   (1 - 16)\n"
    "BUFFER (hold 1 s) ................ save the sequences  |  BUFFER (tap) ... recall\n"
    "BUFFER + RESET (hold 1 s) ........ clear all sequences\n"
    "CHAIN SEQ ........................ SEQ1 + SEQ2 become one 16-step sequence;\n"
    "                                   SEQ2 BIT SHIFT then offsets SEQ2's play head\n\n"
    "The two start-up combos of the hardware (MIDI channel select, global settings)\n"
    "live in the SETUP menu.";

struct Well { juce::Rectangle<int> r; juce::Colour col; };
const Well kWells[] = {
    { { 8, 12, 392, 306 },    pal::osc },
    { { 408, 12, 398, 306 },  pal::vcw },
    { { 812, 12, 216, 306 },  pal::out },
    { { 8, 324, 414, 168 },   pal::xport },
    { { 428, 324, 374, 168 }, pal::seq1 },
    { { 812, 324, 216, 168 }, pal::xport },
    { { 1030, 24, 244, 468 }, pal::mixer },
};
} // namespace

// ============================================================================================
class MazeEditor::Content : public juce::Component, private juce::Timer
{
public:
    explicit Content (MazeProcessor& p) : proc (p), eng (p.engine), bay (p.engine)
    {
        setSize (kW, kH);
        auto& a = p.apvts;
        using K = KnobWidget;

        // ---- oscillators ------------------------------------------------------------------
        knob (a, P_VCO_FREQ,  75, 98, 104, K::Normal,  pal::osc);
        knob (a, P_VCO_EG1,  174, 96,  46, K::Bipolar, pal::osc);
        knob (a, P_VCO_SEQ1, 246, 96,  46, K::Qtz,     pal::osc);
        knob (a, P_MVCO_FM,  210, 175, 46, K::Normal,  pal::osc);
        knob (a, P_MVCO_FREQ, 75, 250, 104, K::Normal,  pal::osc);
        knob (a, P_MVCO_EG1, 172, 252, 46, K::Bipolar, pal::osc);
        knob (a, P_MVCO_SEQ2, 245, 251, 46, K::Qtz,    pal::osc);

        // ---- mixer ---------------------------------------------------------------------------
        knob (a, P_VCO_LVL,    321, 76,  46, K::Normal, pal::mixer);
        knob (a, P_NOISE_LVL,  376, 126, 46, K::Normal, pal::mixer);
        knob (a, P_RING_LVL,   321, 175, 46, K::Normal, pal::mixer);
        knob (a, P_NOISE_TONE, 376, 225, 46, K::Normal, pal::mixer);
        knob (a, P_MVCO_LVL,   321, 274, 46, K::Normal, pal::mixer);

        // ---- wavefolder -------------------------------------------------------------------------
        knob (a, P_VCW_FOLD, 475, 96,  112, K::Normal,  pal::vcw);
        knob (a, P_VCW_EG1,  572, 95,  46,  K::Bipolar, pal::vcw);
        knob (a, P_VCW_SEQ1, 643, 95,  46,  K::Normal,  pal::vcw);
        knob (a, P_VCW_BIAS, 741, 96,  108, K::Bipolar, pal::vcw);

        // ---- filter -----------------------------------------------------------------------------
        knob (a, P_VCF_CUTOFF, 475, 250, 112, K::Normal,  pal::vcf);
        knob (a, P_VCF_EG1,    572, 250, 46,  K::Bipolar, pal::vcf);
        knob (a, P_VCF_SEQ2,   643, 248, 46,  K::Normal,  pal::vcf);
        knob (a, P_VCF_RES,    741, 250, 108, K::Normal,  pal::vcf);

        // ---- blend / output -----------------------------------------------------------------------
        knob (a, P_BLEND,      860, 94,  108, K::Normal, pal::out);
        knob (a, P_VOLUME,     972, 94,  108, K::Normal, pal::out);
        knob (a, P_VCF_MODE,   857, 251, 108, K::Normal, pal::out);
        knob (a, P_UMIX1_LVL,  975, 251, 108, K::Normal, pal::out);

        order = std::make_unique<OrderSwitch> (a, pal::vcf);
        order->setBounds (583, 150, 44, 44);
        addAndMakeVisible (*order);

        // ---- transport / envelopes ------------------------------------------------------------------
        knob (a, P_TEMPO,       157, 410, 104, K::Normal, pal::xport);
        knob (a, P_EG_TRIG_MIX, 861, 410, 108, K::Normal, pal::xport);
        knob (a, P_EG1_DECAY,   976, 366, 46,  K::Normal, pal::xport);
        knob (a, P_EG2_DECAY,   979, 457, 46,  K::Normal, pal::xport);

        key (B_TRIGGER, 71, 368, 44, pal::mixer);
        key (B_RUNSTOP, 69, 457, 44, pal::out);

        key (B_BUFFER,  235, 367, 30, pal::seq1);
        key (B_LEN1,    291, 367, 30, pal::seq1);
        key (B_SHIFT1,  341, 367, 30, pal::seq1);
        key (B_FLIP1,   391, 367, 30, pal::seq1);
        key (B_RESET,   235, 412, 30, pal::vcw);
        key (B_CHAIN,   291, 412, 30, pal::seq2);
        key (B_ADVANCE, 235, 456, 30, pal::vcf);
        key (B_LEN2,    291, 456, 30, pal::seq2);
        key (B_SHIFT2,  341, 456, 30, pal::seq2);
        key (B_FLIP2,   391, 456, 30, pal::seq2);

        // ---- sequencers ----------------------------------------------------------------------------------
        knob (a, P_CORRUPT1, 451, 367, 46, K::Normal, pal::seq1);
        knob (a, P_CORRUPT2, 451, 452, 46, K::Normal, pal::seq2);
        knob (a, P_RANGE1,   741, 366, 46, K::Normal, pal::seq1);
        knob (a, P_RANGE2,   741, 452, 46, K::Normal, pal::seq2);
        for (int r = 0; r < 2; ++r)
        {
            auto pill = std::make_unique<LedPill> (eng, r);
            pill->setBounds (495, (r == 0 ? 367 : 455) - 15, 204, 30);
            addAndMakeVisible (*pill);
            pills.push_back (std::move (pill));
        }

        // ---- footer ---------------------------------------------------------------------------------------
        setup.setButtonText ("SETUP");
        setup.setTooltip ("MIDI channel, MIDI clock division, global settings, quantizer, buffer, panel combos");
        setup.onClick = [this] { showSetupMenu(); };
        setup.setBounds (346, 500, 86, 22);
        addAndMakeVisible (setup);

        // patch bay + cables sit on top of everything (click-through except on jacks)
        addAndMakeVisible (bay);
        bay.setBounds (getLocalBounds());

        startTimerHz (30);
    }

    ~Content() override { stopTimer(); }

    // ------------------------------------------------------------------ painting
    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (pal::plateHi, 0, 0, pal::plate, 0, (float) kH, false));
        g.fillAll();
        g.setColour (juce::Colours::white.withAlpha (0.016f));
        for (int y = 0; y < kH; y += 3) g.drawHorizontalLine (y, 0.0f, (float) kW);

        for (const auto& w : kWells)
        {
            auto r = w.r.toFloat();
            g.setColour (pal::panel.withAlpha (0.85f));
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (pal::panelEdge);
            g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
            g.setColour (w.col.withAlpha (0.9f));
            g.fillRoundedRectangle (r.getX() + 12, r.getY() - 1, 26.0f, 3.0f, 1.5f);
        }

        // mounting holes (decorative, as on the reference)
        for (auto p : { juce::Point<float> (50, 10), { 432, 10 }, { 822, 10 }, { 1210, 10 },
                        { 50, 522 }, { 432, 522 }, { 822, 522 }, { 1210, 522 } })
        {
            g.setColour (juce::Colour (0xff070a0d));
            g.fillEllipse (p.x - 6, p.y - 6, 12, 12);
            g.setColour (juce::Colour (0xff343c49));
            g.drawEllipse (p.x - 6, p.y - 6, 12, 12, 1.0f);
        }

        // ---- printed labels ----------------------------------------------------------------------------------
        const auto big = [&] (const char* t, float x, float y) { label (g, t, x, y, 14.0f, pal::silk); };
        const auto sml = [&] (const char* t, float x, float y) { label (g, t, x, y, 11.5f, pal::silk); };
        const auto tiny = [&] (const char* t, float x, float y) { label (g, t, x, y, 9.5f, pal::silkDim); };

        big ("VCO FREQUENCY", 82, 34);        sml ("EG1 AMT", 175, 64);   sml ("SEQ1 AMT", 246, 64);
        sml ("MOD>VCO FM AMT", 210, 143);
        sml ("VCO LVL", 321, 45);             sml ("NOISE LVL", 376, 95);
        sml ("RING MOD LVL", 321, 143);       sml ("NOISE TONE", 376, 194);
        sml ("MOD VCO LVL", 321, 244);
        big ("MOD VCO FREQUENCY", 95, 190);   sml ("EG1 AMT", 172, 221);  sml ("SEQ2 AMT", 245, 220);
        tiny ("20Hz", 28, 150);  tiny ("5kHz", 122, 150);  tiny ("LO", 26, 308);  tiny ("1.3kHz", 122, 308);

        big ("VCW FOLD", 472, 34);            sml ("EG1 / CV AMT", 572, 64);  sml ("SEQ1 AMT", 643, 63);
        big ("VCF CUTOFF", 472, 190);         sml ("EG1 / CV AMT", 570, 220); sml ("SEQ2 AMT", 643, 220);
        tiny ("20Hz", 437, 306);  tiny ("20kHz", 511, 306);
        big ("VCW BIAS", 741, 30);            big ("RESONANCE", 741, 187);
        tiny ("(-)", 705, 147);  tiny ("(+)", 775, 147);
        big ("BLEND", 858, 29);               big ("VOLUME", 971, 29);
        tiny ("VCW", 820, 147);  tiny ("VCF", 892, 147);
        big ("FILTER MODE", 857, 186);        big ("U MIX 1 LVL", 973, 186);
        tiny ("LP", 821, 305);   tiny ("BP", 894, 305);

        label (g, "ORDER", 607, 134, 11.5f, pal::silk);
        tiny ("VCW > VCF", 607, 148);  tiny ("VCF > VCW", 607, 199);
        g.setColour (pal::silkDim);
        g.setFont (font (9.5f));
        g.drawText ("PARALLEL", 628, 166, 70, 14, juce::Justification::centredLeft);

        // wavefolder shape hints
        g.setColour (pal::silkDim);
        { juce::Path tri; tri.startNewSubPath (436, 150); tri.lineTo (442, 143); tri.lineTo (448, 150);
          g.strokePath (tri, juce::PathStrokeType (1.4f)); }
        { juce::Path m; m.startNewSubPath (498, 150); m.lineTo (502, 142); m.lineTo (506, 148); m.lineTo (510, 142); m.lineTo (514, 150);
          g.strokePath (m, juce::PathStrokeType (1.4f)); }
        { juce::Path sn; sn.startNewSubPath (140, 34);
          for (int i = 1; i <= 16; ++i) sn.lineTo (140.0f + (float) i, 34.0f - 5.0f * std::sin ((float) i / 16.0f * 6.2832f));
          g.strokePath (sn, juce::PathStrokeType (1.4f)); }
        { juce::Path tr; tr.startNewSubPath (178, 195); tr.lineTo (186, 184); tr.lineTo (194, 195);
          g.strokePath (tr, juce::PathStrokeType (1.4f)); }

        // bipolar / QTZ legends under the small attenuverters
        for (auto p : { juce::Point<float> (174, 96), { 172, 252 }, { 572, 95 }, { 572, 250 } })
        {
            tiny ("(-)", p.x - 17, p.y + 28);
            tiny ("(+)", p.x + 17, p.y + 28);
        }
        for (auto p : { juce::Point<float> (246, 96), { 245, 251 } }) tiny ("QTZ", p.x + 23, p.y + 21);

        // transport block
        sml ("TRIGGER", 72, 335);   sml ("RUN / STOP", 80, 425);   big ("TEMPO", 157, 346);
        tiny ("(HOLD TO SAVE)", 250, 331);
        tiny ("<-  (QTZ SCALE)  ->", 358, 331);
        sml ("BUFFER", 235, 347);  sml ("LENGTH", 291, 347);  sml ("BIT SHIFT", 341, 347);  sml ("BIT FLIP", 391, 347);
        sml ("RESET", 235, 392);   sml ("CHAIN SEQ", 291, 392);
        sml ("ADVANCE", 235, 437); sml ("LENGTH", 291, 437);  sml ("BIT SHIFT", 341, 437);  sml ("BIT FLIP", 391, 437);

        // sequencer block
        big ("CORRUPT", 451, 335);  big ("CORRUPT", 451, 421);
        tiny ("SEQ1", 486, 367);    tiny ("SEQ2", 486, 452);
        big ("BITS", 596, 335);
        for (int i = 0; i < 8; ++i) tiny (juce::String (i + 1).toRawUTF8(), 510.0f + 25.0f * (float) i, 411);
        big ("SEQ1 CV RANGE", 741, 335);  big ("SEQ2 CV RANGE", 742, 421);

        // envelope block
        big ("EG TRIG MIX", 858, 344);  tiny ("SEQ1", 824, 469);  tiny ("SEQ2", 897, 469);
        big ("EG1 DECAY", 976, 335);    sml ("EG2 (VCA) DECAY", 968, 422);

        // patch bay header: IN / OUT (OUT inverted)
        g.setColour (pal::silk);
        g.setFont (font (11.5f, true));
        g.drawText ("IN /", 1096, 3, 40, 16, juce::Justification::centredRight);
        g.fillRoundedRectangle (1140, 4, 34, 14, 3.0f);
        g.setColour (pal::plate);
        g.drawText ("OUT", 1140, 4, 34, 14, juce::Justification::centred);

        // lamps in the two small holes of the reference
        lamp (g, 32, 424, eng.isRunning(), pal::out, "RUN");
        lamp (g, 1032, 432, eng.midiClockActive(), pal::vcf, "");

        // dynamic readouts
        const int qm = eng.quantMode();
        g.setFont (font (11.0f, true));
        g.setColour (pal::seq1);
        g.drawText ("QTZ " + juce::String (qm + 1) + "  " + quantName (qm), 436, 477, 250, 14, juce::Justification::centredLeft);
        g.setColour (pal::seq2);
        g.drawText (juce::String (eng.isChained() ? "CHAINED 16   " : "") + "MIDI /" + juce::String (eng.midiDiv.load())
                        + "  ch " + (eng.midiChannel.load() == 0 ? juce::String ("OMNI") : juce::String (eng.midiChannel.load())),
                    436, 492, 250, 14, juce::Justification::centredLeft);

        // footer: name plate
        g.setFont (font (25.0f, true));
        g.setGradientFill (juce::ColourGradient (pal::osc, 20, 496, pal::vcw, 120, 526, false));
        g.drawText ("maze", 20, 497, 80, 30, juce::Justification::centredLeft);
        g.setColour (pal::silkDim);
        g.drawLine (96.0f, 502.0f, 96.0f, 524.0f, 1.0f);
        g.setFont (font (10.0f, true));
        g.setColour (pal::silk);
        g.drawText ("PARALLEL GENERATIVE", 104, 500, 220, 12, juce::Justification::centredLeft);
        g.drawText ("SEMI-MODULAR SYNTHESIZER", 104, 512, 220, 12, juce::Justification::centredLeft);
        g.setFont (font (20.0f, true));
        g.setColour (pal::silk.withAlpha (0.88f));
        g.drawText ("dyskonnekt", 575, 498, 200, 28, juce::Justification::centredLeft);
    }

private:
    static void label (juce::Graphics& g, const juce::String& t, float cx, float cy, float size, juce::Colour c)
    {
        g.setColour (c);
        g.setFont (font (size, true));
        g.drawText (t, juce::Rectangle<float> (180, size + 4).withCentre ({ cx, cy }).toNearestInt(),
                    juce::Justification::centred, false);
    }

    static void lamp (juce::Graphics& g, float x, float y, bool on, juce::Colour c, const char* text)
    {
        g.setColour (juce::Colour (0xff0a0d12));
        g.fillEllipse (x - 13, y - 13, 26, 26);
        g.setColour (pal::panelEdge.brighter (0.2f));
        g.drawEllipse (x - 13, y - 13, 26, 26, 1.2f);
        if (on) { g.setColour (c.withAlpha (0.28f)); g.fillEllipse (x - 12, y - 12, 24, 24); }
        g.setColour (on ? c : c.withMultipliedBrightness (0.22f));
        g.fillEllipse (x - 6, y - 6, 12, 12);
        if (*text) { g.setColour (pal::silkDim); g.setFont (font (8.5f, true)); g.drawText (text, (int) x - 20, (int) y + 13, 40, 10, juce::Justification::centred); }
    }

    void knob (juce::AudioProcessorValueTreeState& a, int pid, int cx, int cy, int d, KnobWidget::Kind k, juce::Colour c)
    {
        auto w = std::make_unique<KnobWidget> (a, pid, k, c);
        w->setBounds (cx - d / 2, cy - d / 2, d, d);
        addAndMakeVisible (*w);
        knobs.push_back (std::move (w));
    }

    void key (int id, int cx, int cy, int d, juce::Colour c)
    {
        auto b = std::make_unique<RoundKey> (eng, id, c);
        b->setBounds (cx - d / 2, cy - d / 2, d, d);
        addAndMakeVisible (*b);
        keys.push_back (std::move (b));
    }

    void timerCallback() override
    {
        for (auto& p : pills) p->repaint();
        for (auto& k : keys) k->repaint();
        bay.repaint();
        repaint (430, 470, 130, 24);
        repaint (0, 400, 60, 50);
        repaint (1010, 410, 44, 44);
    }

    void showSetupMenu()
    {
        juce::PopupMenu m, scales, chans, divs;
        const int qm = eng.quantMode();
        for (int i = 0; i < 16; ++i)
            scales.addItem (100 + i, juce::String (i + 1) + "  " + quantName (i), true, i == qm);
        chans.addItem (200, "OMNI", true, eng.midiChannel.load() == 0);
        for (int c = 1; c <= 16; ++c) chans.addItem (200 + c, "Channel " + juce::String (c), true, eng.midiChannel.load() == c);
        for (int d = 1; d <= 16; ++d)
            divs.addItem (300 + d, juce::String (d) + (d == 6 ? "   (16th notes)" : d == 12 ? "   (8th notes)" : ""),
                          true, eng.midiDiv.load() == d);

        m.addSubMenu ("Quantizer scale", scales);
        m.addSubMenu ("MIDI channel", chans);
        m.addSubMenu ("MIDI clock division  (24 PPQN)", divs);
        m.addSeparator();
        m.addItem (400, "RESET jack: reset to bit 1 only", true, eng.resetMode.load() == 0);
        m.addItem (401, "RESET jack: reset + recall BUFFER", true, eng.resetMode.load() == 1);
        m.addItem (410, "CV outputs: bipolar  -5 V .. +5 V", true, eng.cvPolarity.load() == 0);
        m.addItem (411, "CV outputs: unipolar  0 V .. +5 V", true, eng.cvPolarity.load() == 1);
        m.addSeparator();
        m.addItem (500, "Save BUFFER (current sequences)");
        m.addItem (501, "Recall BUFFER");
        m.addItem (502, "Clear sequences");
        m.addItem (503, "New random sequences");
        m.addSeparator();
        m.addItem (600, "Unplug all cables");
        m.addSeparator();
        m.addItem (700, "Panel key combos ...");
        m.addItem (701, "About maze");

        juce::Component::SafePointer<Content> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&setup).withMinimumWidth (240),
                         [sp] (int r) { if (sp != nullptr && r != 0) sp->handleMenu (r); });
    }

    void handleMenu (int r)
    {
        if (r >= 100 && r < 116)      eng.pushCmd (C_QUANT, r - 100);
        else if (r >= 200 && r <= 216) eng.pushCmd (C_MIDICH, r - 200);
        else if (r >= 301 && r <= 316) eng.pushCmd (C_MIDIDIV, r - 300);
        else if (r == 400 || r == 401) eng.pushCmd (C_RESETMODE, r - 400);
        else if (r == 410 || r == 411) eng.pushCmd (C_POLARITY, r - 410);
        else if (r == 500) eng.pushCmd (C_SAVEBUF);
        else if (r == 501) eng.pushCmd (C_RECALL);
        else if (r == 502) eng.pushCmd (C_CLEAR);
        else if (r == 503) eng.pushCmd (C_RANDOMISE);
        else if (r == 600) eng.clearCables();
        else if (r == 700)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "maze - panel key combos", kCombos);
        else if (r == 701)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::NoIcon, "maze",
                "maze  -  parallel generative semi-modular synthesizer\n"
                "by dyskonnekt\n\n"
                "Two 8-step generative sequencers (CORRUPT, BUFFER, 16 quantizer scales, CHAIN),\n"
                "sine VCO + triangle MOD VCO with thru-zero FM, ring mod, noise, saturating mixer,\n"
                "wavefolder and state-variable filter in parallel or series, BLEND, two decay EGs,\n"
                "and a 32-point patch bay (20 in / 12 out).\n\n"
                "Personal project - not affiliated with, or endorsed by, any hardware maker.");
    }

    MazeProcessor& proc;
    maze::MazeEngine& eng;
    std::vector<std::unique_ptr<KnobWidget>> knobs;
    std::vector<std::unique_ptr<RoundKey>> keys;
    std::vector<std::unique_ptr<LedPill>> pills;
    std::unique_ptr<OrderSwitch> order;
    juce::TextButton setup;
    PatchBayView bay;
};

// ============================================================================================
MazeEditor::MazeEditor (MazeProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);

    setResizable (true, true);
    setResizeLimits (639, 266, 2556, 1064);
    getConstrainer()->setFixedAspectRatio ((double) kW / (double) kH);
    const int w = juce::jlimit (639, 2556, p.editorWidth);
    setSize (w, juce::roundToInt ((double) w * kH / kW));
}

MazeEditor::~MazeEditor()
{
    setLookAndFeel (nullptr);
}

void MazeEditor::resized()
{
    const float s = (float) getWidth() / (float) kW;
    content->setBounds (0, 0, kW, kH);
    content->setTransform (juce::AffineTransform::scale (s));
    proc.editorWidth = getWidth();
    proc.editorHeight = getHeight();
}

// maze - editor implementation. (c) dyskonnekt.
#include "PluginEditor.h"
#include "ui/Widgets.h"
#include "ui/PatchBay.h"

using namespace mazeui;
using namespace maze;

namespace
{
constexpr int kW = 1280, kH = 600;

struct Section
{
    juce::Rectangle<int> r;
    const char* title;
    juce::Colour col;
};

const Section kOsc   { { 18, 36, 234, 300 },   "OSCILLATORS",        pal::osc };
const Section kMix   { { 264, 36, 156, 300 },  "MIXER",              pal::mixer };
const Section kVcw   { { 432, 36, 156, 300 },  "WAVEFOLDER  (VCW)",  pal::vcw };
const Section kVcf   { { 600, 36, 156, 300 },  "FILTER  (VCF)",      pal::vcf };
const Section kOut   { { 768, 36, 156, 300 },  "BLEND / OUTPUT",     pal::out };
const Section kXport { { 18, 346, 282, 244 },  "TRANSPORT / EGS",    pal::xport };
const Section kSeq1  { { 312, 346, 300, 244 }, "SEQ 1",              pal::seq1 };
const Section kSeq2  { { 624, 346, 300, 244 }, "SEQ 2",              pal::seq2 };
const juce::Rectangle<int> kBay { 940, 36, 326, 554 };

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
} // namespace

// ============================================================================================
class MazeEditor::Content : public juce::Component, private juce::Timer
{
public:
    explicit Content (MazeProcessor& p) : proc (p), eng (p.engine), bay (p.engine)
    {
        setSize (kW, kH);
        auto& a = p.apvts;

        // ---- oscillators
        knob (a, P_VCO_FREQ,  "VCO FREQ",    KnobWidget::Normal,  kOsc, 0, 0);
        knob (a, P_VCO_EG1,   "VCO EG1",     KnobWidget::Bipolar, kOsc, 1, 0);
        knob (a, P_VCO_SEQ1,  "VCO SEQ1",    KnobWidget::Qtz,     kOsc, 2, 0);
        knob (a, P_MVCO_FREQ, "MOD FREQ",    KnobWidget::Normal,  kOsc, 0, 1);
        knob (a, P_MVCO_EG1,  "MOD EG1",     KnobWidget::Bipolar, kOsc, 1, 1);
        knob (a, P_MVCO_SEQ2, "MOD SEQ2",    KnobWidget::Qtz,     kOsc, 2, 1);
        knob (a, P_MVCO_FM,   "MOD FM AMT",  KnobWidget::Normal,  kOsc, 0, 2);

        // ---- mixer
        knob (a, P_VCO_LVL,    "VCO LVL",     KnobWidget::Normal, kMix, 0, 0);
        knob (a, P_MVCO_LVL,   "MOD VCO LVL", KnobWidget::Normal, kMix, 1, 0);
        knob (a, P_RING_LVL,   "RING LVL",    KnobWidget::Normal, kMix, 0, 1);
        knob (a, P_NOISE_LVL,  "NOISE LVL",   KnobWidget::Normal, kMix, 1, 1);
        knob (a, P_NOISE_TONE, "NOISE TONE",  KnobWidget::Normal, kMix, 0, 2);

        // ---- wavefolder
        knob (a, P_VCW_FOLD, "VCW FOLD",    KnobWidget::Normal,  kVcw, 0, 0);
        knob (a, P_VCW_BIAS, "VCW BIAS",    KnobWidget::Bipolar, kVcw, 1, 0);
        knob (a, P_VCW_EG1,  "EG1 / CV AMT", KnobWidget::Bipolar, kVcw, 0, 1);
        knob (a, P_VCW_SEQ1, "SEQ1 AMT",    KnobWidget::Normal,  kVcw, 1, 1);

        // ---- filter
        knob (a, P_VCF_CUTOFF, "VCF CUTOFF",   KnobWidget::Normal,  kVcf, 0, 0);
        knob (a, P_VCF_RES,    "RESONANCE",    KnobWidget::Normal,  kVcf, 1, 0);
        knob (a, P_VCF_MODE,   "FILTER MODE",  KnobWidget::Normal,  kVcf, 0, 1);
        knob (a, P_VCF_EG1,    "EG1 / CV AMT", KnobWidget::Bipolar, kVcf, 1, 1);
        knob (a, P_VCF_SEQ2,   "SEQ2 AMT",     KnobWidget::Normal,  kVcf, 0, 2);

        // ---- blend / output
        knob (a, P_BLEND,     "BLEND",       KnobWidget::Normal, kOut, 0, 0);
        knob (a, P_VOLUME,    "VOLUME",      KnobWidget::Normal, kOut, 1, 0);
        knob (a, P_UMIX1_LVL, "U MIX 1 LVL", KnobWidget::Normal, kOut, 0, 2);
        order = std::make_unique<OrderSwitch> (a, pal::out);
        order->setBounds (kOut.r.getX() + 6, kOut.r.getY() + 30 + 88 + 12, 144, 56);
        addAndMakeVisible (*order);

        // ---- transport / envelopes (4 knobs along the top of the panel)
        const int tx = kXport.r.getX() + 4, ty = kXport.r.getY() + 30;
        auto tk = [&] (int pid, const char* l, int i)
        {
            auto k = std::make_unique<KnobWidget> (a, pid, l, KnobWidget::Normal, pal::xport);
            k->setBounds (tx + i * 69, ty, 69, 84);
            addAndMakeVisible (*k);
            knobs.push_back (std::move (k));
        };
        tk (P_TEMPO, "TEMPO", 0);
        tk (P_EG_TRIG_MIX, "EG TRIG MIX", 1);
        tk (P_EG1_DECAY, "EG1 DECAY", 2);
        tk (P_EG2_DECAY, "EG2 DECAY", 3);

        pad (B_RUNSTOP, "RUN / STOP", pal::out,    28, 468);
        pad (B_TRIGGER, "TRIGGER",    pal::mixer, 122, 468);
        pad (B_RESET,   "RESET",      pal::vcw,   216, 468);
        pad (B_ADVANCE, "ADVANCE",    pal::vcf,    28, 524);
        pad (B_BUFFER,  "BUFFER",     pal::seq1,  122, 524);
        pad (B_CHAIN,   "CHAIN SEQ",  pal::seq2,  216, 524);

        // ---- sequencers
        seqPanel (a, kSeq1, 0, B_LEN1, B_SHIFT1, B_FLIP1, P_CORRUPT1, P_RANGE1);
        seqPanel (a, kSeq2, 1, B_LEN2, B_SHIFT2, B_FLIP2, P_CORRUPT2, P_RANGE2);

        addAndMakeVisible (bay);
        bay.setBounds (kBay);

        setup.setButtonText ("SETUP");
        setup.setTooltip ("MIDI channel, MIDI clock division, global settings, quantizer, buffer, panel combos");
        setup.onClick = [this] { showSetupMenu(); };
        setup.setBounds (kW - 18 - 92, 7, 92, 22);
        addAndMakeVisible (setup);

        startTimerHz (30);
    }

    ~Content() override { stopTimer(); }

    // ------------------------------------------------------------------ painting
    void paint (juce::Graphics& g) override
    {
        // faceplate
        g.setGradientFill (juce::ColourGradient (pal::plateHi, 0, 0, pal::plate, 0, (float) kH, false));
        g.fillAll();
        g.setColour (juce::Colours::white.withAlpha (0.018f));
        for (int y = 0; y < kH; y += 3) g.drawHorizontalLine (y, 0.0f, (float) kW);
        for (auto p : { juce::Point<float> (8, 8), { (float) kW - 8, 8 }, { 8, (float) kH - 8 }, { (float) kW - 8, (float) kH - 8 } })
        {
            g.setColour (juce::Colour (0xff070a0d));
            g.fillEllipse (p.x - 4, p.y - 4, 8, 8);
            g.setColour (juce::Colour (0xff3a4250));
            g.drawEllipse (p.x - 4, p.y - 4, 8, 8, 1.0f);
            g.drawLine (p.x - 2.5f, p.y + 2.5f, p.x + 2.5f, p.y - 2.5f, 1.0f);
        }

        // logo
        g.setFont (font (23.0f, true));
        g.setGradientFill (juce::ColourGradient (pal::osc, 18, 4, pal::vcw, 120, 30, false));
        g.drawText ("maze", 18, 3, 90, 28, juce::Justification::centredLeft);
        g.setColour (pal::silkDim);
        g.setFont (font (10.5f));
        g.drawText ("parallel generative semi-modular synthesizer   |   dyskonnekt", 100, 8, 520, 18,
                    juce::Justification::centredLeft);

        for (const Section* s : { &kOsc, &kMix, &kVcw, &kVcf, &kOut, &kXport, &kSeq1, &kSeq2 })
            drawSection (g, *s);

        // dynamic header readouts
        g.setFont (font (10.5f, true));
        g.setColour (pal::seq1);
        const int qm = eng.quantMode();
        g.drawText ("QTZ " + juce::String (qm + 1) + "  " + quantName (qm),
                    kSeq1.r.getX() + 70, kSeq1.r.getY() + 5, kSeq1.r.getWidth() - 78, 16, juce::Justification::centredRight);
        g.setColour (pal::seq2);
        g.drawText (juce::String (eng.isChained() ? "CHAINED 16   " : "") + "MIDI /" + juce::String (eng.midiDiv.load())
                        + "  ch " + (eng.midiChannel.load() == 0 ? juce::String ("OMNI") : juce::String (eng.midiChannel.load())),
                    kSeq2.r.getX() + 70, kSeq2.r.getY() + 5, kSeq2.r.getWidth() - 78, 16, juce::Justification::centredRight);

        // status lamps
        auto lamp = [&] (int x, const char* t, bool on, juce::Colour c)
        {
            g.setColour (on ? c : c.withMultipliedBrightness (0.2f));
            g.fillEllipse ((float) x, 12.0f, 8.0f, 8.0f);
            g.setColour (pal::silkDim);
            g.setFont (font (9.5f, true));
            g.drawText (t, x + 12, 8, 60, 16, juce::Justification::centredLeft);
        };
        lamp (kW - 360, "RUN", eng.isRunning(), pal::out);
        lamp (kW - 300, "CLK", eng.clockLedLevel() > 0, pal::mixer);
        lamp (kW - 240, "MIDI CLK", eng.midiClockActive(), pal::vcf);

        // little notes in the free cells
        g.setColour (pal::silkDim);
        g.setFont (font (9.5f));
        g.drawFittedText ("sine VCO  /  triangle MOD VCO\nthru-zero FM  -  ring mod  -  noise",
                          kOsc.r.getX() + 90, kOsc.r.getY() + 30 + 176 + 18, 138, 40, juce::Justification::topLeft, 3, 1.0f);
        g.drawFittedText ("SEQ amounts are post\nCV RANGE + quantizer", kVcw.r.getX() + 8, kVcw.r.getY() + 30 + 176 + 18,
                          140, 30, juce::Justification::topLeft, 2, 1.0f);
        g.drawFittedText ("EG1/CV AMT attenuverts EG1\nor an external CV in the jack", kVcf.r.getX() + 76, kVcf.r.getY() + 30 + 176 + 12,
                          76, 54, juce::Justification::topLeft, 4, 1.0f);
    }

private:
    // ------------------------------------------------------------------ helpers
    static void drawSection (juce::Graphics& g, const Section& s)
    {
        auto r = s.r.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0, 2), 8.0f);
        g.setColour (pal::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (pal::panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
        g.setColour (s.col);
        g.fillRoundedRectangle (r.getX() + 12, r.getY() + 10, 14.0f, 3.0f, 1.5f);
        g.setColour (pal::silk);
        g.setFont (font (11.5f, true));
        g.drawText (s.title, (int) r.getX() + 32, (int) r.getY() + 4, (int) r.getWidth() - 40, 16, juce::Justification::centredLeft);
    }

    void knob (juce::AudioProcessorValueTreeState& a, int pid, const char* label, KnobWidget::Kind k,
               const Section& s, int col, int row)
    {
        auto w = std::make_unique<KnobWidget> (a, pid, label, k, s.col);
        w->setBounds (s.r.getX() + col * 78, s.r.getY() + 30 + row * 88, 78, 86);
        addAndMakeVisible (*w);
        knobs.push_back (std::move (w));
    }

    void pad (int id, const char* text, juce::Colour c, int x, int y)
    {
        auto b = std::make_unique<PadButton> (eng, id, text, c);
        b->setBounds (x, y, 86, 50);
        addAndMakeVisible (*b);
        pads.push_back (std::move (b));
    }

    void seqPanel (juce::AudioProcessorValueTreeState& a, const Section& s, int idx,
                   int len, int shift, int flip, int corrupt, int range)
    {
        auto leds = std::make_unique<LedRow> (eng, idx);
        leds->setBounds (s.r.getX() + 14, s.r.getY() + 28, 272, 30);
        addAndMakeVisible (*leds);
        ledRows.push_back (std::move (leds));

        const int by = s.r.getY() + 68;
        pad (len,   "LENGTH",    s.col, s.r.getX() + 12,  by);
        pad (shift, "BIT SHIFT", s.col, s.r.getX() + 106, by);
        pad (flip,  "BIT FLIP",  s.col, s.r.getX() + 200, by);

        auto k1 = std::make_unique<KnobWidget> (a, corrupt, "CORRUPT", KnobWidget::Normal, s.col);
        k1->setBounds (s.r.getX() + 36, s.r.getY() + 134, 92, 100);
        addAndMakeVisible (*k1);
        knobs.push_back (std::move (k1));
        auto k2 = std::make_unique<KnobWidget> (a, range, idx == 0 ? "SEQ1 CV RANGE" : "SEQ2 CV RANGE",
                                               KnobWidget::Normal, s.col);
        k2->setBounds (s.r.getX() + 172, s.r.getY() + 134, 92, 100);
        addAndMakeVisible (*k2);
        knobs.push_back (std::move (k2));
    }

    void timerCallback() override
    {
        for (auto& l : ledRows) l->repaint();
        for (auto& p : pads) p->repaint();
        bay.repaint();
        repaint (0, 0, kW, 34);
        repaint (kSeq1.r.getX(), kSeq1.r.getY(), kSeq1.r.getWidth(), 24);
        repaint (kSeq2.r.getX(), kSeq2.r.getY(), kSeq2.r.getWidth(), 24);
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
            divs.addItem (300 + d, juce::String (d) + (d == 6 ? "   (16th notes)" : d == 12 ? "   (8th notes)" : d == 24 ? "" : ""),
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
    std::vector<std::unique_ptr<PadButton>> pads;
    std::vector<std::unique_ptr<LedRow>> ledRows;
    std::unique_ptr<OrderSwitch> order;
    PatchBayView bay;
    juce::TextButton setup;
};

// ============================================================================================
MazeEditor::MazeEditor (MazeProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);

    setResizable (true, true);
    setResizeLimits (640, 300, 2560, 1200);
    getConstrainer()->setFixedAspectRatio ((double) kW / (double) kH);
    setSize (juce::jlimit (640, 2560, p.editorWidth), juce::jlimit (300, 1200, p.editorHeight));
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

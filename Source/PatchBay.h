#pragma once
#include <JuceHeader.h>

namespace maze
{
// ---------------------------------------------------------------------------
// 32-point virtual patch bay: 12 outputs x 20 inputs, same labels and
// normalled connections as the reference hardware. Connections are stored in
// a ValueTree child ("mazePatch") so they persist with the session.
// ---------------------------------------------------------------------------
namespace patch
{
enum OutId
{
    outVCA = 0, outMVCO, outNoise, outMixer, outEG1, outEG2,
    outUMix, outSeq1CV, outSeq1Trig, outSeq2CV, outSeq2Trig, outClock,
    numOuts = 12
};

enum InId
{
    inVcoPitch = 0, inMVcoSync, inMVcoPitch, inBlend,
    inVcwIn, inVcwFold, inVcwVca, inVcfIn, inCutoff, inVcfVca,
    inUMix1, inUMix2, inEg2Trig, inClock1, inBitFlip1, inClock2,
    inBitFlip2, inMidi, inTrigger, inReset,
    numIns = 20
};

static const char* const outNames[numOuts] =
{
    "VCA", "M VCO", "NOISE", "MIXER", "EG1", "EG2",
    "U MIX 1+2", "SEQ1 CV", "SEQ1 TRIG", "SEQ2 CV", "SEQ2 TRIG", "CLOCK"
};

static const char* const inNames[numIns] =
{
    "VCO 1V/OCT", "M VCO SYNC", "M VCO 1V/OCT", "BLEND",
    "VCW IN", "VCW FOLD", "VCW VCA CV", "VCF IN", "CUTOFF", "VCF VCA CV",
    "U MIX 1 (RING)", "U MIX 2", "EG2 TRIG", "CLOCK 1", "BIT FLIP 1",
    "CLOCK 2", "BIT FLIP 2", "MIDI", "TRIGGER", "RESET"
};
} // namespace patch

class PatchBay
{
public:
    bool isConnected (int outId, int inId) const
    {
        return map[(size_t) outId][(size_t) inId];
    }

    void setConnected (int outId, int inId, bool c)
    {
        map[(size_t) outId][(size_t) inId] = c;
    }

    void toggle (int outId, int inId)
    {
        setConnected (outId, inId, ! isConnected (outId, inId));
    }

    void clear()
    {
        for (auto& row : map)
            row.fill (false);
    }

    bool inputPatched (int inId) const
    {
        for (size_t o = 0; o < (size_t) patch::numOuts; ++o)
            if (map[o][(size_t) inId])
                return true;
        return false;
    }

    int connectionCount() const
    {
        int n = 0;
        for (auto& row : map)
            for (bool c : row)
                if (c) ++n;
        return n;
    }

    // ---- persistence ----
    juce::ValueTree saveTo (const juce::ValueTree& parent) const
    {
        juce::ValueTree pt ("mazePatch");
        juce::String s;
        for (size_t o = 0; o < (size_t) patch::numOuts; ++o)
            for (size_t i = 0; i < (size_t) patch::numIns; ++i)
                if (map[o][i])
                    s << (int) o << ":" << (int) i << ";";
        pt.setProperty ("conns", s, nullptr);
        parent.appendChild (pt, nullptr);
        return pt;
    }

    void writeTo (juce::ValueTree& parent) const
    {
        parent.removeChild (parent.getChildWithName ("mazePatch"), nullptr);
        saveTo (parent);
    }

    void loadFrom (const juce::ValueTree& state)
    {
        clear();
        auto pt = state.getChildWithName ("mazePatch");
        if (! pt.isValid())
            return;
        auto tokens = juce::StringArray::fromTokens (pt["conns"].toString(), ";", "");
        for (auto& t : tokens)
        {
            auto pair = juce::StringArray::fromTokens (t, ":", "");
            if (pair.size() == 2)
                setConnected (pair[0].getIntValue(), pair[1].getIntValue(), true);
        }
    }

private:
    std::array<std::array<bool, (size_t) patch::numIns>, (size_t) patch::numOuts> map {};
};
} // namespace maze

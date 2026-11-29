#include "Theory.h"
#include <algorithm>
#include <cmath>

namespace Theory
{
static const char* kNames[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

juce::String pitchName (int pc) { return kNames[((pc % 12) + 12) % 12]; }
juce::String Chord::name() const { return pitchName (rootPc) + suffix; }

static std::vector<int> intervalsFor (const juce::String& s)
{
    if (s == "m")    return { 0, 3, 7 };
    if (s == "dim")  return { 0, 3, 6 };
    if (s == "maj7") return { 0, 4, 7, 11 };
    if (s == "m7")   return { 0, 3, 7, 10 };
    if (s == "7")    return { 0, 4, 7, 10 };
    if (s == "m7b5") return { 0, 3, 6, 10 };
    return { 0, 4, 7 };
}

Chord makeChord (int root, const juce::String& suffix, const juce::String& degree, bool color)
{
    Chord c;
    c.rootPc = ((root % 12) + 12) % 12;
    c.suffix = suffix;
    c.intervals = intervalsFor (suffix);
    c.degree = degree;
    c.isColor = color;
    return c;
}

std::vector<Chord> palette (int tonic, bool minor, bool seventh, bool ampliada)
{
    static const int majSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int minSteps[7] = { 0, 2, 3, 5, 7, 8, 10 };
    static const char* majTri[7] = { "", "m", "m", "", "", "m", "dim" };
    static const char* majSev[7] = { "maj7", "m7", "m7", "maj7", "7", "m7", "m7b5" };
    // En menor el V es mayor (armónico) y cuenta como Armonía Clásica
    static const char* minTri[7] = { "m", "dim", "", "m", "", "", "" };
    static const char* minSev[7] = { "m7", "m7b5", "maj7", "m7", "7", "maj7", "7" };
    static const char* majDeg[7] = { "I", "ii", "iii", "IV", "V", "vi", "vii°" };
    static const char* minDeg[7] = { "i", "ii°", "III", "iv", "V", "VI", "VII" };

    std::vector<Chord> out;
    for (int i = 0; i < 7; ++i)
    {
        const int root = tonic + (minor ? minSteps[i] : majSteps[i]);
        const char* suf = seventh ? (minor ? minSev[i] : majSev[i])
                                  : (minor ? minTri[i] : majTri[i]);
        out.push_back (makeChord (root, suf, utf (minor ? minDeg[i] : majDeg[i]), false));
    }

    if (ampliada)
    {
        struct Col { int off; const char* suf; const char* deg; };
        static const Col majCol[] = { { 3, "", "bIII" }, { 5, "m", "iv" }, { 8, "", "bVI" },
                                      { 10, "", "bVII" }, { 2, "7", "V/V" }, { 4, "7", "V/vi" },
                                      { 1, "", "bII" } };
        static const Col minCol[] = { { 5, "", "IV" }, { 1, "", "bII" }, { 0, "7", "V/iv" },
                                      { 2, "7", "V/V" }, { 11, "dim", "vii°" } };

        auto add = [&] (const Col& c)
        {
            juce::String suf (c.suf);
            if (seventh && suf.isEmpty()) suf = "maj7";
            if (seventh && suf == "m")    suf = "m7";
            out.push_back (makeChord (tonic + c.off, suf, utf (c.deg), true));
        };

        if (minor) for (auto& c : minCol) add (c);
        else       for (auto& c : majCol) add (c);
    }
    return out;
}

std::vector<int> voiceChord (const Chord& c, const std::vector<int>* prev)
{
    const int lo = 48, hi = 72;   // C3 .. C5
    std::vector<int> pcs;
    for (int i : c.intervals) pcs.push_back ((c.rootPc + i) % 12);
    const int n = (int) pcs.size();

    auto avg = [] (const std::vector<int>& v)
    {
        double s = 0; for (int x : v) s += x;
        return v.empty() ? 0.0 : s / (double) v.size();
    };

    std::vector<int> best;
    double bestCost = 1e9;

    for (int inv = 0; inv < n; ++inv)
        for (int start = lo; start <= hi; ++start)
        {
            if (start % 12 != pcs[(size_t) inv]) continue;

            std::vector<int> notes { start };
            int cur = start;
            for (int k = 1; k < n; ++k)
            {
                const int pc = pcs[(size_t) ((inv + k) % n)];
                int next = cur + 1;
                while (next % 12 != pc) ++next;
                notes.push_back (next);
                cur = next;
            }
            if (notes.back() > hi) continue;

            double cost;
            if (prev != nullptr && ! prev->empty())
            {
                cost = std::abs (avg (notes) - avg (*prev)) * 2.0 + inv * 0.5;
                const size_t m = std::min (notes.size(), prev->size());
                for (size_t i = 0; i < m; ++i) cost += std::abs (notes[i] - (*prev)[i]);
            }
            else
            {
                cost = std::abs (avg (notes) - 60.0) + inv * 3.0;
            }

            if (cost < bestCost) { bestCost = cost; best = notes; }
        }

    if (best.empty())
        for (int i : c.intervals) best.push_back (48 + c.rootPc + i);
    return best;
}
}

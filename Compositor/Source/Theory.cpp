#include "Theory.h"
#include <algorithm>
#include <cmath>

namespace Theory
{
static const char* kNames[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

juce::String pitchName (int pc) { return kNames[((pc % 12) + 12) % 12]; }
juce::String noteName (int midi) { return pitchName (midi % 12) + juce::String (midi / 12 - 1); }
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
    static const char* minTri[7] = { "m", "dim", "", "m", "", "", "" };   // V mayor (armónico) cuenta como Clásica
    static const char* minSev[7] = { "m7", "m7b5", "maj7", "m7", "7", "maj7", "7" };
    static const char* majDeg[7] = { "I", "ii", "iii", "IV", "V", "vi", "vii°" };
    static const char* minDeg[7] = { "i", "ii°", "III", "iv", "V", "VI", "VII" };

    std::vector<Chord> out;
    for (int i = 0; i < 7; ++i)
    {
        const int root = tonic + (minor ? minSteps[i] : majSteps[i]);
        const char* suf = seventh ? (minor ? minSev[i] : majSev[i]) : (minor ? minTri[i] : majTri[i]);
        out.push_back (makeChord (root, suf, utf (minor ? minDeg[i] : majDeg[i]), false));
    }

    if (ampliada)
    {
        struct Col { int off; const char* suf; const char* deg; };
        static const Col majCol[] = { { 3, "", "bIII" }, { 5, "m", "iv" }, { 8, "", "bVI" }, { 10, "", "bVII" },
                                      { 2, "7", "V/V" }, { 4, "7", "V/vi" }, { 1, "", "bII" } };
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

// ---------------- voces ----------------
static std::vector<int> pcsOf (const Chord& c)
{
    std::vector<int> pcs;
    for (int i : c.intervals) pcs.push_back ((c.rootPc + i) % 12);
    return pcs;
}

std::vector<int> voiceManual (const Chord& c, int inversion, int octave)
{
    const auto pcs = pcsOf (c);
    const int n = (int) pcs.size();
    const int inv = juce::jlimit (0, n - 1, inversion);
    int cur = 48 + pcs[(size_t) inv];
    std::vector<int> notes { cur };
    for (int k = 1; k < n; ++k)
    {
        const int pc = pcs[(size_t) ((inv + k) % n)];
        int next = cur + 1;
        while (next % 12 != pc) ++next;
        notes.push_back (next);
        cur = next;
    }
    for (auto& x : notes) x += 12 * octave;
    return notes;
}

std::vector<int> voiceAuto (const Chord& c, const std::vector<int>* prev)
{
    const int lo = 48, hi = 72;
    const auto pcs = pcsOf (c);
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
            else cost = std::abs (avg (notes) - 60.0) + inv * 3.0;

            if (cost < bestCost) { bestCost = cost; best = notes; }
        }
    return best.empty() ? voiceManual (c, 0, 0) : best;
}

int inversionOf (const Chord& c, const std::vector<int>& notes)
{
    if (notes.empty()) return 0;
    const int low = *std::min_element (notes.begin(), notes.end());
    const int rel = ((low % 12) - c.rootPc + 12) % 12;
    for (size_t k = 0; k < c.intervals.size(); ++k)
        if (c.intervals[k] % 12 == rel) return (int) k;
    return 0;
}

bool identify (const std::vector<int>& notes, int tonic, bool minor, Chord& out)
{
    if (notes.size() < 3) return false;
    std::vector<int> set (12, 0);
    for (int n : notes) set[(size_t) (n % 12)] = 1;
    const int low = *std::min_element (notes.begin(), notes.end()) % 12;

    std::vector<int> roots { low };
    for (int pc = 0; pc < 12; ++pc) if (set[(size_t) pc] && pc != low) roots.push_back (pc);

    static const char* sufs[] = { "", "m", "dim", "maj7", "m7", "7", "m7b5" };
    for (int root : roots)
        for (auto* suf : sufs)
        {
            std::vector<int> mask (12, 0);
            for (int i : intervalsFor (suf)) mask[(size_t) ((root + i) % 12)] = 1;
            if (mask != set) continue;

            juce::String degree ("~");
            bool color = false;
            for (bool sev : { false, true })
                for (auto& c : palette (tonic, minor, sev, true))
                    if (c.rootPc == root && c.suffix == suf) { degree = c.degree; color = c.isColor; }
            out = makeChord (root, suf, degree, color);
            return true;
        }
    return false;
}

Chord withSeventh (const Chord& c, bool on)
{
    juce::String s = c.suffix;
    if (on)
    {
        if (s.isEmpty()) s = (c.degree == "V" || c.degree.startsWith ("V/")) ? "7" : "maj7";
        else if (s == "m") s = "m7";
        else if (s == "dim") s = "m7b5";
    }
    else
    {
        if (s == "maj7" || s == "7") s = "";
        else if (s == "m7") s = "m";
        else if (s == "m7b5") s = "dim";
    }
    return makeChord (c.rootPc, s, c.degree, c.isColor);
}

Chord autoSeventhOne (const Chord& c)
{
    if (c.intervals.size() > 3 || c.isColor) return c;
    const auto& d = c.degree;
    if (d == "V" || d == "ii" || d == utf ("ii°") || d == "vi" || d == "iv") return withSeventh (c, true);
    return c;
}

// ---------------- función armónica ----------------
int functionOf (const juce::String& d)
{
    if (d.startsWith ("V/")) return 2;
    if (d == "V" || d == utf ("vii°") || d == "VII" || d == "bVII") return 2;
    if (d == "ii" || d == utf ("ii°") || d == "IV" || d == "iv" || d == "bII") return 1;
    return 0;
}

juce::String functionName (int f)
{
    return f == 0 ? utf ("Tónica") : (f == 1 ? juce::String ("Predominante") : juce::String ("Dominante"));
}

static int commonTones (const Chord& a, const Chord& b)
{
    int n = 0;
    for (int x : a.intervals)
        for (int y : b.intervals)
            if ((a.rootPc + x) % 12 == (b.rootPc + y) % 12) ++n;
    return n;
}

std::vector<Chord> rankAlternatives (const std::vector<Chord>& pal, const Chord* prev, const Chord& cur,
                                     const Chord* next, juce::StringArray* reasons)
{
    struct S { Chord c; double score; juce::String why; };
    std::vector<S> v;
    const int fc = functionOf (cur.degree);

    auto trans = [] (int a, int b)
    {
        if (a == b) return 0.0;
        if ((a == 0 && b == 1) || (a == 1 && b == 2) || (a == 2 && b == 0)) return 2.0;
        if (a == 0 && b == 2) return 1.0;
        if (a == 1 && b == 0) return 0.5;
        return -0.5;                                  // dominante -> predominante: penalización suave
    };

    for (auto& c : pal)
    {
        if (c.rootPc == cur.rootPc && c.suffix == cur.suffix) continue;
        const int f = functionOf (c.degree);
        double s = 0.0;
        juce::String why;

        if (f == fc) { s += 1.5; why = utf ("misma función que ") + cur.name() + " (" + functionName (f) + ")"; }
        if (prev) { s += trans (functionOf (prev->degree), f); s += 0.3 * commonTones (*prev, c); }
        if (next) { s += trans (f, functionOf (next->degree)); s += 0.3 * commonTones (c, *next); }

        if (c.isColor)
        {
            s -= 0.5;
            why = utf ("acorde de color (") + c.degree + ")";
            if (next && c.suffix == "7" && (c.rootPc + 5) % 12 == next->rootPc)
            {
                s += 2.5;
                why = "dominante secundario: resuelve a " + next->name();
            }
        }
        if (why.isEmpty()) why = functionName (f) + utf (", transición suave");
        v.push_back ({ c, s, why });
    }

    std::stable_sort (v.begin(), v.end(), [] (const S& a, const S& b) { return a.score > b.score; });

    std::vector<Chord> out;
    if (reasons) reasons->clear();
    for (auto& x : v) { out.push_back (x.c); if (reasons) reasons->add (x.why); }
    return out;
}

// ---------------- sugerencias ----------------
static void autoSevenths (std::vector<Chord>& v)
{
    for (auto& c : v) c = autoSeventhOne (c);
}

std::vector<Suggestion> suggest (const Section& sec, const std::vector<Chord>* base, int similarity,
                                 int round, int count)
{
    const bool seventh = sec.sevenths == 2;
    const auto pal = palette (sec.tonic, sec.minor, seventh, sec.ampliada);
    const int N = juce::jmax (1, count);
    std::vector<Suggestion> out;

    auto finish = [&] (Suggestion s)
    {
        if (sec.sevenths == 1) autoSevenths (s.chords);
        out.push_back (s);
    };

    if (base != nullptr && ! base->empty())
    {
        const int M = (int) base->size();
        const double frac[3] = { 0.25, 0.5, 0.75 };
        const double mult = similarity == 2 ? 0.5 : (similarity == 1 ? 1.0 : 1.5);
        const char* tags[3] = { "A · Suave", "B · Media", "C · Atrevida" };

        for (int v = 0; v < 3; ++v)
        {
            Suggestion s;
            s.label = utf (tags[v]);
            s.chords = *base;
            const int k = juce::jlimit (1, M, (int) std::round (M * frac[v] * mult));
            const int start = (round * (v + 1) + v * 2) % M;
            for (int j = 0; j < k; ++j)
            {
                const int pos = (start + j) % M;
                const Chord* prev = pos > 0 ? &s.chords[(size_t) pos - 1] : nullptr;
                const Chord* next = pos + 1 < M ? &s.chords[(size_t) pos + 1] : nullptr;
                auto ranked = rankAlternatives (pal, prev, s.chords[(size_t) pos], next, nullptr);
                if (ranked.empty()) continue;
                int pick = (round + j) % juce::jmin (3, (int) ranked.size());
                if (v == 2)
                    for (size_t r = 0; r < ranked.size(); ++r)
                        if (ranked[r].isColor) { pick = (int) r; break; }
                s.chords[(size_t) pos] = ranked[(size_t) pick];
            }
            finish (s);
        }
        return out;
    }

    using T = std::vector<int>;
    static const std::vector<T> majA = { { 0, 4, 5, 3 }, { 0, 5, 3, 4 }, { 0, 3, 4, 0 }, { 0, 3, 5, 4 } };
    static const std::vector<T> majB = { { 5, 3, 0, 4 }, { 5, 1, 4, 0 }, { 0, 2, 5, 3 }, { 5, 4, 3, 0 } };
    static const std::vector<T> majC = { { 2, 5, 1, 4 }, { 0, 2, 3, 4 }, { 3, 4, 2, 5 }, { 6, 2, 5, 1 } };
    static const std::vector<T> majCx = { { 0, 12, 5, 3 }, { 5, 11, 4, 0 }, { 0, 10, 3, 0 }, { 3, 8, 0, 4 } };
    static const std::vector<T> minA = { { 0, 5, 2, 6 }, { 0, 3, 4, 0 }, { 0, 6, 5, 4 }, { 0, 3, 6, 2 } };
    static const std::vector<T> minB = { { 5, 2, 6, 0 }, { 0, 3, 5, 4 }, { 0, 2, 6, 5 }, { 5, 6, 0, 4 } };
    static const std::vector<T> minC = { { 2, 5, 3, 4 }, { 0, 2, 3, 6 }, { 3, 6, 2, 5 }, { 5, 3, 4, 0 } };
    static const std::vector<T> minCx = { { 0, 9, 3, 4 }, { 0, 10, 4, 0 }, { 0, 7, 0, 4 }, { 5, 8, 4, 0 } };

    const std::vector<T>* sets[3];
    if (sec.minor) { sets[0] = &minA; sets[1] = &minB; sets[2] = sec.ampliada ? &minCx : &minC; }
    else           { sets[0] = &majA; sets[1] = &majB; sets[2] = sec.ampliada ? &majCx : &majC; }
    const char* tags[3] = { "A · Segura", "B · Emotiva", "C · Atrevida" };

    for (int p = 0; p < 3; ++p)
    {
        Suggestion s;
        s.label = utf (tags[p]);
        const auto& list = *sets[p];
        const int idx = (round + p) % (int) list.size();
        for (int i = 0; i < N; ++i)
        {
            const auto& tpl = list[(size_t) ((idx + (i / 4) % 2) % (int) list.size())];
            int tok = tpl[(size_t) (i % 4)];
            if (tok >= (int) pal.size()) tok %= 7;
            s.chords.push_back (pal[(size_t) tok]);
        }
        finish (s);
    }
    return out;
}
}

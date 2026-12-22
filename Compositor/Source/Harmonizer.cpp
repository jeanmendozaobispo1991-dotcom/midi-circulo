#include "Harmonizer.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace Harmonizer
{
using Theory::MelNote;
using Theory::utf;

static constexpr double kEps = 1.0e-4;
static constexpr int kMinNote = 24, kMaxNote = 108;

static int pc (int n) { return ((n % 12) + 12) % 12; }
static int floorDiv (int a, int b) { return (int) std::floor ((double) a / (double) b); }

juce::String modeName (Mode m)
{
    switch (m)
    {
        case Mode::ThirdsUp:   return "Terceras arriba";
        case Mode::ThirdsDown: return "Terceras abajo";
        case Mode::SixthsUp:   return "Sextas arriba";
        case Mode::SixthsDown: return "Sextas abajo";
    }
    return {};
}

static int stepsOf (Mode m)
{
    switch (m)
    {
        case Mode::ThirdsUp:   return 2;
        case Mode::ThirdsDown: return -2;
        case Mode::SixthsUp:   return 5;
        case Mode::SixthsDown: return -5;
    }
    return 2;
}

static bool isUp (Mode m) { return stepsOf (m) > 0; }
static bool isThirds (Mode m) { return std::abs (stepsOf (m)) == 2; }
static juce::String intervalLabel (Mode m) { return isThirds (m) ? utf ("3ª") : utf ("6ª"); }

// ---------- Escala ----------

using Scale = std::array<int, 7>;   // semitonos de cada grado sobre la tónica, ordenados

static Scale baseScale (bool minor)
{
    if (minor) return { 0, 2, 3, 5, 7, 8, 10 };   // menor natural
    return { 0, 2, 4, 5, 7, 9, 11 };
}

// La escala adopta las alteraciones del acorde que suena. Cada nota del acorde
// que no está en la escala sustituye a un grado vecino que el acorde no contiene:
//  - acordes prestados (bII, bIII, bVI, bVII, iv en mayor): grado rebajado
//    (Ab en C sustituye a A);
//  - el resto (V y vii° en menor, dominantes secundarias, IV en menor):
//    grado elevado (G# en La menor sustituye a G: sensible de la menor armónica).
static Scale scaleFor (const Scale& base, int tonic, const std::set<int>* chordPcs, bool lowered)
{
    Scale s = base;
    if (chordPcs == nullptr) return s;
    for (int cp : *chordPcs)
    {
        const int rel = pc (cp - tonic);
        if (std::find (base.begin(), base.end(), rel) != base.end()) continue;
        const int order[2] = { lowered ? +1 : -1, lowered ? -1 : +1 };   // grado vecino a sustituir
        for (int o : order)
        {
            const int neighbour = pc (rel + o);
            auto it = std::find (base.begin(), base.end(), neighbour);
            if (it == base.end()) continue;
            if (chordPcs->count (pc (tonic + neighbour))) continue;   // el acorde conserva ese grado
            const size_t d = (size_t) (it - base.begin());
            if (s[d] != base[d]) continue;                            // ya alterado
            if (base[d] - o < 0 || base[d] - o > 11) continue;        // nunca se altera la tónica
            s[d] = base[d] - o;
            break;
        }
    }
    return s;
}

// Mueve una nota los grados indicados dentro de la escala (con vuelta de octava).
// Una nota fuera de la escala se mueve desde el grado inferior conservando su alteración.
static int diatonicShift (int note, int tonic, const Scale& sc, int steps)
{
    const int fromTonic = note - tonic;
    const int octave = floorDiv (fromTonic, 12);
    const int within = pc (fromTonic);
    // Grado de la escala igual o inmediatamente inferior a la nota.
    int degree = 0, best = -1, bestVal = -100;
    for (int d = 0; d < 7; ++d)
    {
        const int v = sc[(size_t) d];
        if (v <= within && v > bestVal) { best = d; bestVal = v; }
    }
    if (best >= 0) degree = best;
    const int alteration = within - sc[(size_t) degree];
    const int targetAbs = octave * 7 + degree + steps;
    const int tOct = floorDiv (targetAbs, 7);
    const int tDeg = ((targetAbs % 7) + 7) % 7;
    return tonic + tOct * 12 + sc[(size_t) tDeg] + alteration;
}

// ---------- Acordes ----------

struct ChordWin
{
    double start = 0, end = 0;
    std::set<int> pcs;
    int root = 0;
    bool lowered = false;    // acorde prestado con grados rebajados
    juce::String name;
};

static std::vector<ChordWin> readChords (const Theory::Section& sec)
{
    std::vector<ChordWin> out;
    for (auto& it : sec.items)
    {
        ChordWin w;
        w.start = it.start;
        w.end = it.start + it.beats;
        w.root = it.chord.rootPc;
        if (it.custom && ! it.notes.empty())
            for (int n : it.notes) w.pcs.insert (pc (n));
        else
            for (int iv : it.chord.intervals) w.pcs.insert (pc (it.chord.rootPc + iv));
        w.name = it.chord.name() + " (" + it.chord.degree + ")";
        const auto& d = it.chord.degree;
        w.lowered = d.startsWith ("b") || (! sec.minor && d == "iv");
        out.push_back (w);
    }
    std::sort (out.begin(), out.end(), [] (const ChordWin& a, const ChordWin& b) { return a.start < b.start; });
    return out;
}

static const ChordWin* chordUnder (const MelNote& n, const std::vector<ChordWin>& chords)
{
    const ChordWin* best = nullptr;
    double bestOverlap = kEps;
    for (auto& c : chords)
    {
        const double ov = std::min (n.start + n.beats, c.end) - std::max (n.start, c.start);
        if (ov > bestOverlap) { bestOverlap = ov; best = &c; }
    }
    return best;
}

// ---------- Métrica ----------

static bool isStrongBeat (double start, double beatsPerBar)
{
    const double bpb = beatsPerBar > 0 ? beatsPerBar : 4.0;
    double pos = std::fmod (start, bpb);
    if (pos < 0) pos += bpb;
    auto near = [] (double a, double b) { return std::abs (a - b) < 1.0e-3; };
    if (near (pos, 0.0) || near (pos, bpb)) return true;
    const int whole = (int) std::round (bpb);
    if (near (bpb, (double) whole) && whole % 2 == 0 && whole >= 4) return near (pos, bpb / 2.0);
    return false;
}

// ---------- Clasificación ----------

enum class Role { ChordTone, Passing, Neighbor, Appoggiatura, Anticipation, Other, NoChord };

static juce::String roleName (Role r)
{
    switch (r)
    {
        case Role::ChordTone:    return "nota real";
        case Role::Passing:      return "nota de paso";
        case Role::Neighbor:     return "bordadura";
        case Role::Appoggiatura: return "apoyatura";
        case Role::Anticipation: return utf ("anticipación");
        case Role::Other:        return utf ("nota extraña");
        case Role::NoChord:      return "sin acorde";
    }
    return {};
}

static Role classify (size_t i, const std::vector<MelNote>& mel, const std::vector<const ChordWin*>& chords,
                      double bpb)
{
    const ChordWin* c = chords[i];
    if (c == nullptr) return Role::NoChord;
    const auto& n = mel[i];
    if (c->pcs.count (pc (n.note))) return Role::ChordTone;

    const bool hasPrev = i > 0, hasNext = i + 1 < mel.size();
    const int in = hasPrev ? n.note - mel[i - 1].note : 0;
    const int out = hasNext ? mel[i + 1].note - n.note : 0;
    const bool stepIn = hasPrev && std::abs (in) >= 1 && std::abs (in) <= 2;
    const bool stepOut = hasNext && std::abs (out) >= 1 && std::abs (out) <= 2;

    if (hasNext && out == 0)
    {
        const ChordWin* nc = chords[i + 1];
        if (nc != nullptr && nc != c && nc->pcs.count (pc (mel[i + 1].note))) return Role::Anticipation;
    }
    if (stepIn && stepOut) return ((in > 0) == (out > 0)) ? Role::Passing : Role::Neighbor;
    if (isStrongBeat (n.start, bpb) && stepOut) return Role::Appoggiatura;
    return Role::Other;
}

// ---------- Conducción de voces ----------

static int simpleInterval (int a, int b) { return std::abs (a - b) % 12; }
static bool isPerfect (int iv) { return iv == 0 || iv == 7; }
static bool isDissonant (int iv) { return iv == 1 || iv == 2 || iv == 6 || iv == 10 || iv == 11; }
static bool isConsonantChoice (int iv) { return iv == 3 || iv == 4 || iv == 5 || iv == 7 || iv == 8 || iv == 9; }
static bool isImperfect (int iv) { return iv == 3 || iv == 4 || iv == 8 || iv == 9; }

struct Prev { int mel = 0, voice = 0; bool valid = false; };

static bool violatesRules (int mel, int cand, const Prev& prev, bool strong, Mode mode)
{
    if (isUp (mode) && cand <= mel) return true;
    if (! isUp (mode) && cand >= mel) return true;
    if (std::abs (cand - mel) > (isThirds (mode) ? 9 : 12)) return true;

    const int iv = simpleInterval (mel, cand);
    if (iv == 0) return true;                          // unísono u 8ª
    if (strong && isDissonant (iv)) return true;       // disonancia en tiempo fuerte

    if (prev.valid)
    {
        const int pIv = simpleInterval (prev.mel, prev.voice);
        const int mMove = mel - prev.mel, vMove = cand - prev.voice;
        if (isPerfect (iv) && pIv == iv && mMove != 0 && vMove != 0 && ((mMove > 0) == (vMove > 0)))
            return true;                               // 5ª u 8ª paralelas
        if (std::abs (vMove) > 9) return true;         // salto mayor de una 6ª
    }
    return false;
}

// ---------- Armonización ----------

std::vector<Result> harmonize (const Theory::Section& sec, const std::vector<MelNote>& melodyIn, Mode mode,
                               double bpb)
{
    std::vector<Result> results;
    if (melodyIn.empty()) return results;

    std::vector<MelNote> mel (melodyIn);
    std::sort (mel.begin(), mel.end(), [] (const MelNote& a, const MelNote& b)
               { return a.start != b.start ? a.start < b.start : a.note < b.note; });

    const int tonic = pc (sec.tonic);
    const Scale base = baseScale (sec.minor);
    const int leading = pc (tonic + 11);                 // sensible (también en menor armónica)
    const auto chords = readChords (sec);

    std::vector<const ChordWin*> cpn;
    for (auto& n : mel) cpn.push_back (chordUnder (n, chords));

    Prev prev;
    const ChordWin* prevChord = nullptr;
    const int steps = stepsOf (mode);

    for (size_t i = 0; i < mel.size(); ++i)
    {
        const auto& n = mel[i];
        const ChordWin* c = cpn[i];
        const Role role = classify (i, mel, cpn, bpb);
        const bool strong = isStrongBeat (n.start, bpb);
        const Scale sc = scaleFor (base, tonic, c != nullptr ? &c->pcs : nullptr, c != nullptr && c->lowered);
        const int target = diatonicShift (n.note, tonic, sc, steps);

        std::vector<std::pair<int, juce::String>> cands;

        // Regla 7: resolución de la sensible (V/vii° -> I).
        if (prev.valid && c != nullptr && prevChord != nullptr && prevChord != c && pc (prev.voice) == leading
            && (prevChord->root == pc (tonic + 7) || prevChord->root == pc (tonic + 11)) && c->root == tonic)
            cands.push_back ({ prev.voice + 1, utf ("la sensible resuelve a la tónica") });

        // Notas del acorde consonantes con la melodía, ordenadas por cercanía a la 3ª/6ª.
        std::vector<int> tones;
        if (c != nullptr)
        {
            for (int p = n.note - 12; p <= n.note + 12; ++p)
                if (p != n.note && c->pcs.count (pc (p)) && isConsonantChoice (simpleInterval (n.note, p)))
                    tones.push_back (p);
            std::sort (tones.begin(), tones.end(), [&] (int a, int b)
            {
                const int da = std::abs (a - target), db = std::abs (b - target);
                if (da != db) return da < db;
                return isImperfect (simpleInterval (n.note, a)) && ! isImperfect (simpleInterval (n.note, b));
            });
        }
        auto kindOf = [&] (int p)
        {
            switch (simpleInterval (n.note, p))
            {
                case 3: case 4: return utf ("3ª");
                case 5:         return utf ("4ª");
                case 7:         return utf ("5ª");
                default:        return utf ("6ª");
            }
        };

        const bool targetIsChordTone = c != nullptr && c->pcs.count (pc (target)) > 0;
        const bool shortPassing = (role == Role::Passing || role == Role::Neighbor) && ! strong
                                  && n.beats <= 1.0 + kEps;

        if (c == nullptr)
            cands.push_back ({ target, "sin acorde: " + intervalLabel (mode) + " de la escala" });
        else if (targetIsChordTone)
            cands.push_back ({ target, intervalLabel (mode) + " de la escala, nota del acorde" });
        else if (shortPassing)
            cands.push_back ({ target, roleName (role) + " breve: " + intervalLabel (mode) + " paralela" });

        for (int p : tones)
            cands.push_back ({ p, utf ("nota del acorde más cercana a la ") + intervalLabel (mode)
                                      + " (" + kindOf (p) + ")" });

        const bool leadingInMelody = pc (n.note) == leading;
        const std::pair<int, juce::String>* chosen = nullptr;
        for (auto& cand : cands)
        {
            const int p = cand.first;
            const bool clashesWithChord = c != nullptr && ! c->pcs.count (pc (p)) && ! shortPassing;
            if (p < kMinNote || p > kMaxNote) continue;
            if (clashesWithChord) continue;
            if (leadingInMelody && pc (p) == leading) continue;   // no duplicar la sensible
            if (violatesRules (n.note, p, prev, strong, mode)) continue;
            chosen = &cand;
            break;
        }
        if (chosen == nullptr) continue;                 // ninguna cumple: silencio

        Result r;
        r.source = n;
        r.voice = { n.start, n.beats, chosen->first };
        r.role = roleName (role);
        r.chord = c != nullptr ? c->name : juce::String ("-");
        r.rule = chosen->second;
        results.push_back (r);

        prev = { n.note, chosen->first, true };
        prevChord = c;
    }
    return results;
}

// ---------- Lectura de la melodía ----------

std::vector<MelNote> readMelody (const juce::File& file, juce::String& error)
{
    std::vector<MelNote> out;
    juce::FileInputStream in (file);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in))
    {
        error = "No se pudo leer el archivo MIDI.";
        return out;
    }
    const int tpq = mf.getTimeFormat();
    if (tpq <= 0)
    {
        error = utf ("El MIDI usa tiempo SMPTE; expórtalo con tiempos musicales.");
        return out;
    }

    std::vector<MelNote> all;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*mf.getTrack (t));
        seq.updateMatchedPairs();
        for (int e = 0; e < seq.getNumEvents(); ++e)
        {
            auto* ev = seq.getEventPointer (e);
            const auto& m = ev->message;
            if (! m.isNoteOn() || m.getChannel() == 10) continue;   // sin batería
            const double s = m.getTimeStamp() / tpq;
            double end = s + 0.5;
            if (ev->noteOffObject != nullptr) end = ev->noteOffObject->message.getTimeStamp() / tpq;
            if (end - s < 1.0e-3) continue;
            all.push_back ({ s, end - s, m.getNoteNumber() });
        }
    }
    if (all.empty())
    {
        error = "El archivo no tiene notas.";
        return out;
    }

    // La melodía es la voz superior: en cada ataque se queda la nota más aguda.
    std::sort (all.begin(), all.end(), [] (const MelNote& a, const MelNote& b)
               { return std::abs (a.start - b.start) > 1.0e-3 ? a.start < b.start : a.note > b.note; });
    for (auto& n : all)
    {
        if (! out.empty() && std::abs (out.back().start - n.start) < 1.0e-3) continue;
        out.push_back (n);
    }
    // Sin superposiciones: cada nota termina cuando empieza la siguiente.
    for (size_t i = 0; i + 1 < out.size(); ++i)
        out[i].beats = std::min (out[i].beats, out[i + 1].start - out[i].start);
    return out;
}
}

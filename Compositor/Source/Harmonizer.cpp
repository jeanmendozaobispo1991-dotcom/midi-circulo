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

juce::String styleName (Style st)
{
    return st == Style::Parallel ? utf ("Paralelo (cumbia)") : utf ("Clásico");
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

// Acordes leídos de las notas de acompañamiento del MIDI importado.
// Se agrupan por pulsos: un acorde sigue mientras lo que suena sea parte de él
// (arpegios incluidos) y cambia cuando aparece una nota que no le pertenece.
static void finishWindow (ChordWin& w, const std::vector<int>& pitches, const Theory::Section& sec)
{
    Theory::Chord ch;
    if (Theory::identify (pitches, sec.tonic, sec.minor, ch))
    {
        w.root = ch.rootPc;
        w.name = ch.name() + " (" + ch.degree + ")";
        w.lowered = ch.degree.startsWith ("b") || (! sec.minor && ch.degree == "iv");
    }
    else
    {
        // Fundamental: la nota con 3ª y 5ª encima; si no hay, la más grave.
        int root = pc (*std::min_element (pitches.begin(), pitches.end()));
        for (int r : w.pcs)
        {
            const bool third = w.pcs.count (pc (r + 3)) || w.pcs.count (pc (r + 4));
            const bool fifth = w.pcs.count (pc (r + 6)) || w.pcs.count (pc (r + 7));
            if (third && fifth) { root = r; break; }
        }
        w.root = root;
        juce::StringArray names;
        for (int p : w.pcs) names.add (Theory::pitchName (p));
        w.name = names.joinIntoString ("-");
    }
}

static std::vector<ChordWin> readChordsFromNotes (const Theory::Section& sec, const std::vector<MelNote>& acc)
{
    std::vector<ChordWin> out;
    if (acc.empty()) return out;
    double endAll = 0.0;
    for (auto& n : acc) endAll = std::max (endAll, n.start + n.beats);
    const int beats = (int) std::ceil (endAll - kEps);

    ChordWin w;
    std::vector<int> pitches;
    bool open = false;
    auto close = [&]
    {
        if (open && ! w.pcs.empty()) { finishWindow (w, pitches, sec); out.push_back (w); }
        w = ChordWin();
        pitches.clear();
        open = false;
    };

    for (int b = 0; b < beats; ++b)
    {
        std::set<int> beatPcs;
        std::vector<int> beatPitches;
        for (auto& n : acc)
            if (n.start < b + 1 - kEps && n.start + n.beats > b + kEps)
            {
                beatPcs.insert (pc (n.note));
                beatPitches.push_back (n.note);
            }
        if (beatPcs.empty()) { close(); continue; }

        bool merge = false;
        if (open)
        {
            const bool subset = std::includes (w.pcs.begin(), w.pcs.end(), beatPcs.begin(), beatPcs.end());
            const bool superset = std::includes (beatPcs.begin(), beatPcs.end(), w.pcs.begin(), w.pcs.end());
            merge = subset || superset || w.pcs.size() < 3;     // aún se está formando el acorde
        }
        if (! merge) { close(); w.start = b; open = true; }
        w.pcs.insert (beatPcs.begin(), beatPcs.end());
        pitches.insert (pitches.end(), beatPitches.begin(), beatPitches.end());
        w.end = b + 1;
    }
    close();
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

static int sign (int v) { return (v > 0) - (v < 0); }

// Estilo paralelo: la 2ª voz copia el contorno de la melodía a distancia de 3ª/6ª.
static std::vector<Result> harmonizeParallel (const std::vector<MelNote>& mel, const std::vector<const ChordWin*>& cpn,
                                              const Scale& base, int tonic, Mode mode, double bpb)
{
    std::vector<int> target;
    for (size_t i = 0; i < mel.size(); ++i)
    {
        const ChordWin* c = cpn[i];
        const Scale sc = scaleFor (base, tonic, c != nullptr ? &c->pcs : nullptr, c != nullptr && c->lowered);
        target.push_back (diatonicShift (mel[i].note, tonic, sc, stepsOf (mode)));
    }

    // Candidatos por nota: la 3ª/6ª de la escala y las notas del acorde a su alrededor.
    struct Cand { int note; double cost; double total; int from; };
    std::vector<std::vector<Cand>> cands (mel.size());
    for (size_t i = 0; i < mel.size(); ++i)
    {
        const auto& n = mel[i];
        const ChordWin* c = cpn[i];
        const bool real = classify (i, mel, cpn, bpb) == Role::ChordTone;
        const bool phraseEnd = i + 1 == mel.size() || mel[i + 1].start - (n.start + n.beats) >= 1.0 - kEps;
        double weight = std::min (2.0, n.beats) * (isStrongBeat (n.start, bpb) ? 1.0 : 0.5);
        if (phraseEnd) weight = std::max (weight, 1.0) * 1.5;

        double clash = 0.0;                                       // la 3ª contra el acorde
        if (c != nullptr && ! c->pcs.count (pc (target[i])))
        {
            const bool semitone = c->pcs.count (pc (target[i] + 1)) || c->pcs.count (pc (target[i] - 1));
            clash = (real ? (semitone ? 4.0 : 1.0) : 0.3) * weight;
        }
        cands[i].push_back ({ target[i], clash, 0.0, -1 });
        if (c == nullptr) continue;
        for (int off : { 1, -1, 2, -2, 3, -3 })
        {
            const int p = target[i] + off;
            if (! c->pcs.count (pc (p)) || ! isConsonantChoice (simpleInterval (n.note, p))) continue;
            if ((p > n.note) != isUp (mode)) continue;
            cands[i].push_back ({ p, 1.2 * std::abs (off), 0.0, -1 });
        }
    }

    // Mejor línea completa (programación dinámica).
    for (size_t i = 0; i < mel.size(); ++i)
        for (auto& k : cands[i])
        {
            k.total = k.cost;
            if (i == 0) continue;
            const int mm = mel[i].note - mel[i - 1].note;
            double best = 1.0e18;
            for (size_t j = 0; j < cands[i - 1].size(); ++j)
            {
                const auto& q = cands[i - 1][j];
                const int vm = k.note - q.note;
                double t = q.total + 0.4 * std::max (0, std::abs (vm - mm) - 1);
                if (sign (vm) * sign (mm) < 0) t += 50.0;          // nunca en sentido contrario
                else if (sign (vm) != sign (mm)) t += (mm == 0 && cpn[i] != cpn[i - 1]) ? 0.5 : 3.0;
                if (t < best) { best = t; k.from = (int) j; }
            }
            k.total = best + k.cost;
        }

    std::vector<int> voice (mel.size());
    int at = 0;
    for (size_t j = 1; j < cands.back().size(); ++j)
        if (cands.back()[j].total < cands.back()[(size_t) at].total) at = (int) j;
    for (size_t i = mel.size(); i-- > 0;)
    {
        voice[i] = cands[i][(size_t) at].note;
        at = cands[i][(size_t) at].from;
    }

    std::vector<Result> results;
    for (size_t i = 0; i < mel.size(); ++i)
    {
        if (voice[i] < kMinNote || voice[i] > kMaxNote) continue;
        Result r;
        r.source = mel[i];
        r.voice = { mel[i].start, mel[i].beats, voice[i] };
        r.role = roleName (classify (i, mel, cpn, bpb));
        r.chord = cpn[i] != nullptr ? cpn[i]->name : juce::String ("-");
        r.rule = voice[i] == target[i] ? intervalLabel (mode) + " paralela de la escala"
                                       : "nota importante, manda el acorde (en vez de la " + intervalLabel (mode) + ")";
        results.push_back (r);
    }
    return results;
}

double liftStart (const std::vector<MelNote>& mel, double bpb)
{
    if (mel.empty()) return 0.0;
    double first = 1.0e18, last = 0.0;
    for (auto& n : mel) { first = std::min (first, n.start); last = std::max (last, n.start + n.beats); }
    if (last - first < 4.0 * bpb - 1.0) return first;
    const double mid = first + (last - first) * 0.5;

    double best = std::round (mid / bpb) * bpb, bestDist = (last - first) * 0.2;
    for (auto& n : mel)
    {
        double prevEnd = -1.0;
        for (auto& m : mel) if (m.start < n.start - kEps) prevEnd = std::max (prevEnd, m.start + m.beats);
        if (n.start - prevEnd < 0.5 - kEps) continue;             // no empieza frase
        if (std::abs (n.start - mid) < bestDist) { bestDist = std::abs (n.start - mid); best = n.start; }
    }
    return best;
}

std::vector<Result> harmonize (const Theory::Section& sec, const std::vector<MelNote>& melodyIn,
                               const std::vector<MelNote>& accompaniment, Mode mode, Style style, double bpb)
{
    std::vector<Result> results;
    if (melodyIn.empty()) return results;

    std::vector<MelNote> mel (melodyIn);
    std::sort (mel.begin(), mel.end(), [] (const MelNote& a, const MelNote& b)
               { return a.start != b.start ? a.start < b.start : a.note < b.note; });

    const int tonic = pc (sec.tonic);
    const Scale base = baseScale (sec.minor);
    const int leading = pc (tonic + 11);                 // sensible (también en menor armónica)
    const auto chords = accompaniment.empty() ? readChords (sec) : readChordsFromNotes (sec, accompaniment);

    std::vector<const ChordWin*> cpn;
    for (auto& n : mel) cpn.push_back (chordUnder (n, chords));

    if (style == Style::Parallel) return harmonizeParallel (mel, cpn, base, tonic, mode, bpb);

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

// ---------- Selección y resultado ----------

static bool sameTime (double a, double b) { return std::abs (a - b) < 1.0e-3; }

static bool voiceOf (const MelNote& v, const Theory::ImpNote& n)
{
    return sameTime (v.start, n.start) && (v.source < 0 || v.source == n.note);
}

static bool hasVoice (const Theory::Section& sec, const Theory::ImpNote& n)
{
    return std::any_of (sec.voice.begin(), sec.voice.end(), [&n] (const MelNote& v) { return voiceOf (v, n); });
}

std::vector<Result> apply (Theory::Section& sec, double bpb, bool entryChanged, int& silent)
{
    silent = 0;
    const bool anyMarked = std::any_of (sec.imported.begin(), sec.imported.end(), [] (auto& n) { return n.melody; });

    std::vector<Theory::ImpNote> todo;
    for (auto& n : sec.imported)
        if (anyMarked ? n.melody : (n.lead && (entryChanged || sec.voice.empty() || hasVoice (sec, n))))
            todo.push_back (n);
    if (todo.empty()) return {};

    // Contexto: la melodía ya armonizada alrededor ayuda a leer las notas de paso.
    std::vector<MelNote> chosen, melody, acc;
    for (auto& n : todo) chosen.push_back ({ n.start, n.beats, n.note });
    melody = chosen;
    for (auto& n : sec.imported)
    {
        if (! n.isMelody()) { acc.push_back ({ n.start, n.beats, n.note }); continue; }
        const bool overlaps = std::any_of (chosen.begin(), chosen.end(), [&n] (const MelNote& c)
            { return c.start < n.start + n.beats - 1.0e-3 && n.start < c.start + c.beats - 1.0e-3; });
        if (! overlaps) melody.push_back ({ n.start, n.beats, n.note });
    }

    auto results = harmonize (sec, melody, acc, (Mode) juce::jlimit (0, 3, sec.harmonyMode),
                              (Style) juce::jlimit (0, 1, sec.harmonyStyle), bpb);
    results.erase (std::remove_if (results.begin(), results.end(), [&chosen] (const Result& r)
    {
        return std::none_of (chosen.begin(), chosen.end(), [&r] (const MelNote& c)
            { return sameTime (c.start, r.source.start) && c.note == r.source.note; });
    }), results.end());
    silent = (int) chosen.size() - (int) results.size();

    sec.voice.erase (std::remove_if (sec.voice.begin(), sec.voice.end(), [&todo] (const MelNote& v)
        { return std::any_of (todo.begin(), todo.end(), [&v] (const Theory::ImpNote& n) { return voiceOf (v, n); }); }),
        sec.voice.end());

    // La subida solo vale al armonizar todo; si ya hay 2ª voz, se armoniza justo lo elegido.
    if (sec.harmonyEntry == 0 && sec.voice.empty() && (anyMarked || entryChanged))
    {
        const double from = liftStart (chosen, bpb) - 1.0e-4;
        results.erase (std::remove_if (results.begin(), results.end(),
                                       [from] (const Result& r) { return r.voice.start < from; }), results.end());
    }

    for (auto& r : results)
    {
        r.voice.source = r.source.note;
        sec.voice.push_back (r.voice);
    }
    std::sort (sec.voice.begin(), sec.voice.end(), [] (const MelNote& a, const MelNote& b) { return a.start < b.start; });

    for (auto& n : sec.imported)
        if (n.melody) { n.melody = false; n.lead = true; }
    for (auto& v : sec.voice) v.sel = false;
    return results;
}

void removeVoice (Theory::Section& sec)
{
    const bool anyMarked = std::any_of (sec.imported.begin(), sec.imported.end(), [] (auto& n) { return n.melody; });
    const bool anyVoice = std::any_of (sec.voice.begin(), sec.voice.end(), [] (auto& v) { return v.sel; });
    if (anyVoice)                                       // notas de la 2ª voz tocadas a mano: solo esas
    {
        sec.voice.erase (std::remove_if (sec.voice.begin(), sec.voice.end(), [] (const MelNote& v) { return v.sel; }), sec.voice.end());
        return;
    }
    if (! anyMarked)
    {
        sec.voice.clear();
        for (auto& n : sec.imported)                    // la melodía queda elegida, lista para empezar de nuevo
            if (n.lead) { n.lead = false; n.melody = true; }
        return;
    }
    sec.voice.erase (std::remove_if (sec.voice.begin(), sec.voice.end(), [&sec] (const MelNote& v)
        { return std::any_of (sec.imported.begin(), sec.imported.end(),
                              [&v] (const Theory::ImpNote& n) { return n.melody && voiceOf (v, n); }); }), sec.voice.end());
}

// ---------- Lectura del MIDI ----------

std::vector<Theory::ImpNote> readMidi (const juce::File& file, juce::String& error)
{
    std::vector<Theory::ImpNote> out;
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
    std::vector<Theory::ImpNote> drums;   // canal 10: batería, salvo que sea lo único que hay
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*mf.getTrack (t));
        seq.updateMatchedPairs();
        for (int e = 0; e < seq.getNumEvents(); ++e)
        {
            auto* ev = seq.getEventPointer (e);
            const auto& m = ev->message;
            if (! m.isNoteOn()) continue;
            const double st = m.getTimeStamp() / tpq;
            double end = st + 0.5;
            if (ev->noteOffObject != nullptr) end = ev->noteOffObject->message.getTimeStamp() / tpq;
            if (end - st < 1.0e-3) continue;
            Theory::ImpNote n;
            n.start = st;
            n.beats = end - st;
            n.note = m.getNoteNumber();
            (m.getChannel() == 10 ? drums : out).push_back (n);
        }
    }
    if (out.empty()) out = drums;
    std::sort (out.begin(), out.end(), [] (const Theory::ImpNote& a, const Theory::ImpNote& b)
               { return a.start != b.start ? a.start < b.start : a.note < b.note; });
    if (out.empty()) error = "El archivo no tiene notas.";
    return out;
}

void markTopVoice (std::vector<Theory::ImpNote>& notes)
{
    for (auto& n : notes) n.melody = false;
    // Es melodía la nota que, al atacar, no tiene ninguna nota más aguda sonando
    // (ni atacando a la vez ni sostenida desde antes).
    for (size_t i = 0; i < notes.size(); ++i)
    {
        bool top = true;
        const double t = notes[i].start;
        for (size_t j = 0; j < notes.size() && top; ++j)
        {
            if (i == j || notes[j].note <= notes[i].note) continue;
            const bool sounding = notes[j].start <= t + 1.0e-3 && notes[j].start + notes[j].beats > t + 1.0e-3;
            if (sounding) top = false;
        }
        notes[i].melody = top;
    }
    // Una nota sola de la voz superior que dura todo el acorde y está por debajo de
    // la melodía anterior suele ser acompañamiento: se deja como acorde si hay
    // otras notas atacando junto a ella.
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (! notes[i].melody) continue;
        int together = 0;
        for (size_t j = 0; j < notes.size(); ++j)
            if (j != i && std::abs (notes[j].start - notes[i].start) < 1.0e-3) ++together;
        if (together >= 2 && notes[i].beats >= 2.0)
        {
            // acorde largo sin melodía encima
            bool melodyAround = false;
            for (size_t j = 0; j < notes.size(); ++j)
                if (j != i && notes[j].note > notes[i].note && notes[j].start > notes[i].start + 1.0e-3
                    && notes[j].start < notes[i].start + notes[i].beats - 1.0e-3)
                    melodyAround = true;
            if (melodyAround) notes[i].melody = false;
        }
    }
}

void detectKey (const std::vector<Theory::ImpNote>& notes, int& tonic, bool& minor)
{
    if (notes.empty()) return;
    static const int majSet[] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int minSet[] = { 0, 2, 3, 5, 7, 8, 10, 11 };   // menor natural + sensible

    double total = 0.0;
    for (auto& n : notes) total += n.beats;
    // Bajo del primer y del último ataque (reposo en la tónica).
    int firstBass = 127, lastBass = 127;
    double firstT = 1e9, lastT = -1e9;
    for (auto& n : notes)
    {
        if (n.start < firstT - 1e-3) { firstT = n.start; firstBass = n.note; }
        else if (std::abs (n.start - firstT) < 1e-3) firstBass = std::min (firstBass, n.note);
        if (n.start > lastT + 1e-3) { lastT = n.start; lastBass = n.note; }
        else if (std::abs (n.start - lastT) < 1e-3) lastBass = std::min (lastBass, n.note);
    }

    double best = -1e18;
    for (int k = 0; k < 24; ++k)
    {
        const int t = k % 12;
        const bool m = k >= 12;
        std::set<int> sc;
        if (m) for (int v : minSet) sc.insert (pc (t + v));
        else   for (int v : majSet) sc.insert (pc (t + v));
        double score = 0.0;
        for (auto& n : notes) score += sc.count (pc (n.note)) ? n.beats : -3.0 * n.beats;
        if (pc (lastBass) == t) score += 0.08 * total;
        if (pc (firstBass) == t) score += 0.04 * total;
        if (m) score -= 1.0e-6;                                   // en empate, mayor
        if (score > best) { best = score; tonic = t; minor = m; }
    }
}
}

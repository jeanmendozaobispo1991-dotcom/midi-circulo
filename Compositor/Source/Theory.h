#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace Theory
{
inline juce::String utf (const char* s) { return juce::String::fromUTF8 (s); }

struct Chord
{
    int rootPc = 0;                          // 0-11 (C = 0)
    std::vector<int> intervals { 0, 4, 7 };
    juce::String suffix;                     // "", "m", "dim", "maj7", "m7", "7", "m7b5"
    juce::String degree;                     // "I", "ii", "V/V" ...
    bool isColor = false;                    // fuera de la tonalidad (Armonía Ampliada)

    juce::String name() const;
};

struct Item                                  // un acorde en la línea de tiempo de una sección
{
    Chord chord;
    double start = 0.0;                      // en tiempos (negras) desde el inicio de la sección
    double beats = 4.0;
    bool locked = false;                     // candado
    bool manualVoice = false;                // false = Auto
    int inversion = 0;                       // solo en modo manual
    int octave = 0;                          // desplazamiento de octavas en modo manual
    bool custom = false;                     // notas editadas en el piano roll
    std::vector<int> notes;                  // notas MIDI finales
};

struct MelNote                               // nota de melodía o de segunda voz
{
    double start = 0.0;                      // en tiempos desde el inicio de la sección
    double beats = 1.0;
    int note = 60;
    int source = -1;                         // en la 2ª voz: nota de la melodía de la que salió
    bool sel = false;                        // en la 2ª voz: elegida para arrastrar o quitar
};

struct ImpNote                               // nota de un MIDI importado
{
    double start = 0.0;                      // en tiempos desde el inicio de la sección
    double beats = 1.0;
    int note = 60;
    bool melody = false;                     // elegida ahora: es melodía y se armonizará
    bool lead = false;                       // ya se armonizó antes: sigue siendo melodía
    bool isMelody() const { return melody || lead; }     // el resto son acordes
};

struct Section
{
    juce::String name { "Verso" };
    int tonic = 0;
    bool minor = false;
    bool ampliada = false;
    int sevenths = 1;                        // 0 nunca, 1 sugerir, 2 siempre
    int bars = 8;
    std::vector<Item> items;
    std::vector<ImpNote> imported;           // MIDI importado completo (melodía + acordes)
    std::vector<MelNote> voice;              // segunda voz generada
    int harmonyMode = 0;                     // Harmonizer::Mode
    int harmonyEntry = 0;                    // 0 = subida (entra a la mitad), 1 = desde el inicio
    int harmonyStyle = 0;                    // Harmonizer::Style
};

struct Suggestion
{
    juce::String label;
    std::vector<Chord> chords;
};

juce::String pitchName (int pc);
juce::String noteName (int midi);
Chord makeChord (int root, const juce::String& suffix, const juce::String& degree, bool color);
std::vector<Chord> palette (int tonic, bool minor, bool seventh, bool ampliada);

std::vector<int> voiceAuto (const Chord& c, const std::vector<int>* previous);
std::vector<int> voiceManual (const Chord& c, int inversion, int octave);
int inversionOf (const Chord& c, const std::vector<int>& notes);
bool identify (const std::vector<int>& notes, int tonic, bool minor, Chord& out);

Chord withSeventh (const Chord& c, bool on);
Chord autoSeventhOne (const Chord& c);

int functionOf (const juce::String& degree);           // 0 tónica, 1 predominante, 2 dominante
juce::String functionName (int f);

// Alternativas para un acorde, de la más natural a la más sorprendente
std::vector<Chord> rankAlternatives (const std::vector<Chord>& pal, const Chord* prev, const Chord& cur,
                                     const Chord* next, juce::StringArray* reasons);

// 3 progresiones (A segura, B emotiva, C atrevida) o 3 variaciones de una base
std::vector<Suggestion> suggest (const Section& sec, const std::vector<Chord>* base,
                                 int similarity /*0 bajo, 1 medio, 2 alto*/, int round, int count);
}

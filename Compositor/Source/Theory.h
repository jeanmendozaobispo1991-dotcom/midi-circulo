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
    bool isColor = false;                    // acorde fuera de la tonalidad (Armonía Ampliada)

    juce::String name() const;
};

struct Item                                  // un acorde en la línea de tiempo
{
    Chord chord;
    double beats = 4.0;
    std::vector<int> notes;                  // notas MIDI ya con voces (automáticas)
};

juce::String pitchName (int pc);
Chord makeChord (int root, const juce::String& suffix, const juce::String& degree, bool color);
std::vector<Chord> palette (int tonic, bool minor, bool seventh, bool ampliada);
std::vector<int> voiceChord (const Chord& c, const std::vector<int>* previous);
}

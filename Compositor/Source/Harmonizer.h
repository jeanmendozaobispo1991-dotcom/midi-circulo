#pragma once
#include "Theory.h"

/*
 * Armonizador de una segunda voz basado en teoría musical.
 *
 * Presupone que la melodía se escribió sobre la progresión de la sección.
 *
 * CRITERIOS (en orden de aplicación):
 *  1. Armonía diatónica: la tonalidad de la sección (mayor o menor natural)
 *     define la escala y sus grados. Los intervalos se cuentan en grados.
 *     La escala adopta las alteraciones del acorde que suena (sensible elevada
 *     del V en menor, dominantes secundarias y acordes de color).
 *  2. Acorde vigente: el que más tiempo suena bajo cada nota, con su grado.
 *  3. Nota real / nota extraña (de paso, bordadura, apoyatura, anticipación),
 *     según cómo llega, cómo sale y si cae en tiempo fuerte.
 *  4. Notas reales: otra nota del mismo acorde en la dirección elegida; primero
 *     la 3ª/6ª de la escala si es del acorde, si no la nota del acorde más
 *     cercana a ella (a igual distancia, 3ª/6ª antes que 4ª/5ª).
 *  5. Notas de paso y bordaduras breves (<= 1 pulso) en tiempo débil: 3ª/6ª
 *     paralela de la escala. Las demás notas extrañas llevan nota del acorde.
 *  6. Conducción de voces: sin 5ª/8ª paralelas, sin unísono, sin 2ª/7ª/tritono
 *     con la melodía en tiempo fuerte, sin saltos mayores de una 6ª.
 *  7. Sensible: no se duplica; si la 2ª voz la tenía sobre V/vii° y llega el I,
 *     resuelve subiendo a la tónica.
 *  8. Sin acorde debajo: solo la escala.
 *  9. La 2ª voz solo es nota extraña en el caso 5; si ninguna nota cumple las
 *     reglas, se deja silencio antes que producir una disonancia.
 */
namespace Harmonizer
{
enum class Mode { ThirdsUp = 0, ThirdsDown, SixthsUp, SixthsDown };

juce::String modeName (Mode m);

/*
 * Parallel: dúo de cumbia. La 2ª voz es la misma melodía a una 3ª/6ª de la escala
 *           (con las alteraciones del acorde: G# sobre E en La menor). En las notas
 *           que pesan (largas, en tiempo fuerte, final de frase) manda el acorde: si
 *           la 3ª choca, se usa la nota del acorde vecina. En las notas de paso se
 *           mantiene la 3ª. Se elige la línea completa que mejor equilibra tres cosas:
 *           distancia pareja, acorde y mismo contorno que la melodía.
 * Classic:  los criterios 1-9 de arriba.
 */
enum class Style { Parallel = 0, Classic };

juce::String styleName (Style s);

struct Result
{
    Theory::MelNote source;      // nota de la melodía
    Theory::MelNote voice;       // nota generada
    juce::String role;           // nota real, de paso, ...
    juce::String chord;          // nombre y grado del acorde
    juce::String rule;           // regla que la produjo
};

// Todo se mide en tiempos desde el inicio de la sección.
// Si 'accompaniment' trae notas, los acordes se leen de ellas (lo que suena bajo
// cada nota de la melodía); si está vacío, se usan los acordes de la sección.
std::vector<Result> harmonize (const Theory::Section& sec, const std::vector<Theory::MelNote>& melody,
                               const std::vector<Theory::MelNote>& accompaniment,
                               Mode mode, Style style, double beatsPerBar);

// "Subida": tiempo en que entra la 2ª voz, al empezar la frase más cercana a la
// mitad de la melodía. Devuelve el inicio si la melodía dura menos de 4 compases.
double liftStart (const std::vector<Theory::MelNote>& melody, double beatsPerBar);

// Armoniza las notas elegidas y SUMA el resultado a la 2ª voz que ya había; solo
// reemplaza la de esas mismas notas. Sin notas elegidas, rehace lo ya armonizado
// (para probar otro modo o estilo). Después la selección queda vacía.
std::vector<Result> apply (Theory::Section& sec, double beatsPerBar, bool entryChanged, int& silent);

// Quita la 2ª voz elegida (sus propias notas o las de la melodía elegida); sin nada elegido, toda.
void removeVoice (Theory::Section& sec);

// Lee todas las notas de un .mid (sin batería), en tiempos.
std::vector<Theory::ImpNote> readMidi (const juce::File& file, juce::String& error);

// Marca como melodía la voz superior (la nota más aguda de cada ataque).
void markTopVoice (std::vector<Theory::ImpNote>& notes);

// Tonalidad más probable de unas notas (mayor o menor armónica).
void detectKey (const std::vector<Theory::ImpNote>& notes, int& tonic, bool& minor);
}

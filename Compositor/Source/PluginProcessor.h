#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Theory.h"

// canal: 1 = acordes, 2 = melodía, 3 = segunda voz
struct NoteEv { double start = 0, end = 0; int note = 60; int ch = 1; };

// ---- Piano interno sencillo (síntesis aditiva con decaimiento) ----
class PianoSound : public juce::SynthesiserSound
{
public:
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

class PianoVoice : public juce::SynthesiserVoice
{
public:
    bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<PianoSound*> (s) != nullptr; }

    void startNote (int midiNote, float velocity, juce::SynthesiserSound*, int) override
    {
        const double sr = getSampleRate();
        phase = 0.0;
        phaseDelta = juce::MathConstants<double>::twoPi * juce::MidiMessage::getMidiNoteInHertz (midiNote) / sr;
        gain = 0.16f * velocity;
        // La melodía y la 2ª voz comparten timbre, y la 2ª va un poco más suave: así se
        // funden y suenan como una sola melodía que se eleva, no como dos melodías.
        lead = isPlayingChannel (2) || isPlayingChannel (3);
        if (isPlayingChannel (1)) gain *= 0.75f;
        if (isPlayingChannel (3)) gain *= 0.7f;
        panL = isPlayingChannel (3) ? 0.9f : 1.0f;
        panR = isPlayingChannel (2) ? 0.9f : 1.0f;
        env = 1.0f;
        releasing = false;
        age = 0;
        attackSamples = (int) (0.004 * sr);
        const double tau = juce::jlimit (0.5, 3.5, 3.2 - (midiNote - 36) * 0.04) * (lead ? 1.8 : 1.0);
        decay = (float) std::exp (-1.0 / (tau * sr));
        releaseDecay = (float) std::exp (-1.0 / (0.25 * sr));
    }

    void stopNote (float, bool allowTailOff) override
    {
        if (allowTailOff) releasing = true;
        else { env = 0.0f; clearCurrentNote(); }
    }

    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}

    void renderNextBlock (juce::AudioBuffer<float>& out, int startSample, int numSamples) override
    {
        if (! isVoiceActive()) return;
        for (int i = 0; i < numSamples; ++i)
        {
            const double e = env;
            double s = std::sin (phase) * e
                     + 0.45 * std::sin (2.0 * phase) * e * e
                     + 0.25 * std::sin (3.0 * phase) * e * e * e
                     + 0.12 * std::sin (4.0 * phase) * e * e * e * e;
            if (lead) s += 0.18 * std::sin (3.0 * phase) * e + 0.08 * std::sin (5.0 * phase) * e;
            const float att = age < attackSamples ? (float) age / (float) attackSamples : 1.0f;
            const float sample = (float) s * gain * att;
            for (int ch = 0; ch < out.getNumChannels(); ++ch)
                out.addSample (ch, startSample + i, sample * (out.getNumChannels() < 2 ? 1.0f : (ch == 0 ? panL : panR)));

            phase += phaseDelta;
            if (phase > juce::MathConstants<double>::twoPi) phase -= juce::MathConstants<double>::twoPi;
            env *= decay;
            if (releasing) env *= releaseDecay;
            ++age;
            if (env < 0.0005f) { clearCurrentNote(); break; }
        }
    }

private:
    double phase = 0.0, phaseDelta = 0.0;
    float gain = 0.0f, env = 0.0f, decay = 0.999f, releaseDecay = 0.99f;
    float panL = 1.0f, panR = 1.0f;
    bool releasing = false, lead = false;
    int age = 0, attackSamples = 100;
};

// ---- Procesador ----
class CompositorProcessor : public juce::AudioProcessor
{
public:
    CompositorProcessor();
    ~CompositorProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Compositor"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- Modelo (solo hilo de interfaz) ----
    std::vector<Theory::Section> sections;
    int current = 0;
    Theory::Section& cur() { return sections[(size_t) current]; }

    void rebuild();                                    // voces + eventos
    double lengthOf (int sectionIndex) const;          // en tiempos
    double sectionOffset (int sectionIndex) const;     // inicio dentro del tema completo
    bool writeMidiFile (const juce::File& file, bool wholeSong) const;
    // MIDI para arrastrar desde Armonizar: las notas elegidas (de cualquier parte), la 2ª voz
    // entera, o las dos cosas. No depende de lo que se esté oyendo.
    enum class DragPart { Voice, Selected, Both };
    int countPart (DragPart) const;
    bool writePart (const juce::File& file, DragPart) const;
    // Archivo nuevo en cada arrastre: FL puede tener abierto el anterior.
    static juce::File newDragFile (const juce::String& name);

    void sendNoteOn (int note);
    void sendNoteOff (int note);
    void startPlayback();
    void pausePlayback();
    void stopPlayback();
    void seek (double beat);
    double playLength() const;                         // sección o tema completo, en tiempos

    std::atomic<bool> playing { false };
    std::atomic<bool> loop { false };
    std::atomic<bool> wholeSong { false };
    // ---- Deshacer / rehacer ----
    // Guarda copias de las secciones. commitHistory() compara con la última copia, así
    // cualquier cambio cuenta como paso sin que cada botón tenga que avisar.
    bool commitHistory();
    bool undo();
    bool redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    std::atomic<bool> stateLoaded { false };           // FL cargó otro proyecto: el historial ya no vale
    void clearHistory();

    std::atomic<bool> needsRebuild { false };
    // Mezcla del reproductor
    std::atomic<bool> hearChords { true }, hearMelody { true }, hearVoice { true };
    std::atomic<bool> preferImported { false };        // pestaña Armonizar: acordes del MIDI importado
    std::atomic<float> volume { 0.8f };
    int uiW = 900, uiH = 560;                          // último tamaño de la ventana
    std::atomic<double> playBeat { 0.0 };
    std::atomic<double> bpm { 120.0 };
    std::atomic<double> beatsPerBar { 4.0 };

private:
    void queue (juce::MidiMessage m);
    void queueAllOff();
    struct OutNote { double start, end; int note, velocity; };
    void collect (std::vector<OutNote>& out, const Theory::Section&, double offset, bool chords, bool melody, bool voice) const;
    std::vector<OutNote> notesOf (DragPart) const;
    static bool writeNotes (const juce::File& file, const std::vector<OutNote>& notes);
    struct Snapshot { std::vector<Theory::Section> sections; int current = 0; juce::String print; };
    Snapshot takeSnapshot() const;
    void restore (const Snapshot&);
    void writeSections (juce::XmlElement&) const;
    std::vector<Snapshot> undoStack, redoStack;
    Snapshot last;
    std::atomic<double> seekTo { -1.0 };
    void computeVoices (Theory::Section& sec);

    juce::Synthesiser synth;
    juce::MidiMessageCollector collector;
    juce::SpinLock evLock;
    std::vector<NoteEv> audioEvents;
    double audioTotal = 0.0;
    std::vector<NoteEv> events, songEvents;            // sección actual / tema completo

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompositorProcessor)
};

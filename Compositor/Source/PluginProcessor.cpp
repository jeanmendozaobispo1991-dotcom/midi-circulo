#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <numeric>

CompositorProcessor::CompositorProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    for (int i = 0; i < 48; ++i) synth.addVoice (new PianoVoice());
    synth.addSound (new PianoSound());
    sections.push_back (Theory::Section());
}

void CompositorProcessor::prepareToPlay (double sampleRate, int)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
    collector.reset (sampleRate);
}

bool CompositorProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

void CompositorProcessor::queue (juce::MidiMessage m)
{
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    collector.addMessageToQueue (m);
}

void CompositorProcessor::sendNoteOn (int note)  { queue (juce::MidiMessage::noteOn (1, note, (juce::uint8) 90)); }
void CompositorProcessor::sendNoteOff (int note) { queue (juce::MidiMessage::noteOff (1, note)); }

void CompositorProcessor::queueAllOff()
{
    for (int ch = 1; ch <= 3; ++ch) queue (juce::MidiMessage::allNotesOff (ch));
}

void CompositorProcessor::startPlayback() { queueAllOff(); playing = true; }     // sigue desde la posición actual
void CompositorProcessor::pausePlayback() { playing = false; queueAllOff(); }
void CompositorProcessor::stopPlayback()  { playing = false; seekTo = 0.0; queueAllOff(); }

void CompositorProcessor::seek (double beat)
{
    seekTo = juce::jlimit (0.0, juce::jmax (0.0, playLength() - 0.01), beat);
    if (playing.load()) queueAllOff();
}

double CompositorProcessor::playLength() const
{
    return wholeSong.load() ? sectionOffset ((int) sections.size()) : lengthOf (current);
}

void CompositorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    collector.removeNextBlockOfMessages (midi, n);

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto ts = pos->getTimeSignature())
            {
                const double bpb = ts->numerator * 4.0 / (double) juce::jmax (1, ts->denominator);
                if (std::abs (bpb - beatsPerBar.load()) > 1e-6) { beatsPerBar = bpb; needsRebuild = true; }
            }
        }

    const double target = seekTo.exchange (-1.0);
    if (target >= 0.0) playBeat = target;

    if (playing.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (evLock);
        if (lock.isLocked() && audioTotal > 0.0)
        {
            const double bps = bpm.load() / 60.0 / getSampleRate();   // tiempos por muestra
            const double a = playBeat.load() < audioTotal ? playBeat.load() : 0.0;
            const double b = a + n * bps;

            auto emit = [&] (double from, double to, int base)
            {
                // Primero los finales: si una nota se repite, no debe cortar a la nueva.
                for (auto& e : audioEvents)
                    if (e.end >= from && e.end < to)
                        midi.addEvent (juce::MidiMessage::noteOff (e.ch, e.note),
                                       juce::jlimit (0, n - 1, base + (int) ((e.end - from) / bps)));
                for (auto& e : audioEvents)
                    if (e.start >= from && e.start < to)
                        midi.addEvent (juce::MidiMessage::noteOn (e.ch, e.note, (juce::uint8) 90),
                                       juce::jlimit (0, n - 1, base + (int) ((e.start - from) / bps)));
            };

            if (b < audioTotal)
            {
                emit (a, b, 0);
                playBeat = b;
            }
            else if (loop.load())
            {
                emit (a, audioTotal, 0);
                const int wrapAt = juce::jlimit (0, n - 1, (int) ((audioTotal - a) / bps));
                for (int ch = 1; ch <= 3; ++ch) midi.addEvent (juce::MidiMessage::allNotesOff (ch), wrapAt);
                const double b2 = b - audioTotal;
                emit (0.0, b2, wrapAt);
                playBeat = b2;
            }
            else
            {
                emit (a, audioTotal, 0);
                for (int ch = 1; ch <= 3; ++ch) midi.addEvent (juce::MidiMessage::allNotesOff (ch), n - 1);
                playing = false;
                playBeat = 0.0;
            }
        }
    }

    synth.renderNextBlock (buffer, midi, 0, n);

    // Volumen y límite suave: con tres partes sonando no debe saturar.
    const float vol = volume.load();
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i) d[i] = std::tanh (d[i] * vol);
    }
}

double CompositorProcessor::lengthOf (int idx) const
{
    return sections[(size_t) idx].bars * beatsPerBar.load();
}

double CompositorProcessor::sectionOffset (int idx) const
{
    double t = 0.0;
    for (int i = 0; i < idx; ++i) t += lengthOf (i);
    return t;
}

void CompositorProcessor::computeVoices (Theory::Section& sec)
{
    std::vector<size_t> order (sec.items.size());
    std::iota (order.begin(), order.end(), (size_t) 0);
    std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return sec.items[a].start < sec.items[b].start; });

    std::vector<int> prev;
    bool hasPrev = false;
    for (auto idx : order)
    {
        auto& it = sec.items[idx];
        if (it.custom && ! it.notes.empty()) { /* notas editadas a mano: se respetan */ }
        else if (it.manualVoice) it.notes = Theory::voiceManual (it.chord, it.inversion, it.octave);
        else it.notes = Theory::voiceAuto (it.chord, hasPrev ? &prev : nullptr);
        prev = it.notes;
        hasPrev = true;
    }
}

void CompositorProcessor::rebuild()
{
    const double bpb = beatsPerBar.load();
    events.clear();
    songEvents.clear();
    double songT = 0.0;

    for (int si = 0; si < (int) sections.size(); ++si)
    {
        auto& sec = sections[(size_t) si];
        double ext = 0.0;
        for (auto& it : sec.items) ext = std::max (ext, it.start + it.beats);
        sec.bars = std::max ({ 1, sec.bars, (int) std::ceil (ext / bpb - 1e-9) });
        computeVoices (sec);

        auto add = [&] (double start, double beats, int note, int ch)
        {
            const NoteEv e { start, start + juce::jmax (0.02, beats - 0.02), note, ch };
            if (si == current) events.push_back (e);
            songEvents.push_back ({ songT + e.start, songT + e.end, note, ch });
        };

        bool hasAcc = false;
        for (auto& n : sec.imported) if (! n.isMelody()) { hasAcc = true; break; }
        const bool chordsFromMidi = hasAcc && (preferImported.load() || sec.items.empty());

        if (hearChords.load() && ! chordsFromMidi)
            for (auto& it : sec.items)
                for (int note : it.notes) add (it.start, it.beats, note, 1);
        for (auto& n : sec.imported)
            if (n.isMelody() ? hearMelody.load() : (hearChords.load() && chordsFromMidi))
                add (n.start, n.beats, n.note, n.isMelody() ? 2 : 1);
        if (hearVoice.load())
            for (auto& n : sec.voice) add (n.start, n.beats, n.note, 3);
        songT += sec.bars * bpb;
    }

    if (playing.load()) queueAllOff();                 // ninguna nota se queda pegada al cambiar

    const juce::SpinLock::ScopedLockType lock (evLock);
    if (wholeSong.load()) { audioEvents = songEvents; audioTotal = songT; }
    else                  { audioEvents = events; audioTotal = lengthOf (current); }
}

void CompositorProcessor::collect (std::vector<OutNote>& out, const Theory::Section& sec, double offset,
                                   bool chords, bool melody, bool voice) const
{
    auto add = [&] (double start, double beats, int note, int vel)
    { out.push_back ({ offset + start, offset + start + beats, note, vel }); };

    if (chords)
        for (auto& it : sec.items)
            for (int n : it.notes) add (it.start, it.beats, n, 90);
    for (auto& n : sec.imported)
        if (n.isMelody() ? melody : (chords && sec.items.empty()))
            add (n.start, n.beats, n.note, 90);
    if (voice)
        for (auto& n : sec.voice) add (n.start, n.beats, n.note, 72);     // algo más suave: se funde con la melodía
}

bool CompositorProcessor::writeNotes (const juce::File& file, const std::vector<OutNote>& notes)
{
    if (notes.empty()) return false;
    const int tpq = 960;
    juce::MidiMessageSequence seq;
    // Cada nota acaba un tic antes: si otra parte repite la misma nota justo después, no la corta.
    for (auto& n : notes)
    {
        const double a = std::round (n.start * tpq), b = juce::jmax (a + 1.0, std::round (n.end * tpq) - 1.0);
        seq.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) n.velocity), a);
        seq.addEvent (juce::MidiMessage::noteOff (1, n.note), b);
    }
    seq.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (seq);

    // FileOutputStream escribe al final si el archivo ya existe: siempre se vacía antes.
    juce::FileOutputStream os (file);
    if (! os.openedOk() || ! os.setPosition (0) || os.truncate().failed()) return false;
    if (! mf.writeTo (os)) return false;
    os.flush();
    return os.getStatus().wasOk();
}

std::vector<CompositorProcessor::OutNote> CompositorProcessor::notesOf (DragPart part) const
{
    const auto& sec = sections[(size_t) current];
    const bool any = std::any_of (sec.imported.begin(), sec.imported.end(), [] (auto& n) { return n.melody; })
                     || std::any_of (sec.voice.begin(), sec.voice.end(), [] (auto& v) { return v.sel; });
    std::vector<OutNote> out;
    if (part != DragPart::Voice)
        for (auto& n : sec.imported)
            if (n.melody || (! any && part == DragPart::Both && n.isMelody()))      // sin elegir nada: la melodía
                out.push_back ({ n.start, n.start + n.beats, n.note, 90 });
    for (auto& v : sec.voice)
        if (part != DragPart::Selected || v.sel)
            out.push_back ({ v.start, v.start + v.beats, v.note, 72 });              // algo más suave: se funde
    return out;
}

int CompositorProcessor::countPart (DragPart part) const { return (int) notesOf (part).size(); }

bool CompositorProcessor::writePart (const juce::File& file, DragPart part) const { return writeNotes (file, notesOf (part)); }

juce::File CompositorProcessor::newDragFile (const juce::String& name)
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Compositor");
    const auto now = juce::Time::getCurrentTime();
    for (auto& d : root.findChildFiles (juce::File::findDirectories, false))
        if ((now - d.getCreationTime()).inHours() > 24.0) d.deleteRecursively();
    const auto dir = root.getChildFile (juce::Uuid().toString());
    dir.createDirectory();
    return dir.getChildFile (juce::File::createLegalFileName (name) + ".mid");
}

static juce::String notesToString (const std::vector<Theory::MelNote>& v)
{
    juce::StringArray a;
    for (auto& n : v) a.add (juce::String (n.start, 4) + ":" + juce::String (n.beats, 4) + ":" + juce::String (n.note)
                               + ":" + juce::String (n.source) + ":" + juce::String (n.sel ? 1 : 0));
    return a.joinIntoString (";");
}

static juce::String importedToString (const std::vector<Theory::ImpNote>& v)
{
    juce::StringArray a;
    for (auto& n : v)
        a.add (juce::String (n.start, 4) + ":" + juce::String (n.beats, 4) + ":" + juce::String (n.note) + ":"
               + juce::String ((n.melody ? 1 : 0) + (n.lead ? 2 : 0)));
    return a.joinIntoString (";");
}

static std::vector<Theory::ImpNote> importedFromString (const juce::String& s)
{
    std::vector<Theory::ImpNote> v;
    for (auto& t : juce::StringArray::fromTokens (s, ";", ""))
    {
        auto p = juce::StringArray::fromTokens (t, ":", "");
        if (p.size() != 4) continue;
        Theory::ImpNote n;
        n.start = p[0].getDoubleValue();
        n.beats = p[1].getDoubleValue();
        n.note = p[2].getIntValue();
        n.melody = (p[3].getIntValue() & 1) != 0;
        n.lead = (p[3].getIntValue() & 2) != 0;
        v.push_back (n);
    }
    return v;
}

static std::vector<Theory::MelNote> notesFromString (const juce::String& s)
{
    std::vector<Theory::MelNote> v;
    for (auto& t : juce::StringArray::fromTokens (s, ";", ""))
    {
        auto p = juce::StringArray::fromTokens (t, ":", "");
        if (p.size() >= 3)                              // los proyectos anteriores no guardaban el origen
            v.push_back ({ p[0].getDoubleValue(), p[1].getDoubleValue(), p[2].getIntValue(),
                           p.size() > 3 ? p[3].getIntValue() : -1, p.size() > 4 && p[4].getIntValue() != 0 });
    }
    return v;
}

bool CompositorProcessor::writeMidiFile (const juce::File& file, bool whole) const
{
    std::vector<OutNote> notes;
    if (! whole) collect (notes, sections[(size_t) current], 0.0, true, false, false);
    else
        for (int i = 0; i < (int) sections.size(); ++i)
            collect (notes, sections[(size_t) i], sectionOffset (i), true, false, false);
    return writeNotes (file, notes);
}

void CompositorProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("COMPOSITOR");
    xml.setAttribute ("current", current);
    xml.setAttribute ("uiW", uiW);
    xml.setAttribute ("uiH", uiH);
    writeSections (xml);
    copyXmlToBinary (xml, dest);
}

// ---------- Deshacer / rehacer ----------
CompositorProcessor::Snapshot CompositorProcessor::takeSnapshot() const
{
    juce::XmlElement xml ("S");
    writeSections (xml);
    return { sections, current, xml.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()) };
}

void CompositorProcessor::clearHistory()
{
    undoStack.clear();
    redoStack.clear();
    last = takeSnapshot();
}

bool CompositorProcessor::commitHistory()
{
    auto now = takeSnapshot();
    if (last.print.isEmpty() || now.print == last.print)   // cambiar de sección no es un paso
    {
        last = std::move (now);
        return false;
    }
    undoStack.push_back (std::move (last));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    redoStack.clear();
    last = std::move (now);
    return true;
}

void CompositorProcessor::restore (const Snapshot& s)
{
    sections = s.sections;
    current = juce::jlimit (0, (int) sections.size() - 1, s.current);
    rebuild();
    last = takeSnapshot();
}

bool CompositorProcessor::undo()
{
    commitHistory();                                       // por si hay un cambio de hace un instante
    if (undoStack.empty()) return false;
    const auto target = std::move (undoStack.back());
    undoStack.pop_back();
    redoStack.push_back (last);
    restore (target);
    return true;
}

bool CompositorProcessor::redo()
{
    commitHistory();                                       // un cambio nuevo anula lo que se podía rehacer
    if (redoStack.empty()) return false;
    const auto target = std::move (redoStack.back());
    redoStack.pop_back();
    undoStack.push_back (last);
    restore (target);
    return true;
}

void CompositorProcessor::writeSections (juce::XmlElement& xml) const
{
    for (auto& sec : sections)
    {
        auto* s = xml.createNewChildElement ("SECTION");
        s->setAttribute ("name", sec.name);
        s->setAttribute ("tonic", sec.tonic);
        s->setAttribute ("minor", (int) sec.minor);
        s->setAttribute ("ampliada", (int) sec.ampliada);
        s->setAttribute ("sevenths", sec.sevenths);
        s->setAttribute ("bars", sec.bars);
        s->setAttribute ("imported", importedToString (sec.imported));
        s->setAttribute ("voice", notesToString (sec.voice));
        s->setAttribute ("harmonyMode", sec.harmonyMode);
        s->setAttribute ("harmonyStyle", sec.harmonyStyle);
        s->setAttribute ("harmonyEntry", sec.harmonyEntry);
        for (auto& it : sec.items)
        {
            auto* e = s->createNewChildElement ("ITEM");
            e->setAttribute ("root", it.chord.rootPc);
            e->setAttribute ("suffix", it.chord.suffix);
            e->setAttribute ("degree", it.chord.degree);
            e->setAttribute ("color", (int) it.chord.isColor);
            e->setAttribute ("start", it.start);
            e->setAttribute ("beats", it.beats);
            e->setAttribute ("locked", (int) it.locked);
            e->setAttribute ("manual", (int) it.manualVoice);
            e->setAttribute ("inv", it.inversion);
            e->setAttribute ("oct", it.octave);
            e->setAttribute ("custom", (int) it.custom);
            juce::StringArray ns;
            for (int n : it.notes) ns.add (juce::String (n));
            e->setAttribute ("notes", ns.joinIntoString (","));
        }
    }
}

void CompositorProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("COMPOSITOR")) return;

    std::vector<Theory::Section> loaded;
    for (auto* s : xml->getChildWithTagNameIterator ("SECTION"))
    {
        Theory::Section sec;
        sec.name = s->getStringAttribute ("name", "Verso");
        sec.tonic = s->getIntAttribute ("tonic", 0);
        sec.minor = s->getIntAttribute ("minor", 0) != 0;
        sec.ampliada = s->getIntAttribute ("ampliada", 0) != 0;
        sec.sevenths = s->getIntAttribute ("sevenths", 1);
        sec.bars = s->getIntAttribute ("bars", 8);
        sec.imported = importedFromString (s->getStringAttribute ("imported"));
        sec.voice = notesFromString (s->getStringAttribute ("voice"));
        sec.harmonyMode = s->getIntAttribute ("harmonyMode", 0);
        sec.harmonyStyle = s->getIntAttribute ("harmonyStyle", 0);
        sec.harmonyEntry = s->getIntAttribute ("harmonyEntry", 0);
        for (auto* e : s->getChildWithTagNameIterator ("ITEM"))
        {
            Theory::Item it;
            it.chord = Theory::makeChord (e->getIntAttribute ("root"), e->getStringAttribute ("suffix"),
                                          e->getStringAttribute ("degree"), e->getIntAttribute ("color") != 0);
            it.start = e->getDoubleAttribute ("start", 0.0);
            it.beats = e->getDoubleAttribute ("beats", 4.0);
            it.locked = e->getIntAttribute ("locked") != 0;
            it.manualVoice = e->getIntAttribute ("manual") != 0;
            it.inversion = e->getIntAttribute ("inv");
            it.octave = e->getIntAttribute ("oct");
            it.custom = e->getIntAttribute ("custom") != 0;
            for (auto& t : juce::StringArray::fromTokens (e->getStringAttribute ("notes"), ",", ""))
                if (t.isNotEmpty()) it.notes.push_back (t.getIntValue());
            sec.items.push_back (it);
        }
        loaded.push_back (sec);
    }
    if (loaded.empty()) loaded.push_back (Theory::Section());
    sections = loaded;
    uiW = xml->getIntAttribute ("uiW", uiW);
    uiH = xml->getIntAttribute ("uiH", uiH);
    current = juce::jlimit (0, (int) sections.size() - 1, xml->getIntAttribute ("current", 0));
    rebuild();
    stateLoaded = true;
}

juce::AudioProcessorEditor* CompositorProcessor::createEditor() { return new CompositorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompositorProcessor(); }

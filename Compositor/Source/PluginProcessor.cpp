#include "PluginProcessor.h"
#include "PluginEditor.h"

CompositorProcessor::CompositorProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    for (int i = 0; i < 16; ++i) synth.addVoice (new PianoVoice());
    synth.addSound (new PianoSound());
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

void CompositorProcessor::startPlayback()
{
    queue (juce::MidiMessage::allNotesOff (1));
    playBeat = 0.0;
    playing = true;
}

void CompositorProcessor::stopPlayback()
{
    playing = false;
    playBeat = 0.0;
    queue (juce::MidiMessage::allNotesOff (1));
}

void CompositorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    collector.removeNextBlockOfMessages (midi, n);

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm())
                bpm = *b;

    if (playing.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (evLock);
        if (lock.isLocked())
        {
            const double beatsPerSample = bpm.load() / 60.0 / getSampleRate();
            const double a = playBeat.load();
            const double b = a + n * beatsPerSample;

            for (auto& e : audioEvents)
            {
                if (e.start >= a && e.start < b)
                    midi.addEvent (juce::MidiMessage::noteOn (1, e.note, (juce::uint8) 90),
                                   juce::jlimit (0, n - 1, (int) ((e.start - a) / beatsPerSample)));
                if (e.end >= a && e.end < b)
                    midi.addEvent (juce::MidiMessage::noteOff (1, e.note),
                                   juce::jlimit (0, n - 1, (int) ((e.end - a) / beatsPerSample)));
            }

            if (b >= audioTotal)
            {
                midi.addEvent (juce::MidiMessage::allNotesOff (1), n - 1);
                playing = false;
                playBeat = 0.0;
            }
            else
            {
                playBeat = b;
            }
        }
    }

    synth.renderNextBlock (buffer, midi, 0, n);
}

double CompositorProcessor::totalBeats() const
{
    double t = 0; for (auto& it : items) t += it.beats; return t;
}

void CompositorProcessor::rebuild()
{
    std::vector<int> prev;
    bool hasPrev = false;
    double t = 0.0;
    events.clear();

    for (auto& it : items)
    {
        it.notes = Theory::voiceChord (it.chord, hasPrev ? &prev : nullptr);
        prev = it.notes;
        hasPrev = true;
        for (int note : it.notes)
            events.push_back ({ t, t + it.beats - 0.02, note });
        t += it.beats;
    }

    const juce::SpinLock::ScopedLockType lock (evLock);
    audioEvents = events;
    audioTotal = t;
}

bool CompositorProcessor::writeMidiFile (const juce::File& file) const
{
    if (events.empty()) return false;

    const int tpq = 960;
    juce::MidiMessageSequence seq;
    for (auto& e : events)
    {
        seq.addEvent (juce::MidiMessage::noteOn (1, e.note, (juce::uint8) 90), e.start * tpq);
        seq.addEvent (juce::MidiMessage::noteOff (1, e.note), e.end * tpq);
    }
    seq.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (seq);

    file.deleteFile();
    juce::FileOutputStream os (file);
    if (! os.openedOk()) return false;
    return mf.writeTo (os);
}

void CompositorProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("COMPOSITOR");
    xml.setAttribute ("tonic", tonic);
    xml.setAttribute ("minor", (int) minor);
    xml.setAttribute ("seventh", (int) seventh);
    xml.setAttribute ("ampliada", (int) ampliada);
    for (auto& it : items)
    {
        auto* e = xml.createNewChildElement ("ITEM");
        e->setAttribute ("root", it.chord.rootPc);
        e->setAttribute ("suffix", it.chord.suffix);
        e->setAttribute ("degree", it.chord.degree);
        e->setAttribute ("color", (int) it.chord.isColor);
        e->setAttribute ("beats", it.beats);
    }
    copyXmlToBinary (xml, dest);
}

void CompositorProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        if (! xml->hasTagName ("COMPOSITOR")) return;
        tonic = xml->getIntAttribute ("tonic", 0);
        minor = xml->getIntAttribute ("minor", 0) != 0;
        seventh = xml->getIntAttribute ("seventh", 0) != 0;
        ampliada = xml->getIntAttribute ("ampliada", 0) != 0;
        items.clear();
        for (auto* e : xml->getChildWithTagNameIterator ("ITEM"))
        {
            Theory::Item it;
            it.chord = Theory::makeChord (e->getIntAttribute ("root"), e->getStringAttribute ("suffix"),
                                          e->getStringAttribute ("degree"), e->getIntAttribute ("color") != 0);
            it.beats = e->getDoubleAttribute ("beats", 4.0);
            items.push_back (it);
        }
        rebuild();
    }
}

juce::AudioProcessorEditor* CompositorProcessor::createEditor() { return new CompositorEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompositorProcessor(); }

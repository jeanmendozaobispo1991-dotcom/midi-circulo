#include "PluginEditor.h"

using juce::Colour;
static const Colour kBg     (0xff16181d);
static const Colour kPanel  (0xff1e2128);
static const Colour kTeal   (0xff1f4f4a), kTealB   (0xff4fb3a5);
static const Colour kViolet (0xff3b2d63), kVioletB (0xffa78bfa);
static const Colour kAmber  (0xffe8a33d);
static const Colour kGrey   (0xff9aa0aa);

// ---------------- ProgressionView ----------------
double ProgressionView::visibleBeats() const
{
    return juce::jmax (32.0, std::ceil (proc.totalBeats() / 4.0) * 4.0);
}

void ProgressionView::paint (juce::Graphics& g)
{
    g.fillAll (kPanel);
    const auto b = getLocalBounds().toFloat();
    const double vis = visibleBeats();
    const float ppb = b.getWidth() / (float) vis;

    for (int beat = 0; beat <= (int) vis; ++beat)
    {
        g.setColour (beat % 4 == 0 ? Colour (0xff3a3f4a) : Colour (0xff272b33));
        g.fillRect ((float) beat * ppb, 0.0f, 1.0f, b.getHeight());
    }

    g.setColour (kGrey);
    g.setFont (11.0f);
    for (int bar = 0; bar < (int) vis / 4; ++bar)
        g.drawText (juce::String (bar + 1), juce::Rectangle<float> ((float) bar * 4.0f * ppb + 4.0f, 2.0f, 30.0f, 14.0f),
                    juce::Justification::left, false);

    double t = 0.0;
    for (int i = 0; i < (int) proc.items.size(); ++i)
    {
        const auto& it = proc.items[(size_t) i];
        juce::Rectangle<float> r ((float) t * ppb + 1.0f, 22.0f, (float) it.beats * ppb - 2.0f, b.getHeight() - 30.0f);
        g.setColour (it.chord.isColor ? kViolet : kTeal);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (i == selected ? kAmber : (it.chord.isColor ? kVioletB : kTealB));
        g.drawRoundedRectangle (r, 6.0f, i == selected ? 2.5f : 1.5f);

        g.setColour (juce::Colours::white);
        g.setFont (15.0f);
        auto inner = r.reduced (6.0f, 4.0f);
        g.drawText (it.chord.name(), inner.removeFromTop (20.0f), juce::Justification::left, true);
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.setFont (12.0f);
        g.drawText (it.chord.degree + "  ·  " + juce::String ((int) it.beats) + " t", inner.removeFromTop (16.0f),
                    juce::Justification::left, true);
        t += it.beats;
    }

    if (playhead >= 0.0)
    {
        g.setColour (kAmber);
        g.fillRect ((float) playhead * ppb, 0.0f, 2.0f, b.getHeight());
    }
}

void ProgressionView::mouseDown (const juce::MouseEvent& e)
{
    const double beat = e.position.x / (double) getWidth() * visibleBeats();
    double t = 0.0;
    int hit = -1;
    for (int i = 0; i < (int) proc.items.size(); ++i)
    {
        if (beat >= t && beat < t + proc.items[(size_t) i].beats) { hit = i; break; }
        t += proc.items[(size_t) i].beats;
    }
    selected = hit;
    repaint();
    if (onSelectionChanged) onSelectionChanged();
}

// ---------------- DragChip ----------------
void DragChip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (kPanel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (kAmber);
    g.drawRoundedRectangle (r, 8.0f, 1.5f);
    g.setColour (juce::Colours::white);
    g.setFont (14.0f);
    g.drawText (Theory::utf ("Arrastra este MIDI al piano roll de FL Studio"), getLocalBounds(),
                juce::Justification::centred, true);
}

void DragChip::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 8 || proc.items.empty()) return;

    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Compositor_progresion.mid");
    if (proc.writeMidiFile (file))
    {
        juce::StringArray files;
        files.add (file.getFullPathName());
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
    }
}

// ---------------- Editor ----------------
CompositorEditor::CompositorEditor (CompositorProcessor& p)
    : AudioProcessorEditor (&p), proc (p), view (p), chip (p)
{
    using Theory::utf;

    for (int i = 0; i < 12; ++i) tonicBox.addItem (Theory::pitchName (i), i + 1);
    tonicBox.setSelectedId (proc.tonic + 1, juce::dontSendNotification);
    tonicBox.onChange = [this]
    {
        const int newTonic = tonicBox.getSelectedId() - 1;
        const int delta = newTonic - proc.tonic;
        for (auto& it : proc.items) it.chord.rootPc = ((it.chord.rootPc + delta) % 12 + 12) % 12;   // se transpone
        proc.tonic = newTonic;
        proc.rebuild();
        refresh();
    };

    modeBox.addItem ("Mayor", 1);
    modeBox.addItem ("Menor", 2);
    modeBox.setSelectedId (proc.minor ? 2 : 1, juce::dontSendNotification);
    modeBox.onChange = [this] { proc.minor = modeBox.getSelectedId() == 2; refresh(); };

    harmonyBox.addItem (utf ("Armonía Clásica"), 1);
    harmonyBox.addItem (utf ("Armonía Ampliada"), 2);
    harmonyBox.setSelectedId (proc.ampliada ? 2 : 1, juce::dontSendNotification);
    harmonyBox.onChange = [this] { proc.ampliada = harmonyBox.getSelectedId() == 2; refresh(); };

    seventhToggle.setToggleState (proc.seventh, juce::dontSendNotification);
    seventhToggle.setButtonText (utf ("Séptimas"));
    seventhToggle.onClick = [this] { proc.seventh = seventhToggle.getToggleState(); refresh(); };

    infoLabel.setJustificationType (juce::Justification::centredRight);
    infoLabel.setColour (juce::Label::textColourId, kGrey);

    for (auto* c : { &tonicBox, &modeBox, &harmonyBox }) addAndMakeVisible (c);
    addAndMakeVisible (seventhToggle);
    addAndMakeVisible (infoLabel);
    addAndMakeVisible (view);
    addAndMakeVisible (chip);

    for (auto* b : { &prevBtn, &nextBtn, &shorterBtn, &longerBtn, &delBtn, &playBtn, &stopBtn, &clearBtn, &exportBtn })
        addAndMakeVisible (b);

    view.onSelectionChanged = [this] { repaint(); };

    prevBtn.onClick = [this] { stepSelected (-1); };
    nextBtn.onClick = [this] { stepSelected (+1); };
    shorterBtn.onClick = [this]
    {
        if (view.selected < 0) return;
        auto& it = proc.items[(size_t) view.selected];
        it.beats = juce::jmax (1.0, it.beats - 1.0);
        proc.rebuild(); view.repaint();
    };
    longerBtn.onClick = [this]
    {
        if (view.selected < 0) return;
        proc.items[(size_t) view.selected].beats += 1.0;
        proc.rebuild(); view.repaint();
    };
    delBtn.onClick = [this]
    {
        if (view.selected < 0) return;
        proc.items.erase (proc.items.begin() + view.selected);
        view.selected = -1;
        proc.rebuild(); view.repaint();
    };
    clearBtn.onClick = [this] { proc.stopPlayback(); proc.items.clear(); view.selected = -1; proc.rebuild(); view.repaint(); };
    playBtn.onClick = [this] { stopPreview(); proc.startPlayback(); };
    stopBtn.onClick = [this] { proc.stopPlayback(); stopPreview(); };

    exportBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Guardar MIDI",
                      juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("progresion.mid"), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f != juce::File()) proc.writeMidiFile (f.withFileExtension ("mid"));
                              });
    };

    rebuildPalette();

    setResizable (true, true);
    setResizeLimits (760, 430, 1700, 900);
    setSize (940, 470);
    startTimerHz (30);
}

CompositorEditor::~CompositorEditor()
{
    stopTimer();
    stopPreview();
}

void CompositorEditor::rebuildPalette()
{
    pal = Theory::palette (proc.tonic, proc.minor, proc.seventh, proc.ampliada);
    paletteButtons.clear();
    for (int i = 0; i < (int) pal.size(); ++i)
    {
        auto* b = paletteButtons.add (new juce::TextButton (pal[(size_t) i].degree + "   " + pal[(size_t) i].name()));
        b->setColour (juce::TextButton::buttonColourId, pal[(size_t) i].isColor ? kViolet : kTeal);
        b->onClick = [this, i] { addChord (i); };
        addAndMakeVisible (b);
    }
    resized();
}

void CompositorEditor::refresh()
{
    rebuildPalette();
    repaint();
}

void CompositorEditor::addChord (int idx)
{
    Theory::Item it;
    it.chord = pal[(size_t) idx];
    it.beats = 4.0;
    proc.items.push_back (it);
    proc.rebuild();
    view.selected = (int) proc.items.size() - 1;
    view.repaint();
    startPreview (proc.items.back().notes);
}

void CompositorEditor::stepSelected (int dir)
{
    if (view.selected < 0 || pal.empty()) return;
    auto& it = proc.items[(size_t) view.selected];

    int cur = -1;
    for (int i = 0; i < (int) pal.size(); ++i)
        if (pal[(size_t) i].rootPc == it.chord.rootPc && pal[(size_t) i].suffix == it.chord.suffix) { cur = i; break; }

    const int n = (int) pal.size();
    const int next = cur < 0 ? 0 : ((cur + dir) % n + n) % n;
    it.chord = pal[(size_t) next];
    proc.rebuild();
    view.repaint();
    startPreview (proc.items[(size_t) view.selected].notes);
}

void CompositorEditor::startPreview (const std::vector<int>& notes)
{
    stopPreview();
    previewNotes = notes;
    for (int n : previewNotes) proc.sendNoteOn (n);
    previewOffAt = juce::Time::getMillisecondCounter() + 1500;
}

void CompositorEditor::stopPreview()
{
    for (int n : previewNotes) proc.sendNoteOff (n);
    previewNotes.clear();
}

void CompositorEditor::timerCallback()
{
    view.playhead = proc.playing.load() ? proc.playBeat.load() : -1.0;
    view.repaint();
    infoLabel.setText ("BPM del proyecto: " + juce::String (proc.bpm.load(), 1), juce::dontSendNotification);

    if (! previewNotes.empty() && juce::Time::getMillisecondCounter() > previewOffAt)
        stopPreview();
}

void CompositorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kGrey);
    g.setFont (12.0f);
    g.drawText (Theory::utf ("Compositor v0.1 · clic en un acorde para añadirlo y escucharlo · clic en un bloque para seleccionarlo"),
                juce::Rectangle<int> (14, getHeight() - 22, getWidth() - 28, 16), juce::Justification::left, true);
}

void CompositorEditor::resized()
{
    auto area = getLocalBounds().reduced (14);
    area.removeFromBottom (18);

    auto top = area.removeFromTop (32);
    tonicBox.setBounds (top.removeFromLeft (80));   top.removeFromLeft (8);
    modeBox.setBounds (top.removeFromLeft (90));    top.removeFromLeft (8);
    harmonyBox.setBounds (top.removeFromLeft (160)); top.removeFromLeft (8);
    seventhToggle.setBounds (top.removeFromLeft (110));
    infoLabel.setBounds (top);
    area.removeFromTop (10);

    const int cols = 7;
    const int rows = juce::jmax (1, ((int) paletteButtons.size() + cols - 1) / cols);
    const int btnH = 38;
    const int gap = 6;
    const int btnW = (area.getWidth() - gap * (cols - 1)) / cols;
    for (int i = 0; i < paletteButtons.size(); ++i)
        paletteButtons[i]->setBounds (area.getX() + (i % cols) * (btnW + gap),
                                      area.getY() + (i / cols) * (btnH + gap), btnW, btnH);
    area.removeFromTop (rows * (btnH + gap) + 6);

    view.setBounds (area.removeFromTop (juce::jlimit (100, 220, area.getHeight() - 110)));
    area.removeFromTop (8);

    auto edit = area.removeFromTop (32);
    const int w = juce::jmin (130, (edit.getWidth() - 4 * gap) / 5);
    for (auto* b : { &prevBtn, &nextBtn, &shorterBtn, &longerBtn, &delBtn })
    {
        b->setBounds (edit.removeFromLeft (w));
        edit.removeFromLeft (gap);
    }
    area.removeFromTop (8);

    auto tr = area.removeFromTop (34);
    for (auto* b : { &playBtn, &stopBtn, &clearBtn, &exportBtn })
    {
        b->setBounds (tr.removeFromLeft (112));
        tr.removeFromLeft (gap);
    }
    chip.setBounds (tr);
}

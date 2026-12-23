#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "UiStyle.h"

// ---- Círculo de quintas (clic en un acorde = escucharlo como candidato) ----
class CircleView : public juce::Component
{
public:
    CircleView (CompositorProcessor& p, const std::vector<Theory::Chord>& palRef) : proc (p), pal (palRef) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void (const Theory::Chord&)> onPick;
    int hiRoot = -1;
    juce::String hiSuffix;

private:
    struct Node { float x, y, r; int palIdx; };
    std::vector<Node> nodes;
    int findChord (int pc, bool minorRing) const;
    CompositorProcessor& proc;
    const std::vector<Theory::Chord>& pal;
};

// ---- Rejilla de la sección: mover bloques, estirar el borde derecho ----
class GridView : public juce::Component
{
public:
    explicit GridView (CompositorProcessor& p) : proc (p) { setWantsKeyboardFocus (true); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    int selected = -1;
    double playhead = -1.0;
    double snapBeats = 1.0;
    std::function<void()> onSelect, onEdited, onDelete;
    std::function<void (double)> onAddAt;

private:
    float ppb() const;
    double snap (double v) const { return std::round (v / snapBeats) * snapBeats; }
    int hit (float x, bool& edge) const;
    bool overlaps (int idx, double start, double beats) const;

    enum Mode { None, Move, Resize };
    Mode mode = None;
    int dragIdx = -1;
    double origStart = 0, origBeats = 0;
    float downX = 0;
    CompositorProcessor& proc;
};

// ---- Piano roll interno: mover notas, doble clic = añadir, clic derecho = quitar ----
class RollView : public juce::Component
{
public:
    explicit RollView (CompositorProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    int selected = -1;
    double playhead = -1.0;
    std::function<void (int)> onSelectItem;
    std::function<void (int)> onEdited;     // índice del acorde editado

private:
    static constexpr int lo = 36, hi = 84;
    float rowH() const { return (float) getHeight() / (float) (hi - lo); }
    float ppb() const { return (float) getWidth() / (float) proc.lengthOf (proc.current); }
    int pitchAt (float y) const { return juce::jlimit (lo, hi - 1, hi - 1 - (int) (y / rowH())); }
    juce::Rectangle<float> noteRect (const Theory::Item& it, int note) const;
    int itemAtX (float x) const;
    void markCustom (Theory::Item& it);

    int dragItem = -1, dragNote = -1;
    bool moved = false;
    CompositorProcessor& proc;
};

// ---- Zona para arrastrar el MIDI de la sección a FL Studio ----
class DragChip : public juce::Component
{
public:
    explicit DragChip (CompositorProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent&) override;
private:
    bool dragging = false;
    CompositorProcessor& proc;
};

// ---- Piano roll del MIDI importado: toca las notas de la melodía (como en HarmonyLab) ----
class ImportRollView : public juce::Component
{
public:
    explicit ImportRollView (CompositorProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void()> onChanged;        // cambió la selección de melodía
    double playhead = -1.0;

private:
    void range (int& lo, int& hi) const;
    float ppb() const;
    juce::Rectangle<float> rectOf (double start, double beats, int note, int lo, int hi) const;
    int noteAt (juce::Point<float> p) const;
    int voiceAt (juce::Point<float> p) const;

    bool selecting = false, adding = true;
    juce::Point<float> dragStart, dragNow;
    CompositorProcessor& proc;
};

// ---- Zona para arrastrar la segunda voz (armonización de la melodía) a FL Studio ----
class VoiceChip : public juce::Component
{
public:
    VoiceChip (CompositorProcessor& p, CompositorProcessor::DragPart d) : proc (p), part (d) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent&) override;
private:
    CompositorProcessor& proc;
    const CompositorProcessor::DragPart part;
    bool dragging = false;                 // un solo archivo por arrastre
};

class CompositorEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit CompositorEditor (CompositorProcessor&);
    ~CompositorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::SharedResourcePointer<Ui::Look> look;         // primero: los controles lo usan al crearse
    juce::Rectangle<int> brandArea, legendArea, sugCard[3];
    void timerCallback() override;
    Theory::Section& sec() { return proc.cur(); }
    Theory::Item* selItem();
    std::vector<size_t> sortedIdx();
    std::vector<int> lastNotes();
    double snapValue() const;

    void syncTopBar();
    void rebuildPalette();
    void rebuildTabs();
    void switchSection (int i);
    void repaintAll();
    void refreshAll();
    void selectItem (int idx);
    void updateControls();
    void invalidateAlt() { alt.section = -1; }

    void setCandidate (const Theory::Chord& c);
    void addCandidateAtEnd();
    void addCandidateAt (double beat);
    void stepAlt (int dir);
    void makeManual (Theory::Item& it);
    void doSuggest (bool more);
    void applySuggestion (int i);
    void playSuggestion (int i);
    void startPreview (const std::vector<int>& notes, int ms = 1500);
    void importMidi();
    void loadMidiFile (const juce::File& f);
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    enum View { ChordsView = 0, EditView, SuggestView, HarmonyView };
    void showView (int v);
    void harmonyChanged();
    void runHarmonizer();
    void updateHarmonyPanel();
    void stopPreview();

    CompositorProcessor& proc;

    juce::ComboBox tonicBox, modeBox, harmonyBox, sevenBox, snapBox, sizeBox;
    juce::ToggleButton loopToggle, songToggle;
    juce::TextButton playBtn { "Reproducir" }, stopBtn { "Detener" };
    juce::Label bpmLabel;

    std::vector<Theory::Chord> pal;
    CircleView circle;
    juce::Label candidateLabel;
    juce::TextButton addBtn;
    juce::OwnedArray<juce::TextButton> paletteButtons;
    Theory::Chord candidate;
    bool hasCandidate = false;

    juce::OwnedArray<juce::TextButton> tabs;
    juce::TextButton addSecBtn, dupSecBtn, delSecBtn, barsMinus { "-" }, barsPlus { "+" };
    juce::Label barsLabel;
    GridView grid;
    RollView roll;

    juce::TextButton prevBtn, nextBtn, octDownBtn, octUpBtn, autoBtn, sevenBtn, delBtn;
    juce::ToggleButton lockBtn;
    juce::ComboBox inversionBox;
    juce::Label infoLabel, reasonLabel;

    juce::ComboBox baseBox, simBox;
    juce::TextButton suggestBtn, moreBtn, exportBtn;
    juce::Label sugLabel[3];
    juce::TextButton sugPlay[3], sugUse[3];
    DragChip chip;

    // ---- Armonizar melodía ----
    juce::TextButton importMelBtn, harmonizeBtn, topVoiceBtn, clearMelBtn;
    juce::TextButton undoBtn, redoBtn;
    juce::TooltipWindow tooltips { this, 600 };
    int historyTick = 0;
    void stepHistory (bool back);
    void afterStateChange();
    bool keyPressed (const juce::KeyPress&) override;
    juce::TextButton rulesBtn, removeVoiceBtn;
    bool entryChanged = false;
    juce::String lastReport, lastReportTitle;
    juce::TextButton viewBtn[4];
    int view = ChordsView;

    // ---- Reproductor ----
    juce::Slider posSlider, volSlider;
    juce::Label posLabel, mixLabel, volLabel;
    juce::ToggleButton hearChordsT, hearMelodyT, hearVoiceT;
    ImportRollView importRoll;
    juce::ComboBox harmModeBox, harmStyleBox, harmEntryBox;
    juce::Label harmLabel, dragLabel;
    VoiceChip voiceChip, selChip, bothChip;
    std::vector<Theory::Suggestion> sugg;
    int sugRound = 0;

    struct AltCache { int section = -1, item = -1; std::vector<Theory::Chord> chords; juce::StringArray reasons; int pos = 0; } alt;

    std::vector<int> previewNotes;
    juce::uint32 previewOffAt = 0;
    std::vector<std::vector<int>> seq;
    size_t seqIdx = 0;
    juce::uint32 seqNextAt = 0;
    int seqMs = 2000;

    juce::Rectangle<int> leftCol, centerCol, playerBar;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompositorEditor)
};

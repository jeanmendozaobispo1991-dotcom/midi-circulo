#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

// Línea de tiempo: acordes como bloques sobre una rejilla de compases
class ProgressionView : public juce::Component
{
public:
    explicit ProgressionView (CompositorProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

    int selected = -1;
    double playhead = -1.0;
    std::function<void()> onSelectionChanged;

private:
    double visibleBeats() const;
    CompositorProcessor& proc;
};

// Zona para arrastrar el MIDI hacia el piano roll de FL Studio
class DragChip : public juce::Component
{
public:
    explicit DragChip (CompositorProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    CompositorProcessor& proc;
};

class CompositorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CompositorEditor (CompositorProcessor&);
    ~CompositorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void rebuildPalette();
    void addChord (int paletteIndex);
    void stepSelected (int direction);
    void startPreview (const std::vector<int>& notes);
    void stopPreview();
    void refresh();

    CompositorProcessor& proc;

    juce::ComboBox tonicBox, modeBox, harmonyBox;
    juce::ToggleButton seventhToggle { "Séptimas" };
    juce::Label infoLabel;

    juce::OwnedArray<juce::TextButton> paletteButtons;
    std::vector<Theory::Chord> pal;

    ProgressionView view;
    juce::TextButton prevBtn { "< Anterior" }, nextBtn { "Siguiente >" },
                     shorterBtn { "- 1 tiempo" }, longerBtn { "+ 1 tiempo" }, delBtn { "Borrar acorde" };
    juce::TextButton playBtn { "Reproducir" }, stopBtn { "Detener" },
                     clearBtn { "Limpiar" }, exportBtn { "Exportar .mid" };
    DragChip chip;

    std::vector<int> previewNotes;
    juce::uint32 previewOffAt = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompositorEditor)
};

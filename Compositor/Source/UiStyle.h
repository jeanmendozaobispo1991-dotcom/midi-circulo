#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

/*
 * Estilo visual de Compositor.
 *  - Sombras y brillos: melatonin_blur (github.com/sudara/melatonin_blur, MIT)
 *  - Tipografía: Inter (github.com/rsms/inter, OFL)
 *  - Iconos: Lucide (github.com/lucide-icons/lucide, ISC)
 */
namespace Ui
{
using juce::Colour;
const Colour kBg     (0xff101217);
const Colour kPanel  (0xff191c23);
const Colour kPanel2 (0xff13161b);      // fondo de rejillas y piano roll
const Colour kRaised (0xff272b35);      // botones y listas
const Colour kLine   (0xff242831);
const Colour kLine2  (0xff3a404d);
const Colour kTeal   (0xff1d4a45), kTealB   (0xff5cc8b5);    // acordes
const Colour kViolet (0xff372c5e), kVioletB (0xffac93fb);    // melodía y acordes de color
const Colour kAmber  (0xfff0ab45);                           // reproducción y 2ª voz
const Colour kGrey   (0xff969eac);
const Colour kText   (0xffebedf2);

juce::Font font (float height, bool semibold = false);
void drawIcon (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> area, Colour c);
void drawPanel (juce::Graphics& g, juce::Rectangle<int> r);                       // panel con sombra
void drawGlow (juce::Graphics& g, juce::Rectangle<float> r, float radius, Colour c);
void drawDropZone (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, Colour c, bool active);

// kind: "" normal, "tab" pestaña, "primary" acción principal, "ghost" discreto, "chord" acorde
void style (juce::Button& b, const char* kind, const char* icon = "");
void setActive (juce::Button& b, bool on);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    ~Look() override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool sep, bool active, bool highlighted,
                            bool ticked, bool sub, const juce::String& text, const juce::String& key,
                            const juce::Drawable*, const Colour*) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 7; }

private:
    juce::Typeface::Ptr regular, semibold;
};
}

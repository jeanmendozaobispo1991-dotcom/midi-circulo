#include "UiStyle.h"
#include <BinaryData.h>
#include <melatonin_blur/melatonin_blur.h>
#include <map>

namespace Ui
{
// Cachés de dibujo. Se vacían al cerrar la última ventana (~Look): si quedaran
// hasta descargar la DLL, se destruirían después que JUCE y podrían colgar FL.
static std::map<juce::String, std::unique_ptr<juce::Drawable>> iconCache;
static std::map<std::pair<int, int>, std::unique_ptr<melatonin::DropShadow>> shadowCache;
static std::map<juce::String, std::unique_ptr<melatonin::DropShadow>> glowCache;

juce::Font font (float h, bool semi)
{
    return juce::Font (juce::FontOptions (h, semi ? juce::Font::bold : juce::Font::plain));
}

void drawIcon (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> area, Colour c)
{
    auto& cache = iconCache;
    const auto key = name + c.toString();
    auto it = cache.find (key);
    if (it == cache.end())
    {
        int size = 0;
        const char* data = BinaryData::getNamedResource ((name + "_svg").toRawUTF8(), size);
        std::unique_ptr<juce::Drawable> d;
        if (data != nullptr)
        {
            const auto svg = juce::String::fromUTF8 (data, size)
                                 .replace ("currentColor", "#" + c.withAlpha (1.0f).toDisplayString (false));
            if (auto xml = juce::parseXML (svg)) d = juce::Drawable::createFromSVG (*xml);
        }
        it = cache.emplace (key, std::move (d)).first;
    }
    if (it->second == nullptr) return;
    // Se usa el lienzo de 24x24 del icono, no su contorno: así todos miden igual.
    const float s = area.getWidth() / 24.0f;
    it->second->draw (g, c.getFloatAlpha(), juce::AffineTransform::scale (s).translated (area.getX(), area.getY()));
}

static juce::Path rounded (juce::Rectangle<float> r, float radius)
{
    juce::Path p;
    p.addRoundedRectangle (r, radius);
    return p;
}

void drawPanel (juce::Graphics& g, juce::Rectangle<int> r)
{
    if (r.isEmpty()) return;
    // Una sombra en caché por tamaño de panel.
    auto& shadows = shadowCache;
    if (shadows.size() > 24) shadows.clear();
    auto& sh = shadows[{ r.getWidth(), r.getHeight() }];
    if (sh == nullptr) sh = std::make_unique<melatonin::DropShadow> (juce::Colours::black.withAlpha (0.45f), 12, juce::Point<int> (0, 3));
    const auto p = rounded (r.toFloat(), 10.0f);
    sh->render (g, p);
    g.setColour (kPanel);
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 9.5f, 1.0f);
}

void drawGlow (juce::Graphics& g, juce::Rectangle<float> r, float radius, Colour c)
{
    auto& glows = glowCache;
    if (glows.size() > 48) glows.clear();
    auto& sh = glows[c.toString() + juce::String (r.getWidth(), 1) + "x" + juce::String (r.getHeight(), 1)];
    if (sh == nullptr) sh = std::make_unique<melatonin::DropShadow> (c, 8, juce::Point<int> (0, 0));
    sh->render (g, rounded (r, radius));
}

void drawDropZone (juce::Graphics& g, juce::Rectangle<int> b, const juce::String& text, Colour c, bool active)
{
    const auto r = b.toFloat().reduced (1.0f);
    g.setColour (c.withAlpha (active ? 0.12f : 0.0f));
    g.fillRoundedRectangle (r, 8.0f);
    juce::Path dashed;
    const float dash[] = { 5.0f, 4.0f };
    juce::PathStrokeType (1.3f).createDashedStroke (dashed, rounded (r, 8.0f), dash, 2);
    g.setColour (active ? c : kLine2);
    g.fillPath (dashed);

    const auto f = font (13.0f, active);
    const float tw = juce::GlyphArrangement::getStringWidth (f, text), icon = active ? 22.0f : 0.0f;
    const float x = juce::jmax (r.getX() + 6.0f, r.getCentreX() - (tw + icon) * 0.5f);
    if (active) drawIcon (g, "grip", { x, r.getCentreY() - 8.0f, 16.0f, 16.0f }, c);
    g.setColour (active ? kText : kGrey);
    g.setFont (f);
    g.drawText (text, juce::Rectangle<float> (x + icon, r.getY(), r.getRight() - x - icon - 4.0f, r.getHeight()),
                juce::Justification::centredLeft, true);
}

void style (juce::Button& b, const char* kind, const char* icon)
{
    b.getProperties().set ("kind", kind);
    b.getProperties().set ("icon", icon);
}

void setActive (juce::Button& b, bool on)
{
    b.getProperties().set ("on", on);
    b.repaint();
}

static juce::String kindOf (const juce::Button& b) { return b.getProperties()["kind"].toString(); }
static bool isOn (const juce::Button& b) { return (bool) b.getProperties()["on"]; }

// ---------- Look ----------
Look::Look()
{
    regular  = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
    semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
    setColourScheme ({ kPanel, kPanel2, kRaised, kLine2, kText, kTealB.darker (0.5f), kText, kTealB, kText });
    setColour (juce::TextButton::buttonColourId, kRaised);
    setColour (juce::TextButton::textColourOffId, kText);
    setColour (juce::TextButton::textColourOnId, kText);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::Label::textColourId, kText);
    setColour (juce::ToggleButton::tickColourId, kTealB);
    setColour (juce::Slider::trackColourId, kGrey);
    setColour (juce::Slider::thumbColourId, kText);
    juce::LookAndFeel::setDefaultLookAndFeel (this);
}

Look::~Look()
{
    iconCache.clear();
    shadowCache.clear();
    glowCache.clear();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

juce::Typeface::Ptr Look::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return f.isBold() ? semibold : regular;
    return LookAndFeel_V4::getTypefaceForFont (f);
}

juce::Font Look::getTextButtonFont (juce::TextButton&, int h) { return font (juce::jmin (14.0f, (float) h * 0.56f)); }
juce::Font Look::getComboBoxFont (juce::ComboBox&) { return font (14.0f); }
juce::Font Look::getPopupMenuFont() { return font (14.5f); }
juce::Font Look::getAlertWindowTitleFont() { return font (18.0f, true); }
juce::Font Look::getAlertWindowMessageFont() { return font (14.0f); }
juce::Font Look::getAlertWindowFont() { return font (14.0f); }

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour& base, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto kind = kindOf (b);
    const float a = b.isEnabled() ? 1.0f : 0.4f;

    if (kind == "tab")
    {
        if (over && ! isOn (b)) { g.setColour (juce::Colours::white.withAlpha (0.04f)); g.fillRoundedRectangle (r, 6.0f); }
        if (isOn (b))
        {
            const auto line = juce::Rectangle<float> (r.getX() + 10.0f, r.getBottom() - 3.0f, r.getWidth() - 20.0f, 2.5f);
            drawGlow (g, line, 1.2f, kTealB.withAlpha (0.55f));
            g.setColour (kTealB);
            g.fillRoundedRectangle (line, 1.2f);
        }
        return;
    }
    if (kind == "section")
    {
        g.setColour (isOn (b) ? kAmber.withAlpha (0.16f) : (over ? kRaised : Colour (0x00000000)));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (isOn (b) ? kAmber : kLine2);
        g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);
        return;
    }
    Colour c = kind == "primary" ? kTealB : base;
    if (kind == "ghost") c = over ? kRaised : kRaised.withAlpha (0.0f);
    if (down) c = c.darker (0.2f);
    else if (over && kind != "ghost") c = c.brighter (kind == "primary" ? 0.12f : 0.18f);
    if (kind == "primary" && b.isEnabled() && over) drawGlow (g, r.reduced (2.0f), 7.0f, kTealB.withAlpha (0.35f));
    g.setColour (kind == "primary" && ! b.isEnabled() ? kRaised.withMultipliedAlpha (0.6f) : c.withMultipliedAlpha (a));
    g.fillRoundedRectangle (r, 7.0f);
    if (kind != "primary" && kind != "ghost")
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f * a));
        g.drawRoundedRectangle (r, 7.0f, 1.0f);
    }
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool)
{
    const auto kind = kindOf (b);
    const auto icon = b.getProperties()["icon"].toString();
    auto r = b.getLocalBounds().toFloat();
    Colour c = b.findColour (juce::TextButton::textColourOffId);
    if (kind == "primary") c = b.isEnabled() ? kBg : kGrey;
    if (kind == "ghost") c = over ? kText : kGrey;
    if (kind == "tab") c = isOn (b) ? kText : (over ? kText : kGrey);
    if (kind == "section") c = isOn (b) ? kAmber : kGrey;
    if (! b.isEnabled()) c = c.withMultipliedAlpha (0.45f);

    if (kind == "chord")                          // grado discreto + nombre del acorde
    {
        const auto deg = b.getButtonText().upToFirstOccurrenceOf ("   ", false, false);
        const auto name = b.getButtonText().fromFirstOccurrenceOf ("   ", false, false);
        r = r.reduced (8.0f, 0.0f);
        g.setColour (kText.withAlpha (0.6f));
        g.setFont (font (11.5f));
        g.drawText (deg, r, juce::Justification::centredLeft, false);
        g.setColour (kText);
        g.setFont (font (14.0f, true));
        g.drawText (name, r, juce::Justification::centredRight, false);
        return;
    }

    auto f = getTextButtonFont (b, b.getHeight());
    if (kind == "primary" || (kind == "tab" && isOn (b))) f = font (f.getHeight(), true);
    const auto text = b.getButtonText();
    const float is = icon.isEmpty() ? 0.0f : 15.0f, gap = icon.isNotEmpty() && text.isNotEmpty() ? 6.0f : 0.0f;
    const float tw = juce::GlyphArrangement::getStringWidth (f, text);
    const bool showIcon = icon.isNotEmpty() && (kind != "tab" || b.getWidth() >= 112) && is + gap + tw <= r.getWidth() - 8.0f;   // sin sitio, solo el texto
    const float total = tw + (showIcon ? is + gap : 0.0f);
    float x = juce::jmax (4.0f, r.getCentreX() - total * 0.5f);
    if (showIcon) { drawIcon (g, icon, { x, r.getCentreY() - is * 0.5f, is, is }, c); x += is + gap; }
    g.setColour (c);
    g.setFont (f);
    g.drawFittedText (text, juce::Rectangle<float> (x, 0.0f, r.getRight() - x - 3.0f, r.getHeight()).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.8f);
}

// Interruptor pequeño con el color de cada parte.
void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const float a = b.isEnabled() ? 1.0f : 0.4f;
    const bool on = b.getToggleState();
    const auto c = b.findColour (juce::ToggleButton::tickColourId);
    const float h = 14.0f, w = 25.0f, y = ((float) b.getHeight() - h) * 0.5f;
    const juce::Rectangle<float> sw (2.0f, y, w, h);
    g.setColour ((on ? c.withAlpha (0.9f) : (over ? kLine2 : kRaised.brighter (0.1f))).withMultipliedAlpha (a));
    g.fillRoundedRectangle (sw, h * 0.5f);
    g.setColour ((on ? kBg : kGrey).withMultipliedAlpha (a));
    g.fillEllipse ((on ? sw.getRight() - h + 2.5f : sw.getX() + 2.5f), y + 2.5f, h - 5.0f, h - 5.0f);
    g.setColour ((on ? kText : kGrey).withMultipliedAlpha (a));
    g.setFont (font (13.5f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) w + 8), juce::Justification::centredLeft, 1, 0.8f);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const float a = box.isEnabled() ? 1.0f : 0.4f;
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour ((box.isMouseOver (true) ? kRaised.brighter (0.08f) : kRaised).withMultipliedAlpha (0.75f * a));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f * a));
    g.drawRoundedRectangle (r, 7.0f, 1.0f);
    juce::Path p;
    const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
    p.startNewSubPath (cx - 3.5f, cy - 1.8f);
    p.lineTo (cx, cy + 1.8f);
    p.lineTo (cx + 3.5f, cy - 1.8f);
    g.setColour (kGrey.withMultipliedAlpha (a));
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    l.setBounds (4, 1, box.getWidth() - 26, box.getHeight() - 2);
    l.setFont (getComboBoxFont (box));
}

void Look::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (kRaised);
    g.setColour (kLine2);
    g.drawRect (0, 0, w, h);
}

void Look::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool hi, bool ticked,
                              bool sub, const juce::String& text, const juce::String& key, const juce::Drawable* ic, const Colour* tc)
{
    if (sep || sub) { LookAndFeel_V4::drawPopupMenuItem (g, area, sep, active, hi, ticked, sub, text, key, ic, tc); return; }
    if (hi && active)
    {
        g.setColour (kTealB.withAlpha (0.18f));
        g.fillRoundedRectangle (area.reduced (4, 1).toFloat(), 5.0f);
    }
    if (ticked)
    {
        g.setColour (kTealB);
        g.fillEllipse ((float) area.getX() + 11.0f, (float) area.getCentreY() - 2.5f, 5.0f, 5.0f);
    }
    g.setColour (active ? kText : kGrey.withAlpha (0.5f));
    g.setFont (font (14.5f, ticked));
    g.drawFittedText (text, area.withTrimmedLeft (24).withTrimmedRight (8), juce::Justification::centredLeft, 1);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float mn, float mx,
                             juce::Slider::SliderStyle st, juce::Slider& s)
{
    if (st != juce::Slider::LinearHorizontal) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, mn, mx, st, s); return; }
    const float cy = (float) y + (float) h * 0.5f;
    g.setColour (kLine2);
    g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
    g.setColour (s.findColour (juce::Slider::trackColourId));
    g.fillRoundedRectangle ((float) x, cy - 2.0f, juce::jmax (0.0f, pos - (float) x), 4.0f, 2.0f);
    const float r = s.isMouseOverOrDragging() ? 6.5f : 5.0f;
    g.setColour (s.findColour (juce::Slider::thumbColourId));
    g.fillEllipse (pos - r, cy - r, r * 2.0f, r * 2.0f);
}
}

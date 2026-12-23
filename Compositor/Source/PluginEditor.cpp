#include "PluginEditor.h"
#include "Harmonizer.h"
#include <algorithm>
#include <numeric>

using juce::Colour;
using Theory::utf;
using namespace Ui;

static juce::String invText (int inv)
{
    if (inv == 0) return "fund.";
    return juce::String (inv) + utf ("ª inv.");
}

// ================= CircleView =================
int CircleView::findChord (int pc, bool minorRing) const
{
    int found = -1;
    for (int i = 0; i < (int) pal.size(); ++i)
    {
        const auto& c = pal[(size_t) i];
        if (c.rootPc != pc) continue;
        const bool isMinor = c.suffix == "m" || c.suffix == "m7";
        const bool isMajor = c.suffix.isEmpty() || c.suffix == "maj7" || c.suffix == "7";
        if ((minorRing && isMinor) || (! minorRing && isMajor))
        {
            if (found < 0 || ! c.isColor) found = i;
        }
    }
    return found;
}

void CircleView::paint (juce::Graphics& g)
{
    nodes.clear();
    const auto b = getLocalBounds().toFloat();
    const float size = juce::jmin (b.getWidth(), b.getHeight());
    const auto c = b.getCentre();
    const float R = size * 0.5f - 2.0f;

    g.setColour (kBg);
    g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
    g.setColour (kLine);
    g.drawEllipse (c.x - R, c.y - R, 2 * R, 2 * R, 1.0f);

    const float r1 = R * 0.80f, r2 = R * 0.46f, n1 = R * 0.15f, n2 = R * 0.125f;
    static const int maj[12] = { 0, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10, 5 };
    const auto& s = proc.cur();

    for (int i = 0; i < 12; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 12.0f;
        for (int ring = 0; ring < 2; ++ring)
        {
            const bool minorRing = ring == 1;
            const int pc = minorRing ? (maj[i] + 9) % 12 : maj[i];
            const float rr = minorRing ? r2 : r1;
            const float nr = minorRing ? n2 : n1;
            const float x = c.x + rr * std::sin (a), y = c.y - rr * std::cos (a);
            const int idx = findChord (pc, minorRing);

            Colour fill = kPanel, border = kLine2, text = kGrey.withAlpha (0.7f);
            if (idx >= 0)
            {
                const bool col = pal[(size_t) idx].isColor;
                fill = col ? kViolet : kTeal;
                border = col ? kVioletB : kTealB;
                text = kText;
            }

            const bool isTonic = pc == s.tonic && minorRing == s.minor;
            const bool isHi = idx >= 0 && pal[(size_t) idx].rootPc == hiRoot && pal[(size_t) idx].suffix == hiSuffix;
            const juce::Rectangle<float> node (x - nr, y - nr, 2 * nr, 2 * nr);
            if (isHi || isTonic) drawGlow (g, node, nr, (isHi ? juce::Colours::white : kAmber).withAlpha (0.4f));
            g.setColour (fill);
            g.fillEllipse (node);
            g.setColour (isHi ? juce::Colours::white : (isTonic ? kAmber : (idx >= 0 ? border.withAlpha (0.55f) : kLine)));
            g.drawEllipse (node, (isHi || isTonic) ? 2.0f : 1.0f);

            g.setColour (text);
            g.setFont (font (minorRing ? 11.0f : 13.5f, idx >= 0));
            g.drawText (Theory::pitchName (pc) + (minorRing ? "m" : ""),
                        juce::Rectangle<float> (x - nr, y - 8.0f, 2 * nr, 16.0f), juce::Justification::centred, false);
            nodes.push_back ({ x, y, nr, idx });
        }
    }
}

void CircleView::mouseDown (const juce::MouseEvent& e)
{
    for (auto& n : nodes)
    {
        const float dx = e.position.x - n.x, dy = e.position.y - n.y;
        if (n.palIdx >= 0 && dx * dx + dy * dy <= n.r * n.r)
        {
            if (onPick) onPick (pal[(size_t) n.palIdx]);
            return;
        }
    }
}

// ================= GridView =================
float GridView::ppb() const { return (float) getWidth() / (float) proc.lengthOf (proc.current); }

int GridView::hit (float x, bool& edge) const
{
    edge = false;
    const auto& items = proc.sections[(size_t) proc.current].items;
    const float p = ppb();
    for (int i = (int) items.size() - 1; i >= 0; --i)
    {
        const float x0 = (float) items[(size_t) i].start * p, x1 = x0 + (float) items[(size_t) i].beats * p;
        if (x >= x0 && x <= x1)
        {
            edge = x >= x1 - 9.0f;
            return i;
        }
    }
    return -1;
}

bool GridView::overlaps (int idx, double start, double beats) const
{
    const auto& items = proc.sections[(size_t) proc.current].items;
    for (int j = 0; j < (int) items.size(); ++j)
    {
        if (j == idx) continue;
        const auto& o = items[(size_t) j];
        if (start < o.start + o.beats - 1e-6 && o.start < start + beats - 1e-6) return true;
    }
    return false;
}

void GridView::paint (juce::Graphics& g)
{
    juce::Path clip;
    clip.addRoundedRectangle (getLocalBounds().toFloat(), 7.0f);
    g.reduceClipRegion (clip);
    g.fillAll (kPanel2);
    const double len = proc.lengthOf (proc.current);
    const double bpb = proc.beatsPerBar.load();
    const float p = ppb();

    for (int beat = 0; beat <= (int) len; ++beat)
    {
        const bool bar = std::fmod ((double) beat, bpb) < 1e-6;
        g.setColour (bar ? kLine2 : kLine);
        g.fillRect ((float) beat * p, 0.0f, 1.0f, (float) getHeight());
    }
    g.setColour (kGrey);
    g.setFont (11.0f);
    for (int bar = 0; bar < (int) (len / bpb + 1e-6); ++bar)
        g.drawText (juce::String (bar + 1), juce::Rectangle<float> ((float) (bar * bpb) * p + 4.0f, 2.0f, 30.0f, 14.0f),
                    juce::Justification::left, false);

    const auto& items = proc.cur().items;
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& it = items[(size_t) i];
        juce::Rectangle<float> r ((float) it.start * p + 1.0f, 20.0f, (float) it.beats * p - 2.0f, (float) getHeight() - 26.0f);
        const Colour accent = it.chord.isColor ? kVioletB : kTealB;
        if (i == selected) drawGlow (g, r, 7.0f, kAmber.withAlpha (0.45f));
        g.setColour (it.chord.isColor ? kViolet : kTeal);
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (i == selected ? kAmber : accent.withAlpha (0.35f));
        g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, i == selected ? 1.8f : 1.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (r.getX() + 6.0f, r.getY() + 9.0f, 3.0f, juce::jmin (48.0f, r.getHeight() - 18.0f), 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.3f));
        g.fillRect (r.getRight() - 5.0f, r.getY() + 10.0f, 2.0f, juce::jmax (4.0f, r.getHeight() - 20.0f));   // asa para estirar

        auto in = r.reduced (15.0f, 7.0f).withRight (r.getRight() - 4.0f);
        in.removeFromRight (6.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font (16.0f, true));
        g.drawText (it.chord.name(), in.removeFromTop (19.0f), juce::Justification::left, true);
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.setFont (12.0f);
        g.drawText (it.chord.degree, in.removeFromTop (15.0f), juce::Justification::left, true);
        const juce::String sep = utf (" · ");
        juce::String v = it.custom ? juce::String ("Personalizado")
                       : (it.manualVoice ? "Manual" + sep + invText (it.inversion)
                                         : "Auto" + sep + invText (Theory::inversionOf (it.chord, it.notes)));
        if (it.locked) v = "FIJO" + sep + v;
        g.drawText (v, in.removeFromTop (15.0f), juce::Justification::left, true);
    }

    if (playhead >= 0.0)
    {
        g.setColour (kAmber);
        g.fillRect ((float) playhead * p, 0.0f, 2.0f, (float) getHeight());
    }
}

void GridView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    bool edge = false;
    const int i = hit (e.position.x, edge);
    selected = i;
    dragIdx = i;
    mode = i < 0 ? None : (edge ? Resize : Move);
    if (i >= 0)
    {
        const auto& it = proc.cur().items[(size_t) i];
        origStart = it.start;
        origBeats = it.beats;
        downX = e.position.x;
    }
    if (onSelect) onSelect();
    repaint();
}

void GridView::mouseDrag (const juce::MouseEvent& e)
{
    if (mode == None || dragIdx < 0) return;
    auto& it = proc.cur().items[(size_t) dragIdx];
    const double delta = (e.position.x - downX) / (double) ppb();

    if (mode == Resize)
    {
        const double nb = juce::jmin (128.0, juce::jmax (snapBeats, snap (origBeats + delta)));
        if (nb != it.beats && ! overlaps (dragIdx, it.start, nb)) it.beats = nb;
    }
    else
    {
        const double ns = juce::jmax (0.0, snap (origStart + delta));
        if (ns != it.start && ! overlaps (dragIdx, ns, it.beats)) it.start = ns;
    }
    proc.rebuild();
    if (onEdited) onEdited();
    repaint();
}

void GridView::mouseUp (const juce::MouseEvent&)
{
    mode = None;
    dragIdx = -1;
}

void GridView::mouseMove (const juce::MouseEvent& e)
{
    bool edge = false;
    const int i = hit (e.position.x, edge);
    setMouseCursor (i >= 0 && edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void GridView::mouseDoubleClick (const juce::MouseEvent& e)
{
    bool edge = false;
    if (hit (e.position.x, edge) < 0 && onAddAt)
        onAddAt (std::floor ((e.position.x / (double) ppb()) / snapBeats) * snapBeats);
}

bool GridView::keyPressed (const juce::KeyPress& k)
{
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && selected >= 0)
    {
        if (onDelete) onDelete();
        return true;
    }
    return false;
}

// ================= RollView =================
juce::Rectangle<float> RollView::noteRect (const Theory::Item& it, int note) const
{
    const float p = ppb(), rh = rowH();
    return { (float) it.start * p + 1.0f, (float) (hi - 1 - note) * rh, (float) it.beats * p - 2.0f, rh - 1.0f };
}

int RollView::itemAtX (float x) const
{
    const auto& items = proc.cur().items;
    const double beat = x / (double) ppb();
    for (int i = 0; i < (int) items.size(); ++i)
        if (beat >= items[(size_t) i].start && beat < items[(size_t) i].start + items[(size_t) i].beats) return i;
    return -1;
}

void RollView::markCustom (Theory::Item& it)
{
    it.custom = true;
    std::sort (it.notes.begin(), it.notes.end());
}

void RollView::paint (juce::Graphics& g)
{
    juce::Path clip;
    clip.addRoundedRectangle (getLocalBounds().toFloat(), 7.0f);
    g.reduceClipRegion (clip);
    g.fillAll (kPanel2);
    const float rh = rowH(), p = ppb();
    static const bool black[12] = { false, true, false, true, false, false, true, false, true, false, true, false };

    for (int pitch = lo; pitch < hi; ++pitch)
    {
        const float y = (float) (hi - 1 - pitch) * rh;
        if (black[pitch % 12]) { g.setColour (juce::Colours::black.withAlpha (0.22f)); g.fillRect (0.0f, y, (float) getWidth(), rh); }
        if (pitch % 12 == 0)
        {
            g.setColour (kLine2);
            g.fillRect (0.0f, y + rh - 1.0f, (float) getWidth(), 1.0f);
        }
    }
    g.setColour (kGrey);
    g.setFont (10.0f);
    for (int pitch = lo; pitch < hi; pitch += 12)          // lo es un Do: una etiqueta por octava
        g.drawText (Theory::noteName (pitch), juce::Rectangle<float> (3.0f, (float) (hi - pitch) * rh - 13.0f, 30.0f, 12.0f),
                    juce::Justification::left, false);
    const double len = proc.lengthOf (proc.current), bpb = proc.beatsPerBar.load();
    for (int beat = 0; beat <= (int) len; ++beat)
    {
        g.setColour (std::fmod ((double) beat, bpb) < 1e-6 ? kLine2 : kLine);
        g.fillRect ((float) beat * p, 0.0f, 1.0f, (float) getHeight());
    }

    const auto& items = proc.cur().items;
    for (int i = 0; i < (int) items.size(); ++i)
        for (int n : items[(size_t) i].notes)
        {
            if (n < lo || n >= hi) continue;
            const auto r = noteRect (items[(size_t) i], n);
            const bool col = items[(size_t) i].chord.isColor;
            g.setColour (col ? kVioletB : kTealB);
            g.fillRoundedRectangle (r, 2.0f);
            if (i == selected) { g.setColour (kAmber); g.drawRoundedRectangle (r, 2.0f, 1.5f); }
        }

    if (playhead >= 0.0)
    {
        g.setColour (kAmber);
        g.fillRect ((float) playhead * p, 0.0f, 2.0f, (float) getHeight());
    }
}

void RollView::mouseDown (const juce::MouseEvent& e)
{
    dragItem = dragNote = -1;
    moved = false;
    auto& items = proc.cur().items;
    for (int i = (int) items.size() - 1; i >= 0 && dragItem < 0; --i)
        for (int k = 0; k < (int) items[(size_t) i].notes.size(); ++k)
            if (noteRect (items[(size_t) i], items[(size_t) i].notes[(size_t) k]).contains (e.position))
            {
                dragItem = i; dragNote = k;
                break;
            }

    if (dragItem >= 0)
    {
        selected = dragItem;
        if (onSelectItem) onSelectItem (dragItem);
        if (e.mods.isPopupMenu())                               // clic derecho: quitar nota
        {
            auto& it = items[(size_t) dragItem];
            if (it.notes.size() > 3)
            {
                it.notes.erase (it.notes.begin() + dragNote);
                markCustom (it);
                proc.rebuild();
                if (onEdited) onEdited (dragItem);
            }
            dragItem = -1;
        }
    }
    else
    {
        selected = itemAtX (e.position.x);
        if (onSelectItem) onSelectItem (selected);
    }
    repaint();
}

void RollView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragItem < 0) return;
    auto& it = proc.cur().items[(size_t) dragItem];
    const int np = pitchAt (e.position.y);
    if (np != it.notes[(size_t) dragNote] && std::find (it.notes.begin(), it.notes.end(), np) == it.notes.end())
    {
        it.notes[(size_t) dragNote] = np;
        it.custom = true;
        moved = true;
        proc.rebuild();
        repaint();
    }
}

void RollView::mouseUp (const juce::MouseEvent&)
{
    if (dragItem >= 0 && moved)
    {
        markCustom (proc.cur().items[(size_t) dragItem]);
        proc.rebuild();
        if (onEdited) onEdited (dragItem);
    }
    dragItem = dragNote = -1;
    moved = false;
    repaint();
}

void RollView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = itemAtX (e.position.x);
    if (i < 0) return;
    auto& it = proc.cur().items[(size_t) i];
    const int np = pitchAt (e.position.y);
    if (std::find (it.notes.begin(), it.notes.end(), np) != it.notes.end()) return;
    it.notes.push_back (np);
    markCustom (it);
    proc.rebuild();
    selected = i;
    if (onEdited) onEdited (i);
    repaint();
}

// ================= DragChip =================
void DragChip::paint (juce::Graphics& g)
{
    drawDropZone (g, getLocalBounds(), utf ("Arrastra esta sección al piano roll de FL"), kAmber, true);
}

static void dragFile (const juce::File& file, juce::Component* source)
{
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, source);
}

void DragChip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 8) return;
    dragging = true;
    const auto file = CompositorProcessor::newDragFile ("Compositor " + proc.cur().name);
    if (proc.writeMidiFile (file, false)) dragFile (file, this);
}

// ================= ImportRollView =================
void ImportRollView::range (int& lo, int& hi) const
{
    lo = 127; hi = 0;
    for (auto& n : proc.cur().imported) { lo = juce::jmin (lo, n.note); hi = juce::jmax (hi, n.note); }
    for (auto& n : proc.cur().voice)    { lo = juce::jmin (lo, n.note); hi = juce::jmax (hi, n.note); }
    if (lo > hi) { lo = 48; hi = 84; }
    lo -= 2; hi += 3;
    while (hi - lo < 24) { --lo; ++hi; }
}

float ImportRollView::ppb() const
{
    return (float) getWidth() / (float) juce::jmax (1.0, proc.lengthOf (proc.current));
}

juce::Rectangle<float> ImportRollView::rectOf (double start, double beats, int note, int lo, int hi) const
{
    const float rh = (float) getHeight() / (float) (hi - lo);
    return { (float) start * ppb(), (float) (hi - 1 - note) * rh, juce::jmax (3.0f, (float) beats * ppb() - 1.0f), rh - 1.0f };
}

int ImportRollView::noteAt (juce::Point<float> p) const
{
    int lo, hi; range (lo, hi);
    const auto& im = proc.cur().imported;
    for (int i = (int) im.size() - 1; i >= 0; --i)
        if (rectOf (im[(size_t) i].start, im[(size_t) i].beats, im[(size_t) i].note, lo, hi).expanded (1.0f, 2.0f).contains (p))
            return i;
    return -1;
}

int ImportRollView::voiceAt (juce::Point<float> p) const
{
    int lo, hi; range (lo, hi);
    const auto& v = proc.cur().voice;
    for (int i = (int) v.size() - 1; i >= 0; --i)
        if (rectOf (v[(size_t) i].start, v[(size_t) i].beats, v[(size_t) i].note, lo, hi).expanded (0.0f, 1.0f).contains (p))
            return i;
    return -1;
}

void ImportRollView::paint (juce::Graphics& g)
{
    juce::Path clip;
    clip.addRoundedRectangle (getLocalBounds().toFloat(), 7.0f);
    g.reduceClipRegion (clip);
    g.fillAll (kPanel2);
    int lo, hi; range (lo, hi);
    const float rh = (float) getHeight() / (float) (hi - lo);
    for (int n = lo; n < hi; ++n)
    {
        const int k = n % 12;
        if (k == 1 || k == 3 || k == 6 || k == 8 || k == 10)
        {
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.fillRect (0.0f, (float) (hi - 1 - n) * rh, (float) getWidth(), rh);
        }
    }
    const double len = proc.lengthOf (proc.current);
    const double bpb = juce::jmax (1.0, proc.beatsPerBar.load());
    for (double b = 0.0; b <= len + 1e-6; b += 1.0)
    {
        const bool bar = std::fmod (b, bpb) < 1e-6;
        g.setColour (bar ? kLine2 : kLine);
        g.drawVerticalLine ((int) (b * ppb()), 0.0f, (float) getHeight());
    }

    const auto& sec = proc.cur();
    if (sec.imported.empty())
    {
        g.setColour (kGrey);
        g.setFont (14.0f);
        g.drawText (utf ("Importa un MIDI completo (melodía y acordes) con \"Importar MIDI completo\", o arrástralo aquí"),
                    getLocalBounds(), juce::Justification::centred, true);
        return;
    }
    for (auto& n : sec.imported)
    {
        auto r = rectOf (n.start, n.beats, n.note, lo, hi);
        g.setColour (n.melody ? kVioletB : (n.lead ? kVioletB.withAlpha (0.5f) : kTealB.withAlpha (0.45f)));
        g.fillRoundedRectangle (r, 2.0f);
        if (n.melody) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.3f); }
    }
    for (auto& n : sec.voice)                                  // 2ª voz generada
    {
        const auto r = rectOf (n.start, n.beats, n.note, lo, hi);
        g.setColour (kAmber);
        g.fillRoundedRectangle (r, 2.0f);
        if (n.sel) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.3f); }
    }
    if (playhead >= 0.0)
    {
        g.setColour (kText);
        g.fillRect ((float) playhead * ppb(), 0.0f, 2.0f, (float) getHeight());
    }
    if (selecting)
    {
        auto r = juce::Rectangle<float> (dragStart, dragNow);
        g.setColour (kVioletB.withAlpha (0.15f));
        g.fillRect (r);
        g.setColour (kVioletB);
        g.drawRect (r, 1.0f);
    }
}

void ImportRollView::mouseDown (const juce::MouseEvent& e)
{
    auto& im = proc.cur().imported;
    // Tocar cualquier nota la elige o la suelta: melodía, acordes o 2ª voz.
    const int v = voiceAt (e.position), i = v >= 0 ? -1 : noteAt (e.position);
    if (v >= 0 || i >= 0)
    {
        bool& flag = v >= 0 ? proc.cur().voice[(size_t) v].sel : im[(size_t) i].melody;
        const int pitch = v >= 0 ? proc.cur().voice[(size_t) v].note : im[(size_t) i].note;
        flag = ! flag;
        proc.sendNoteOn (pitch);
        juce::Component::SafePointer<ImportRollView> safe (this);
        juce::Timer::callAfterDelay (300, [safe, n = pitch]
                                     { if (safe != nullptr) safe->proc.sendNoteOff (n); });
        if (onChanged) onChanged();
        repaint();
        return;
    }
    // Arrastrar en un hueco: rectángulo. Con clic derecho o Mayús, desmarca.
    selecting = true;
    adding = ! (e.mods.isRightButtonDown() || e.mods.isShiftDown());
    dragStart = dragNow = e.position;
}

void ImportRollView::mouseDrag (const juce::MouseEvent& e)
{
    if (! selecting) return;
    dragNow = e.position;
    repaint();
}

void ImportRollView::mouseUp (const juce::MouseEvent&)
{
    if (! selecting) return;
    selecting = false;
    int lo, hi; range (lo, hi);
    const auto box = juce::Rectangle<float> (dragStart, dragNow);
    bool changed = false;
    if (box.getWidth() > 3.0f || box.getHeight() > 3.0f)
    {
        for (auto& v : proc.cur().voice)
            if (box.intersects (rectOf (v.start, v.beats, v.note, lo, hi)) && v.sel != adding)
            {
                v.sel = adding;
                changed = true;
            }
        for (auto& n : proc.cur().imported)
            if (box.intersects (rectOf (n.start, n.beats, n.note, lo, hi)) && n.melody != adding)
            {
                n.melody = adding;
                changed = true;
            }
    }
    if (changed && onChanged) onChanged();
    repaint();
}

// ================= VoiceChip =================
void VoiceChip::paint (juce::Graphics& g)
{
    using P = CompositorProcessor::DragPart;
    const int n = proc.countPart (part), chosen = proc.countPart (P::Selected);
    const auto name = part == P::Voice ? utf ("2ª voz")
                    : part == P::Selected ? juce::String ("Elegidas")
                    : (chosen > 0 ? utf ("Elegidas + 2ª voz") : utf ("Melodía + 2ª voz"));
    const bool has = n > 0 && (part != P::Both || ! proc.cur().voice.empty());
    drawDropZone (g, getLocalBounds(), has ? name + " (" + juce::String (n) + ")" : name,
                  part == P::Selected ? kVioletB : kAmber, has);
}

void VoiceChip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 8) return;
    dragging = true;
    using P = CompositorProcessor::DragPart;
    const auto file = CompositorProcessor::newDragFile ("Compositor " + proc.cur().name
                          + (part == P::Voice ? " 2a voz" : (part == P::Selected ? " elegidas" : " melodia y voz")));
    if (proc.writePart (file, part)) dragFile (file, this);
}

// ================= CompositorEditor =================
CompositorEditor::CompositorEditor (CompositorProcessor& p)
    : AudioProcessorEditor (&p), proc (p), circle (p, pal), grid (p), roll (p), chip (p), importRoll (p), voiceChip (p, CompositorProcessor::DragPart::Voice), selChip (p, CompositorProcessor::DragPart::Selected),
      bothChip (p, CompositorProcessor::DragPart::Both)
{
    auto sel = [] (juce::ComboBox& b, int id) { b.setSelectedId (id, juce::dontSendNotification); };

    // ---- barra superior ----
    for (int i = 0; i < 12; ++i) tonicBox.addItem (Theory::pitchName (i), i + 1);
    modeBox.addItem ("Mayor", 1);
    modeBox.addItem ("Menor", 2);
    harmonyBox.addItem (utf ("Armonía Clásica"), 1);
    harmonyBox.addItem (utf ("Armonía Ampliada"), 2);
    sevenBox.addItem (utf ("Séptimas: Nunca"), 1);
    sevenBox.addItem (utf ("Séptimas: Sugerir"), 2);
    sevenBox.addItem (utf ("Séptimas: Siempre"), 3);
    snapBox.addItem (utf ("Rejilla: 1 compás"), 1);
    snapBox.addItem (utf ("Rejilla: 1/2 compás"), 2);
    snapBox.addItem ("Rejilla: 1 tiempo", 3);
    snapBox.addItem ("Rejilla: 1/2 tiempo", 4);
    sel (snapBox, 3);
    sizeBox.addItem ("75%", 1);
    sizeBox.addItem ("100%", 2);
    sizeBox.addItem ("125%", 3);
    sizeBox.addItem ("150%", 4);
    sel (sizeBox, 2);
    loopToggle.setButtonText ("Loop");
    songToggle.setButtonText ("Tema completo");
    bpmLabel.setColour (juce::Label::textColourId, kGrey);
    bpmLabel.setJustificationType (juce::Justification::centredRight);

    tonicBox.onChange = [this]
    {
        const int nt = tonicBox.getSelectedId() - 1;
        const int d = nt - sec().tonic;
        for (auto& it : sec().items)
        {
            it.chord.rootPc = ((it.chord.rootPc + d) % 12 + 12) % 12;      // los acordes se transponen
            if (it.custom) for (auto& n : it.notes) n += d;
        }
        sec().tonic = nt;
        rebuildPalette();
        refreshAll();
    };
    modeBox.onChange = [this] { sec().minor = modeBox.getSelectedId() == 2; rebuildPalette(); refreshAll(); };
    harmonyBox.onChange = [this] { sec().ampliada = harmonyBox.getSelectedId() == 2; rebuildPalette(); refreshAll(); };
    sevenBox.onChange = [this]
    {
        sec().sevenths = sevenBox.getSelectedId() - 1;
        if (sec().sevenths != 1)
            for (auto& it : sec().items)
                if (! it.locked) { it.chord = Theory::withSeventh (it.chord, sec().sevenths == 2); it.custom = false; }
        rebuildPalette();
        refreshAll();
    };
    snapBox.onChange = [this] { grid.snapBeats = snapValue(); };
    sizeBox.onChange = [this]
    {
        static const float f[4] = { 0.75f, 1.0f, 1.25f, 1.5f };
        setScaleFactor (f[juce::jlimit (0, 3, sizeBox.getSelectedId() - 1)]);
    };
    loopToggle.onClick = [this] { proc.loop = loopToggle.getToggleState(); };
    songToggle.onClick = [this] { proc.wholeSong = songToggle.getToggleState(); proc.rebuild(); };
    playBtn.onClick = [this]
    {
        stopPreview();
        seq.clear();
        if (proc.playing.load()) { proc.pausePlayback(); return; }
        proc.rebuild();
        proc.startPlayback();
    };
    posSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    posSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    posSlider.setColour (juce::Slider::trackColourId, kAmber);
    posSlider.setColour (juce::Slider::thumbColourId, kAmber);
    posSlider.onValueChange = [this] { proc.seek (posSlider.getValue()); };
    posLabel.setColour (juce::Label::textColourId, kText);
    posLabel.setJustificationType (juce::Justification::centredRight);
    volSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    volSlider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    volSlider.setRange (0.0, 1.5);
    volSlider.setValue (proc.volume.load(), juce::dontSendNotification);
    volSlider.onValueChange = [this] { proc.volume = (float) volSlider.getValue(); };
    volLabel.setText ("Vol.", juce::dontSendNotification);
    mixLabel.setText ("Suena:", juce::dontSendNotification);
    for (auto* l : { &volLabel, &mixLabel }) l->setColour (juce::Label::textColourId, kGrey);
    auto mix = [this] (juce::ToggleButton& t, const juce::String& name, Colour c, std::atomic<bool>& flag)
    {
        t.setButtonText (name);
        t.setColour (juce::ToggleButton::textColourId, c);
        t.setColour (juce::ToggleButton::tickColourId, c);
        t.setToggleState (flag.load(), juce::dontSendNotification);
        t.onClick = [this, &t, &flag] { flag = t.getToggleState(); proc.rebuild(); };
    };
    mix (hearChordsT, "Acordes", kTealB, proc.hearChords);
    mix (hearMelodyT, utf ("Melodía"), kVioletB, proc.hearMelody);
    mix (hearVoiceT, utf ("2ª voz"), kAmber, proc.hearVoice);
    loopToggle.setToggleState (proc.loop.load(), juce::dontSendNotification);
    songToggle.setToggleState (proc.wholeSong.load(), juce::dontSendNotification);

    // ---- pestañas de la ventana ----
    static const char* viewNames[] = { "Acordes", "Editar", "Sugerencias", "Armonizar" };
    for (int i = 0; i < 4; ++i)
    {
        viewBtn[i].setButtonText (viewNames[i]);
        viewBtn[i].onClick = [this, i] { showView (i); };
        addAndMakeVisible (viewBtn[i]);
    }
    stopBtn.onClick = [this] { proc.stopPlayback(); stopPreview(); seq.clear(); };

    // ---- círculo y candidato ----
    circle.onPick = [this] (const Theory::Chord& c) { setCandidate (c); };
    candidateLabel.setColour (juce::Label::textColourId, kText);
    candidateLabel.setText (utf ("Elige un acorde para escucharlo"), juce::dontSendNotification);
    addBtn.setButtonText (utf ("Añadir a la progresión"));
    addBtn.setEnabled (false);
    addBtn.onClick = [this] { addCandidateAtEnd(); };

    // ---- secciones ----
    addSecBtn.setButtonText (utf ("+ Sección"));
    dupSecBtn.setButtonText ("Duplicar");
    delSecBtn.setButtonText ("Quitar");
    addSecBtn.onClick = [this]
    {
        juce::PopupMenu m;
        static const char* names[] = { "Intro", "Verso", "Pre-coro", "Coro", "Puente", "Outro" };
        for (int i = 0; i < 6; ++i) m.addItem (i + 1, names[i]);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addSecBtn), [this] (int r)
        {
            if (r <= 0) return;
            static const char* nm[] = { "Intro", "Verso", "Pre-coro", "Coro", "Puente", "Outro" };
            Theory::Section s;
            s.name = nm[r - 1];
            s.tonic = sec().tonic; s.minor = sec().minor; s.ampliada = sec().ampliada; s.sevenths = sec().sevenths;
            proc.sections.push_back (s);
            switchSection ((int) proc.sections.size() - 1);
        });
    };
    dupSecBtn.onClick = [this]
    {
        Theory::Section s = sec();
        s.name += " 2";
        proc.sections.insert (proc.sections.begin() + proc.current + 1, s);
        switchSection (proc.current + 1);
    };
    delSecBtn.onClick = [this]
    {
        if (proc.sections.size() < 2) return;
        proc.sections.erase (proc.sections.begin() + proc.current);
        switchSection (juce::jmin (proc.current, (int) proc.sections.size() - 1));
    };
    barsMinus.onClick = [this] { sec().bars = juce::jmax (1, sec().bars - 1); refreshAll(); };
    barsPlus.onClick = [this] { sec().bars += 1; refreshAll(); };
    barsLabel.setColour (juce::Label::textColourId, kGrey);

    // ---- rejilla y piano roll ----
    grid.onSelect = [this]
    {
        roll.selected = grid.selected;
        invalidateAlt();
        updateControls();
        roll.repaint();
    };
    grid.onEdited = [this] { roll.repaint(); updateControls(); };
    grid.onDelete = [this]
    {
        if (auto* it = selItem()) { sec().items.erase (sec().items.begin() + (it - sec().items.data())); selectItem (-1); refreshAll(); }
    };
    grid.onAddAt = [this] (double beat) { addCandidateAt (beat); };
    roll.onSelectItem = [this] (int i) { grid.selected = i; invalidateAlt(); updateControls(); grid.repaint(); };
    roll.onEdited = [this] (int i)
    {
        auto& it = sec().items[(size_t) i];
        Theory::Chord c;
        if (Theory::identify (it.notes, sec().tonic, sec().minor, c)) it.chord = c;
        invalidateAlt();
        updateControls();
        repaintAll();
        startPreview (it.notes);
    };

    // ---- controles del acorde seleccionado ----
    prevBtn.setButtonText ("< Anterior");
    nextBtn.setButtonText ("Siguiente >");
    lockBtn.setButtonText ("Fijar (candado)");
    sevenBtn.setButtonText (utf ("Séptima"));
    octDownBtn.setButtonText ("Octava -");
    octUpBtn.setButtonText ("Octava +");
    autoBtn.setButtonText ("Auto");
    delBtn.setButtonText ("Borrar");
    inversionBox.addItem ("Voz: Auto", 1);
    inversionBox.addItem ("Fundamental", 2);
    inversionBox.addItem (utf ("1ª inversión"), 3);
    inversionBox.addItem (utf ("2ª inversión"), 4);
    inversionBox.addItem (utf ("3ª inversión"), 5);
    sel (inversionBox, 1);
    infoLabel.setColour (juce::Label::textColourId, kText);
    infoLabel.setJustificationType (juce::Justification::topLeft);
    reasonLabel.setColour (juce::Label::textColourId, kAmber);

    prevBtn.onClick = [this] { stepAlt (-1); };
    nextBtn.onClick = [this] { stepAlt (+1); };
    lockBtn.onClick = [this] { if (auto* it = selItem()) { it->locked = lockBtn.getToggleState(); invalidateAlt(); repaintAll(); } };
    sevenBtn.onClick = [this]
    {
        if (auto* it = selItem())
        {
            it->chord = Theory::withSeventh (it->chord, it->chord.intervals.size() < 4);
            it->custom = false;
            invalidateAlt();
            proc.rebuild();
            updateControls();
            repaintAll();
            startPreview (it->notes);
        }
    };
    inversionBox.onChange = [this]
    {
        if (auto* it = selItem())
        {
            const int id = inversionBox.getSelectedId();
            if (id == 1) it->manualVoice = false;
            else { makeManual (*it); it->inversion = id - 2; }
            it->custom = false;
            proc.rebuild();
            updateControls();
            repaintAll();
            startPreview (it->notes);
        }
    };
    auto octStep = [this] (int d)
    {
        if (auto* it = selItem())
        {
            makeManual (*it);
            it->octave = juce::jlimit (-3, 3, it->octave + d);
            it->custom = false;
            proc.rebuild();
            updateControls();
            repaintAll();
            startPreview (it->notes);
        }
    };
    octDownBtn.onClick = [octStep] { octStep (-1); };
    octUpBtn.onClick = [octStep] { octStep (+1); };
    autoBtn.onClick = [this]
    {
        if (auto* it = selItem())
        {
            it->manualVoice = false; it->custom = false;
            proc.rebuild(); updateControls(); repaintAll(); startPreview (it->notes);
        }
    };
    delBtn.onClick = [this] { if (grid.onDelete) grid.onDelete(); };

    // ---- sugerencias ----
    simBox.addItem ("Parecido: Bajo", 1);
    simBox.addItem ("Parecido: Medio", 2);
    simBox.addItem ("Parecido: Alto", 3);
    sel (simBox, 2);
    suggestBtn.setButtonText ("Sugerir progresiones");
    moreBtn.setButtonText ("Sugerir otras 3");
    exportBtn.setButtonText ("Exportar .mid");
    suggestBtn.onClick = [this] { doSuggest (false); };
    moreBtn.onClick = [this] { doSuggest (true); };
    for (int i = 0; i < 3; ++i)
    {
        sugLabel[i].setColour (juce::Label::textColourId, kText);
        sugLabel[i].setJustificationType (juce::Justification::topLeft);
        sugLabel[i].setText ("-", juce::dontSendNotification);
        sugPlay[i].setButtonText ("Escuchar");
        sugUse[i].setButtonText ("Usar");
        sugPlay[i].onClick = [this, i] { playSuggestion (i); };
        sugUse[i].onClick = [this, i] { applySuggestion (i); };
    }
    exportBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Guardar MIDI",
                      juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                          .getChildFile (juce::File::createLegalFileName (sec().name) + ".mid"), "*.mid",
                      false, false, this);   // ventana dentro del plugin: en FL la nativa puede quedar oculta
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f != juce::File()) proc.writeMidiFile (f.withFileExtension ("mid"), songToggle.getToggleState());
                              });
    };

    // ---- armonizar melodía ----
    importMelBtn.setButtonText (utf ("Importar MIDI completo"));
    topVoiceBtn.setButtonText ("Voz superior");
    clearMelBtn.setButtonText (utf ("Desmarcar todo"));
    rulesBtn.setButtonText ("Ver reglas");
    removeVoiceBtn.setButtonText (utf ("Quitar 2ª voz"));
    style (removeVoiceBtn, "ghost", "trash");
    removeVoiceBtn.onClick = [this] { Harmonizer::removeVoice (sec()); harmonyChanged(); };
    addAndMakeVisible (removeVoiceBtn);
    dragLabel.setText ("Arrastra a FL:", juce::dontSendNotification);
    dragLabel.setFont (font (12.5f));
    dragLabel.setColour (juce::Label::textColourId, kGrey);
    addAndMakeVisible (dragLabel);
    rulesBtn.onClick = [this]
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, lastReportTitle, lastReport);
    };
    topVoiceBtn.onClick = [this]
    {
        Harmonizer::markTopVoice (sec().imported);
        harmonyChanged();
    };
    clearMelBtn.onClick = [this]
    {
        for (auto& n : sec().imported) n.melody = false;
        for (auto& v : sec().voice) v.sel = false;
        harmonyChanged();
    };
    importRoll.onChanged = [this] { harmonyChanged(); };
    harmonizeBtn.setButtonText ("Armonizar");
    for (int m = 0; m < 4; ++m)
        harmModeBox.addItem (Harmonizer::modeName ((Harmonizer::Mode) m), m + 1);
    for (int m = 0; m < 2; ++m)
        harmStyleBox.addItem (Harmonizer::styleName ((Harmonizer::Style) m), m + 1);
    harmStyleBox.onChange = [this] { sec().harmonyStyle = harmStyleBox.getSelectedId() - 1; };
    harmEntryBox.addItem ("Subida: entra a la mitad", 1);
    harmEntryBox.addItem (utf ("2ª voz desde el inicio"), 2);
    harmEntryBox.onChange = [this] { sec().harmonyEntry = harmEntryBox.getSelectedId() - 1; entryChanged = true; };
    addAndMakeVisible (harmEntryBox);
    addAndMakeVisible (harmStyleBox);
    harmModeBox.onChange = [this] { sec().harmonyMode = harmModeBox.getSelectedId() - 1; };
    harmLabel.setColour (juce::Label::textColourId, kGrey);
    harmLabel.setJustificationType (juce::Justification::topLeft);
    harmLabel.setMinimumHorizontalScale (1.0f);
    harmLabel.setFont (juce::Font (juce::FontOptions (12.0f)));
    importMelBtn.onClick = [this] { importMidi(); };
    harmonizeBtn.onClick = [this] { runHarmonizer(); };
    for (auto* c : std::initializer_list<juce::Component*> { &importMelBtn, &harmModeBox, &harmonizeBtn,
                                                              &harmLabel, &voiceChip, &selChip, &bothChip, &topVoiceBtn, &clearMelBtn,
                                                              &rulesBtn, &importRoll, &posSlider, &volSlider, &posLabel,
                                                              &mixLabel, &volLabel, &hearChordsT, &hearMelodyT, &hearVoiceT })
        addAndMakeVisible (c);

    for (auto* c : std::initializer_list<juce::Component*> { &tonicBox, &modeBox, &harmonyBox, &sevenBox, &snapBox, &sizeBox,
                                                              &loopToggle, &songToggle, &playBtn, &stopBtn, &bpmLabel,
                                                              &circle, &candidateLabel, &addBtn,
                                                              &addSecBtn, &dupSecBtn, &delSecBtn, &barsMinus, &barsPlus, &barsLabel,
                                                              &grid, &roll,
                                                              &prevBtn, &nextBtn, &lockBtn, &sevenBtn, &inversionBox, &octDownBtn,
                                                              &octUpBtn, &autoBtn, &delBtn, &infoLabel, &reasonLabel,
                                                              &baseBox, &simBox, &suggestBtn, &moreBtn, &exportBtn, &chip })
        addAndMakeVisible (c);
    for (int i = 0; i < 3; ++i) { addAndMakeVisible (sugLabel[i]); addAndMakeVisible (sugPlay[i]); addAndMakeVisible (sugUse[i]); }

    undoBtn.onClick = [this] { stepHistory (true); };
    redoBtn.onClick = [this] { stepHistory (false); };
    undoBtn.setTooltip ("Deshacer (Ctrl+Z)");
    redoBtn.setTooltip ("Rehacer (Ctrl+Y)");
    style (undoBtn, "ghost", "undo");
    style (redoBtn, "ghost", "redo");
    for (auto* b : { &undoBtn, &redoBtn }) { b->setEnabled (false); addAndMakeVisible (b); }
    setWantsKeyboardFocus (true);
    if (proc.stateLoaded.exchange (false)) proc.clearHistory();
    else proc.commitHistory();

    // ---- estilo ----
    static const char* viewIcons[] = { "music", "pencil", "lightbulb", "wand" };
    for (int i = 0; i < 4; ++i) style (viewBtn[i], "tab", viewIcons[i]);
    playBtn.setButtonText ("Reproducir");
    style (playBtn, "primary", "play");
    style (stopBtn, "", "square");
    style (addBtn, "primary", "plus");
    style (harmonizeBtn, "primary", "wand");
    style (suggestBtn, "primary", "lightbulb");
    style (moreBtn, "", "repeat");
    style (importMelBtn, "", "upload");
    style (exportBtn, "", "download");
    style (addSecBtn, "ghost", "plus");
    style (dupSecBtn, "ghost", "copy");
    style (delSecBtn, "ghost", "trash");
    style (delBtn, "", "trash");
    style (rulesBtn, "ghost");
    addSecBtn.setButtonText (utf ("Sección"));
    for (auto& b : sugPlay) style (b, "", "play");
    for (auto& l : sugLabel)
    {
        l.setText (utf ("Todavía no hay sugerencia"), juce::dontSendNotification);
        l.setFont (font (14.5f));
        l.setJustificationType (juce::Justification::centredLeft);
    }
    loopToggle.setButtonText ("Repetir");
    loopToggle.setColour (juce::ToggleButton::tickColourId, kText);
    songToggle.setColour (juce::ToggleButton::tickColourId, kText);
    volLabel.setText ({}, juce::dontSendNotification);
    volLabel.setInterceptsMouseClicks (false, false);
    candidateLabel.setFont (font (13.5f));
    infoLabel.setFont (font (13.0f));
    infoLabel.setColour (juce::Label::textColourId, kGrey);

    syncTopBar();
    rebuildTabs();
    updateControls();

    const int w0 = proc.uiW, h0 = proc.uiH;             // antes de que resized() los cambie
    setResizable (true, true);
    setResizeLimits (780, 500, 2400, 1500);
    showView (sec().imported.empty() ? ChordsView : HarmonyView);
    setSize (juce::jlimit (780, 2400, w0), juce::jlimit (500, 1500, h0));
    repaintAll();
    startTimerHz (30);
}

CompositorEditor::~CompositorEditor()
{
    stopTimer();
    stopPreview();
}

// ---------- utilidades ----------
Theory::Item* CompositorEditor::selItem()
{
    if (grid.selected >= 0 && grid.selected < (int) sec().items.size()) return &sec().items[(size_t) grid.selected];
    return nullptr;
}

std::vector<size_t> CompositorEditor::sortedIdx()
{
    std::vector<size_t> o (sec().items.size());
    std::iota (o.begin(), o.end(), (size_t) 0);
    std::stable_sort (o.begin(), o.end(), [this] (size_t a, size_t b) { return sec().items[a].start < sec().items[b].start; });
    return o;
}

std::vector<int> CompositorEditor::lastNotes()
{
    auto o = sortedIdx();
    return o.empty() ? std::vector<int>() : sec().items[o.back()].notes;
}

double CompositorEditor::snapValue() const
{
    const double bpb = proc.beatsPerBar.load();
    switch (snapBox.getSelectedId())
    {
        case 1: return bpb;
        case 2: return bpb / 2.0;
        case 4: return 0.5;
        default: return 1.0;
    }
}

void CompositorEditor::syncTopBar()
{
    auto& s = sec();
    tonicBox.setSelectedId (s.tonic + 1, juce::dontSendNotification);
    modeBox.setSelectedId (s.minor ? 2 : 1, juce::dontSendNotification);
    harmonyBox.setSelectedId (s.ampliada ? 2 : 1, juce::dontSendNotification);
    sevenBox.setSelectedId (s.sevenths + 1, juce::dontSendNotification);

    baseBox.clear (juce::dontSendNotification);
    baseBox.addItem ("Sugerir desde cero", 1);
    for (int i = 0; i < (int) proc.sections.size(); ++i)
        if (i != proc.current) baseBox.addItem ("Basada en: " + proc.sections[(size_t) i].name, 2 + i);
    baseBox.setSelectedId (1, juce::dontSendNotification);

    rebuildPalette();
}

void CompositorEditor::rebuildPalette()
{
    auto& s = sec();
    pal = Theory::palette (s.tonic, s.minor, s.sevenths == 2, s.ampliada);
    paletteButtons.clear();
    for (int i = 0; i < (int) pal.size(); ++i)
    {
        const auto& c = pal[(size_t) i];
        auto* b = paletteButtons.add (new juce::TextButton (c.degree + "   " + c.name()));
        style (*b, "chord");
        b->setColour (juce::TextButton::buttonColourId, c.isColor ? kViolet : kTeal);
        b->onClick = [this, i] { if (i < (int) pal.size()) setCandidate (pal[(size_t) i]); };
        addChildComponent (b);
        b->setVisible (view == ChordsView);
    }
    hasCandidate = false;
    addBtn.setEnabled (false);
    candidateLabel.setText (utf ("Elige un acorde para escucharlo"), juce::dontSendNotification);
    circle.hiRoot = -1;
    circle.repaint();
    resized();
}

void CompositorEditor::rebuildTabs()
{
    tabs.clear();
    for (int i = 0; i < (int) proc.sections.size(); ++i)
    {
        auto* b = tabs.add (new juce::TextButton (proc.sections[(size_t) i].name));
        const bool on = i == proc.current;
        style (*b, "section");
        setActive (*b, on);
        b->onClick = [this, i] { switchSection (i); };
        addAndMakeVisible (b);
    }
    resized();
}

void CompositorEditor::switchSection (int i)
{
    proc.current = juce::jlimit (0, (int) proc.sections.size() - 1, i);
    grid.selected = roll.selected = -1;
    lastReport.clear();
    entryChanged = false;
    invalidateAlt();
    if (! proc.wholeSong.load()) proc.stopPlayback();
    proc.rebuild();
    syncTopBar();
    rebuildTabs();
    updateControls();
    repaintAll();
}

// Las secciones cambiaron de golpe (deshacer, rehacer o proyecto cargado): se refresca todo.
void CompositorEditor::afterStateChange()
{
    stopPreview();
    seq.clear();
    grid.selected = roll.selected = -1;
    lastReport.clear();
    entryChanged = false;
    invalidateAlt();
    syncTopBar();
    rebuildTabs();
    updateControls();
    repaintAll();
}

void CompositorEditor::stepHistory (bool back)
{
    if (back ? proc.undo() : proc.redo()) afterStateChange();
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
}

bool CompositorEditor::keyPressed (const juce::KeyPress& k)
{
    const auto cmd = juce::ModifierKeys::commandModifier;
    if (k == juce::KeyPress ('z', cmd, 0)) { stepHistory (true); return true; }
    if (k == juce::KeyPress ('y', cmd, 0) || k == juce::KeyPress ('z', cmd | juce::ModifierKeys::shiftModifier, 0))
    {
        stepHistory (false);
        return true;
    }
    return false;
}

void CompositorEditor::repaintAll()
{
    grid.snapBeats = snapValue();
    barsLabel.setText (juce::String (sec().bars) + " compases", juce::dontSendNotification);
    grid.repaint();
    roll.repaint();
    circle.repaint();
}

void CompositorEditor::refreshAll()
{
    proc.rebuild();
    invalidateAlt();
    updateControls();
    repaintAll();
}

void CompositorEditor::selectItem (int idx)
{
    grid.selected = roll.selected = idx;
    invalidateAlt();
    updateControls();
    repaintAll();
}

void CompositorEditor::updateControls()
{
    updateHarmonyPanel();
    auto* it = selItem();
    const bool has = it != nullptr;
    for (auto* c : std::initializer_list<juce::Component*> { &prevBtn, &nextBtn, &lockBtn, &sevenBtn, &inversionBox,
                                                              &octDownBtn, &octUpBtn, &autoBtn, &delBtn })
        c->setEnabled (has);

    lockBtn.setToggleState (has && it->locked, juce::dontSendNotification);
    inversionBox.setSelectedId (has ? (it->manualVoice ? it->inversion + 2 : 1) : 1, juce::dontSendNotification);

    if (! has)
    {
        infoLabel.setText (utf ("Selecciona un acorde en la rejilla. Arrastra el borde derecho para cambiar su largo, "
                                "arrastra el bloque para moverlo y haz doble clic en un hueco para añadir el candidato."),
                           juce::dontSendNotification);
        return;
    }
    const juce::String sep = utf (" · ");
    juce::String notes;
    for (int n : it->notes) notes += Theory::noteName (n) + " ";
    infoLabel.setText (it->chord.name() + sep + it->chord.degree + sep + Theory::functionName (Theory::functionOf (it->chord.degree))
                           + sep + juce::String (it->beats, 1) + " tiempos\nNotas: " + notes,
                       juce::dontSendNotification);
}

// ---------- candidato y progresión ----------
void CompositorEditor::setCandidate (const Theory::Chord& c)
{
    candidate = c;
    hasCandidate = true;
    addBtn.setEnabled (true);
    candidateLabel.setText (utf ("Candidato: ") + c.name() + utf (" · ") + c.degree, juce::dontSendNotification);
    circle.hiRoot = c.rootPc;
    circle.hiSuffix = c.suffix;
    circle.repaint();
    const auto last = lastNotes();
    startPreview (Theory::voiceAuto (c, last.empty() ? nullptr : &last));     // solo escucha, no se añade
}

void CompositorEditor::addCandidateAtEnd()
{
    if (! hasCandidate) return;
    const double snapv = snapValue();
    double end = 0.0;
    for (auto& it : sec().items) end = juce::jmax (end, it.start + it.beats);
    Theory::Item it;
    it.chord = candidate;
    it.start = std::ceil (end / snapv - 1e-9) * snapv;
    it.beats = proc.beatsPerBar.load();
    sec().items.push_back (it);
    proc.rebuild();
    selectItem ((int) sec().items.size() - 1);
    startPreview (sec().items.back().notes);
}

void CompositorEditor::addCandidateAt (double beat)
{
    if (! hasCandidate) return;
    double len = proc.beatsPerBar.load();
    for (auto& it : sec().items)
    {
        if (beat > it.start + 1e-6 && beat < it.start + it.beats - 1e-6) return;
        if (it.start >= beat - 1e-6) len = juce::jmin (len, it.start - beat);
    }
    if (len < snapValue() - 1e-6) return;
    Theory::Item it;
    it.chord = candidate;
    it.start = beat;
    it.beats = len;
    sec().items.push_back (it);
    proc.rebuild();
    selectItem ((int) sec().items.size() - 1);
    startPreview (sec().items.back().notes);
}

void CompositorEditor::makeManual (Theory::Item& it)
{
    if (it.manualVoice) return;
    it.manualVoice = true;
    it.inversion = Theory::inversionOf (it.chord, it.notes);
    const auto m = Theory::voiceManual (it.chord, it.inversion, 0);
    it.octave = it.notes.empty() ? 0 : (it.notes.front() - m.front()) / 12;
}

void CompositorEditor::stepAlt (int dir)
{
    auto* it = selItem();
    if (it == nullptr) return;
    if (it->locked)
    {
        reasonLabel.setText (utf ("Acorde fijado: quita el candado para cambiarlo"), juce::dontSendNotification);
        return;
    }

    if (alt.section != proc.current || alt.item != grid.selected)
    {
        auto order = sortedIdx();
        const Theory::Chord* prevC = nullptr;
        const Theory::Chord* nextC = nullptr;
        for (size_t k = 0; k < order.size(); ++k)
            if ((int) order[k] == grid.selected)
            {
                if (k > 0) prevC = &sec().items[order[k - 1]].chord;
                if (k + 1 < order.size()) nextC = &sec().items[order[k + 1]].chord;
            }
        const auto palette = Theory::palette (sec().tonic, sec().minor, sec().sevenths == 2, sec().ampliada);
        juce::StringArray reasons;
        auto ranked = Theory::rankAlternatives (palette, prevC, it->chord, nextC, &reasons);

        alt.section = proc.current;
        alt.item = grid.selected;
        alt.chords.clear();
        alt.reasons.clear();
        alt.chords.push_back (it->chord);
        alt.reasons.add (utf ("acorde original"));
        for (size_t k = 0; k < ranked.size(); ++k)
        {
            alt.chords.push_back (sec().sevenths == 1 ? Theory::autoSeventhOne (ranked[k]) : ranked[k]);
            alt.reasons.add (reasons[(int) k]);
        }
        alt.pos = 0;
    }

    const int n = (int) alt.chords.size();
    alt.pos = ((alt.pos + dir) % n + n) % n;
    it->chord = alt.chords[(size_t) alt.pos];
    it->custom = false;
    proc.rebuild();
    reasonLabel.setText ("(" + juce::String (alt.pos) + "/" + juce::String (n - 1) + ") " + alt.reasons[alt.pos],
                         juce::dontSendNotification);
    updateControls();
    repaintAll();
    startPreview (it->notes);
}

// ---------- sugerencias ----------
void CompositorEditor::doSuggest (bool more)
{
    sugRound = more ? sugRound + 1 : 0;

    std::vector<Theory::Chord> baseChords;
    const int baseId = baseBox.getSelectedId();
    if (baseId >= 2)
    {
        const int bi = baseId - 2;
        if (bi != proc.current && bi < (int) proc.sections.size())
        {
            auto items = proc.sections[(size_t) bi].items;
            std::stable_sort (items.begin(), items.end(), [] (const Theory::Item& a, const Theory::Item& b) { return a.start < b.start; });
            const int d = sec().tonic - proc.sections[(size_t) bi].tonic;
            for (auto& it : items)
            {
                auto c = it.chord;
                c.rootPc = ((c.rootPc + d) % 12 + 12) % 12;
                baseChords.push_back (c);
            }
        }
    }
    const int count = sec().items.empty() ? 4 : (int) sec().items.size();
    sugg = Theory::suggest (sec(), baseChords.empty() ? nullptr : &baseChords, simBox.getSelectedId() - 1, sugRound, count);

    const juce::String sep = utf (" · ");
    for (int i = 0; i < 3; ++i)
    {
        juce::StringArray names;
        if (i < (int) sugg.size()) for (auto& c : sugg[(size_t) i].chords) names.add (c.name());
        sugLabel[i].setText (i < (int) sugg.size() ? sugg[(size_t) i].label + "\n" + names.joinIntoString (sep) : juce::String ("-"),
                             juce::dontSendNotification);
    }
}

void CompositorEditor::applySuggestion (int i)
{
    if (i >= (int) sugg.size()) return;
    const auto& chords = sugg[(size_t) i].chords;
    const auto order = sortedIdx();
    const double bpb = proc.beatsPerBar.load();

    for (size_t k = 0; k < chords.size(); ++k)
    {
        if (k < order.size())
        {
            auto& it = sec().items[order[k]];
            if (! it.locked) { it.chord = chords[k]; it.custom = false; }     // los acordes con candado no se tocan
        }
        else
        {
            double end = 0.0;
            for (auto& x : sec().items) end = juce::jmax (end, x.start + x.beats);
            Theory::Item it;
            it.chord = chords[k];
            it.start = end;
            it.beats = bpb;
            sec().items.push_back (it);
        }
    }
    refreshAll();
    playSuggestion (i);
}

void CompositorEditor::playSuggestion (int i)
{
    if (i >= (int) sugg.size()) return;
    seq.clear();
    std::vector<int> prev;
    bool has = false;
    for (auto& c : sugg[(size_t) i].chords)
    {
        auto n = Theory::voiceAuto (c, has ? &prev : nullptr);
        seq.push_back (n);
        prev = n;
        has = true;
    }
    seqIdx = 0;
    seqMs = juce::jlimit (300, 4000, (int) (proc.beatsPerBar.load() * 60000.0 / juce::jmax (30.0, proc.bpm.load())));
    seqNextAt = juce::Time::getMillisecondCounter();
}

void CompositorEditor::startPreview (const std::vector<int>& notes, int ms)
{
    stopPreview();
    previewNotes = notes;
    for (int n : previewNotes) proc.sendNoteOn (n);
    previewOffAt = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
}

void CompositorEditor::stopPreview()
{
    for (int n : previewNotes) proc.sendNoteOff (n);
    previewNotes.clear();
}

void CompositorEditor::timerCallback()
{
    double ph = -1.0;
    if (proc.playing.load() || proc.playBeat.load() > 0.0)
    {
        double b = proc.playBeat.load();
        if (proc.wholeSong.load())
        {
            b -= proc.sectionOffset (proc.current);
            if (b < 0.0 || b >= proc.lengthOf (proc.current)) b = -1.0;
        }
        ph = b;
    }
    if (ph != grid.playhead || ph >= 0.0)
    {
        grid.playhead = roll.playhead = importRoll.playhead = ph;
        grid.repaint();
        roll.repaint();
        importRoll.repaint();
    }
    const bool isPlaying = proc.playing.load();
    if (playBtn.getButtonText() != (isPlaying ? "Pausa" : "Reproducir"))
    {
        style (playBtn, "primary", isPlaying ? "pause" : "play");
        playBtn.setButtonText (isPlaying ? "Pausa" : "Reproducir");
    }
    posSlider.setRange (0.0, juce::jmax (1.0, proc.playLength()));
    if (! posSlider.isMouseButtonDown()) posSlider.setValue (proc.playBeat.load(), juce::dontSendNotification);
    {
        const double bpb = juce::jmax (1.0, proc.beatsPerBar.load()), b = proc.playBeat.load();
        posLabel.setText (utf ("Compás ") + juce::String ((int) (b / bpb) + 1) + "." + juce::String ((int) std::fmod (b, bpb) + 1),
                          juce::dontSendNotification);
    }
    bpmLabel.setText ("BPM: " + juce::String (proc.bpm.load(), 1), juce::dontSendNotification);

    if (proc.needsRebuild.exchange (false)) refreshAll();

    if (proc.stateLoaded.exchange (false)) { proc.clearHistory(); afterStateChange(); }
    // Un paso por gesto: mientras se arrastra con el ratón no se guarda nada.
    if (++historyTick >= 6 && ! juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
    {
        historyTick = 0;
        proc.commitHistory();
    }
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());

    const auto now = juce::Time::getMillisecondCounter();
    if (! seq.empty() && now >= seqNextAt)
    {
        if (seqIdx < seq.size())
        {
            startPreview (seq[seqIdx], seqMs - 40);
            seqNextAt = now + (juce::uint32) seqMs;
            ++seqIdx;
        }
        else seq.clear();
    }
    if (! previewNotes.empty() && now > previewOffAt) stopPreview();
}

void CompositorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);

    auto br = brandArea.toFloat();
    drawIcon (g, "audio", br.removeFromLeft (20.0f).withSizeKeepingCentre (20.0f, 20.0f), kTealB);
    g.setColour (kText);
    g.setFont (font (16.5f, true));
    g.drawText ("Compositor", br.withTrimmedLeft (7.0f), juce::Justification::centredLeft, false);

    for (auto r : { leftCol, centerCol, playerBar }) drawPanel (g, r);

    if (view == SuggestView)
        for (auto& r : sugCard)
        {
            g.setColour (kRaised.withAlpha (0.55f));
            g.fillRoundedRectangle (r.toFloat(), 9.0f);
            g.setColour (kTealB);
            g.fillRoundedRectangle ((float) r.getX() + 9.0f, (float) r.getY() + 12.0f, 3.0f, (float) r.getHeight() - 24.0f, 1.5f);
        }
    if (view == HarmonyView)                             // leyenda de colores
    {
        auto l = legendArea.toFloat();
        const std::pair<juce::String, Colour> keys[] = { { "Elegidas", kVioletB }, { utf ("Melodía"), kVioletB.withAlpha (0.5f) },
                                                         { "Acordes", kTealB.withAlpha (0.55f) },
                                                         { utf ("2ª voz"), kAmber } };
        g.setFont (font (12.0f));
        for (auto& k : keys)
        {
            g.setColour (k.second);
            g.fillRoundedRectangle (l.removeFromLeft (12.0f).withSizeKeepingCentre (12.0f, 7.0f), 2.0f);
            g.setColour (kGrey);
            g.drawText (k.first, l.removeFromLeft (70.0f).withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
        }
        g.drawText (utf ("Toca o encierra notas para elegirlas"), l, juce::Justification::centredRight, true);
    }
    drawIcon (g, "volume", volLabel.getBounds().toFloat().withSizeKeepingCentre (16.0f, 16.0f), kGrey);
}

void CompositorEditor::showView (int v)
{
    view = juce::jlimit (0, 3, v);
    for (int i = 0; i < 4; ++i)
    {
        setActive (viewBtn[i], i == view);
    }
    auto show = [] (bool on, std::initializer_list<juce::Component*> cs) { for (auto* c : cs) c->setVisible (on); };
    show (view == ChordsView, { &circle, &candidateLabel, &addBtn, &harmonyBox, &sevenBox, &chip, &exportBtn });
    for (auto* b : paletteButtons) b->setVisible (view == ChordsView);
    show (view == ChordsView || view == EditView, { &grid, &snapBox, &barsMinus, &barsPlus, &barsLabel, &infoLabel });
    show (view == EditView, { &roll, &prevBtn, &nextBtn, &lockBtn, &sevenBtn, &inversionBox, &octDownBtn, &octUpBtn,
                              &autoBtn, &delBtn, &reasonLabel });
    show (view == SuggestView, { &baseBox, &simBox, &suggestBtn, &moreBtn });
    for (int i = 0; i < 3; ++i) show (view == SuggestView, { &sugLabel[i], &sugPlay[i], &sugUse[i] });
    show (view == HarmonyView, { &importRoll, &importMelBtn, &topVoiceBtn, &clearMelBtn, &harmStyleBox, &harmEntryBox, &harmModeBox,
                                 &harmonizeBtn, &harmLabel, &rulesBtn, &removeVoiceBtn, &voiceChip, &selChip, &bothChip, &dragLabel });

    const bool imp = view == HarmonyView;
    if (proc.preferImported.exchange (imp) != imp) proc.rebuild();
    resized();
    repaint();
}

void CompositorEditor::resized()
{
    if (getWidth() < 780 || getHeight() < 500) return;   // aún se está construyendo
    proc.uiW = getWidth();
    proc.uiH = getHeight();
    auto area = getLocalBounds().reduced (8);
    auto left = [] (juce::Rectangle<int>& r, juce::Component& c, int w) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (5); };

    // marca, pestañas y tonalidad
    auto top = area.removeFromTop (34);
    brandArea = top.removeFromLeft (118).withTrimmedLeft (4);
    top.removeFromLeft (10);
    sizeBox.setBounds (top.removeFromRight (74).reduced (0, 3));  top.removeFromRight (5);
    modeBox.setBounds (top.removeFromRight (84).reduced (0, 3));  top.removeFromRight (5);
    tonicBox.setBounds (top.removeFromRight (64).reduced (0, 3)); top.removeFromRight (10);
    const int vw = juce::jmin (126, top.getWidth() / 4 - 4);
    for (auto& b : viewBtn) left (top, b, vw);
    area.removeFromTop (6);

    // secciones de la canción
    auto secRow = area.removeFromTop (26);
    delSecBtn.setBounds (secRow.removeFromRight (80)); secRow.removeFromRight (4);
    dupSecBtn.setBounds (secRow.removeFromRight (94)); secRow.removeFromRight (4);
    addSecBtn.setBounds (secRow.removeFromRight (90)); secRow.removeFromRight (4);
    const bool wide = getWidth() >= 880;                 // en ventana pequeña, solo los iconos
    redoBtn.setButtonText (wide ? "Rehacer" : "");
    undoBtn.setButtonText (wide ? "Deshacer" : "");
    redoBtn.setBounds (secRow.removeFromRight (wide ? 92 : 32)); secRow.removeFromRight (2);
    undoBtn.setBounds (secRow.removeFromRight (wide ? 98 : 32)); secRow.removeFromRight (8);
    const int tw = tabs.isEmpty() ? 80 : juce::jmin (96, secRow.getWidth() / tabs.size() - 5);
    for (auto* t : tabs) left (secRow, *t, tw);
    area.removeFromTop (6);

    // reproductor, siempre visible
    playerBar = area.removeFromBottom (68);
    area.removeFromBottom (6);
    {
        auto pl = playerBar.reduced (8, 5);
        auto a = pl.removeFromTop (28);
        left (a, playBtn, 116);
        left (a, stopBtn, 92);
        posLabel.setBounds (a.removeFromRight (100));
        posSlider.setBounds (a);
        pl.removeFromTop (4);
        left (pl, mixLabel, 54);
        left (pl, hearChordsT, 92);
        left (pl, hearMelodyT, 92);
        left (pl, hearVoiceT, 82);
        left (pl, loopToggle, 88);
        left (pl, songToggle, 128);
        bpmLabel.setBounds (pl.removeFromRight (80));
        volLabel.setBounds (pl.removeFromLeft (24));
        volSlider.setBounds (pl.removeFromLeft (juce::jmin (160, pl.getWidth())));
    }

    leftCol = centerCol = {};
    if (view == ChordsView || view == HarmonyView)
    {
        leftCol = area.removeFromLeft (view == ChordsView ? 270 : 230);
        area.removeFromLeft (6);
    }
    centerCol = area;
    auto l = leftCol.reduced (8), c = centerCol.reduced (8);

    if (view == ChordsView)
    {
        const int cols = 3, gap = 4;
        const int rows = juce::jmax (1, (paletteButtons.size() + cols - 1) / cols);
        const int bh = 24;
        addBtn.setBounds (l.removeFromBottom (28));         l.removeFromBottom (2);
        candidateLabel.setBounds (l.removeFromBottom (22)); l.removeFromBottom (2);
        auto palArea = l.removeFromBottom (rows * (bh + gap));
        const int bw = (palArea.getWidth() - gap * (cols - 1)) / cols;
        for (int i = 0; i < paletteButtons.size(); ++i)
            paletteButtons[i]->setBounds (palArea.getX() + (i % cols) * (bw + gap), palArea.getY() + (i / cols) * (bh + gap), bw, bh);
        circle.setBounds (l);

        auto o = c.removeFromTop (28);
        left (o, harmonyBox, (o.getWidth() - 10) / 2);
        sevenBox.setBounds (o);
        c.removeFromTop (6);
        auto e = c.removeFromBottom (38);
        exportBtn.setBounds (e.removeFromRight (110)); e.removeFromRight (6);
        chip.setBounds (e);
        c.removeFromBottom (6);
    }
    if (view == ChordsView || view == EditView)
    {
        auto o = c.removeFromTop (26);
        snapBox.setBounds (o.removeFromRight (160));
        left (o, barsLabel, 100);
        left (o, barsMinus, 28);
        left (o, barsPlus, 28);
        c.removeFromTop (6);
        if (view == ChordsView)
        {
            grid.setBounds (c.removeFromTop (juce::jmin (240, c.getHeight() - 54)));
            c.removeFromTop (4);
            infoLabel.setBounds (c.removeFromTop (50));
        }
    }
    if (view == EditView)
    {
        grid.setBounds (c.removeFromTop (86)); c.removeFromTop (6);
        auto r1 = c.removeFromTop (26);
        const int w = (r1.getWidth() - 8 * 5) / 20;
        left (r1, prevBtn, w * 5 / 2);   left (r1, nextBtn, w * 5 / 2);
        left (r1, inversionBox, w * 3);  left (r1, octDownBtn, w * 2); left (r1, octUpBtn, w * 2);
        left (r1, sevenBtn, w * 2);      left (r1, autoBtn, w * 3 / 2); left (r1, delBtn, w * 3 / 2);
        lockBtn.setBounds (r1);
        c.removeFromTop (2);
        auto r2 = c.removeFromTop (38);
        reasonLabel.setBounds (r2.removeFromRight (r2.getWidth() / 3));
        infoLabel.setBounds (r2);
        c.removeFromTop (2);
        roll.setBounds (c);
    }
    if (view == SuggestView)
    {
        auto o = c.removeFromTop (30);
        const int w = (o.getWidth() - 15) / 4;
        left (o, baseBox, w); left (o, simBox, w); left (o, suggestBtn, w); moreBtn.setBounds (o);
        c.removeFromTop (12);
        const int h = juce::jmin (76, c.getHeight() / 3);
        for (int i = 0; i < 3; ++i)
        {
            auto row = c.removeFromTop (h).withTrimmedBottom (8);
            sugCard[i] = row;
            row = row.withTrimmedLeft (18).withTrimmedRight (12);
            auto bt = row.removeFromRight (200).withSizeKeepingCentre (200, 30);
            sugPlay[i].setBounds (bt.removeFromLeft (112)); bt.removeFromLeft (6);
            sugUse[i].setBounds (bt);
            sugLabel[i].setBounds (row);
        }
    }
    if (view == HarmonyView)
    {
        auto down = [&] (juce::Component& x, int h) { x.setBounds (l.removeFromTop (h)); l.removeFromTop (6); };
        down (importMelBtn, 30);
        auto mb = l.removeFromTop (26); l.removeFromTop (6);
        left (mb, topVoiceBtn, (mb.getWidth() - 5) / 2);
        clearMelBtn.setBounds (mb);
        down (harmStyleBox, 28);
        down (harmModeBox, 28);
        down (harmEntryBox, 28);
        down (harmonizeBtn, 34);
        auto rb = l.removeFromBottom (26); l.removeFromBottom (6);
        left (rb, rulesBtn, 82);
        removeVoiceBtn.setBounds (rb);
        harmLabel.setBounds (l);
        auto db = c.removeFromBottom (34); c.removeFromBottom (4);
        left (db, dragLabel, 88);
        const int dw = (db.getWidth() - 10) / 10;
        left (db, voiceChip, dw * 3);
        left (db, selChip, dw * 3);
        bothChip.setBounds (db);
        legendArea = c.removeFromBottom (18); c.removeFromBottom (4);
        importRoll.setBounds (c);
    }
}

// ================= Armonizar melodía =================
// Cambió la selección. La 2ª voz ya hecha no se toca: lo nuevo se suma al armonizar.
void CompositorEditor::harmonyChanged()
{
    proc.rebuild();
    updateHarmonyPanel();
}

void CompositorEditor::updateHarmonyPanel()
{
    auto& s = sec();
    harmModeBox.setSelectedId (juce::jlimit (0, 3, s.harmonyMode) + 1, juce::dontSendNotification);
    harmEntryBox.setSelectedId (juce::jlimit (0, 1, s.harmonyEntry) + 1, juce::dontSendNotification);
    harmStyleBox.setSelectedId (juce::jlimit (0, 1, s.harmonyStyle) + 1, juce::dontSendNotification);
    int marked = 0, lead = 0, voiceSel = 0;
    for (auto& v : s.voice) if (v.sel) ++voiceSel;
    for (auto& n : s.imported) { if (n.melody) ++marked; else if (n.lead) ++lead; }
    const bool has = ! s.voice.empty();
    harmonizeBtn.setEnabled (marked + lead > 0);
    harmonizeBtn.setButtonText (! has ? juce::String ("Armonizar")
                                      : (marked > 0 ? "Armonizar " + juce::String (marked) + (marked == 1 ? " elegida" : " elegidas")
                                                    : juce::String ("Volver a armonizar")));
    topVoiceBtn.setEnabled (! s.imported.empty());
    clearMelBtn.setEnabled (marked + voiceSel > 0);
    removeVoiceBtn.setEnabled (has);
    hearMelodyT.setEnabled (marked + lead > 0);
    hearVoiceT.setEnabled (has);
    rulesBtn.setEnabled (has && lastReport.isNotEmpty());
    juce::String t;
    if (s.imported.empty())
        t = utf ("Importa el MIDI completo (melodía y acordes) y toca las notas de la melodía.");
    else
    {
        t = juce::String (marked + voiceSel) + (marked + voiceSel == 1 ? " nota elegida" : " notas elegidas") + utf (" · ");
        t += has ? juce::String ((int) s.voice.size()) + utf (" de 2ª voz, desde el compás ")
                       + juce::String ((int) (s.voice.front().start / juce::jmax (1.0, proc.beatsPerBar.load())) + 1)
                 : utf ("sin 2ª voz");
        t += utf (" · ") + Theory::pitchName (s.tonic) + (s.minor ? " menor" : " mayor");
    }
    harmLabel.setText (t, juce::dontSendNotification);
    voiceChip.repaint();
    selChip.repaint();
    bothChip.repaint();
    importRoll.repaint();
}

void CompositorEditor::importMidi()
{
    // Selector dentro de la ventana del plugin: el nativo de Windows puede abrirse
    // detrás de FL Studio y parecer que no hace nada.
    chooser = std::make_unique<juce::FileChooser> (utf ("Importar MIDI completo"),
                  juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mid;*.midi",
                  false, false, this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f != juce::File()) loadMidiFile (f);
    });
}

bool CompositorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) return true;
    return false;
}

void CompositorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi")) { loadMidiFile (juce::File (f)); return; }
}

void CompositorEditor::loadMidiFile (const juce::File& f)
{
    {
        juce::String err;
        auto notes = Harmonizer::readMidi (f, err);
        if (notes.empty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    utf ("Importar MIDI"), err);
            return;
        }
        // Si el MIDI empieza más allá de la sección, se lleva al compás 1 (por compases enteros).
        const double bpb = juce::jmax (1.0, proc.beatsPerBar.load());
        const double first = notes.front().start;
        if (first >= bpb) for (auto& n : notes) n.start -= std::floor (first / bpb) * bpb;

        // La sección se alarga hasta abarcar el MIDI (máximo 64 compases).
        double end = 0.0;
        for (auto& n : notes) end = juce::jmax (end, n.start + n.beats);
        const int barsNeeded = juce::jlimit (1, 64, (int) std::ceil (end / bpb - 1.0e-6));
        auto& s = sec();
        if (barsNeeded > s.bars) s.bars = barsNeeded;
        const double len = proc.lengthOf (proc.current);

        std::vector<Theory::ImpNote> kept;
        for (auto n : notes)
            if (n.start >= 0.0 && n.start < len)
            {
                n.beats = juce::jmin (n.beats, len - n.start);
                kept.push_back (n);
            }

        // Tonalidad: si la sección aún no tiene acordes, se toma la del MIDI.
        juce::String keyMsg;
        int tonic = s.tonic; bool minor = s.minor;
        Harmonizer::detectKey (kept, tonic, minor);
        const juce::String keyName = Theory::pitchName (tonic) + (minor ? " menor" : " mayor");
        if (s.items.empty())
        {
            s.tonic = tonic;
            s.minor = minor;
            syncTopBar();
            keyMsg = utf ("Tonalidad detectada: ") + keyName + ".";
        }
        else if (tonic != s.tonic || minor != s.minor)
            keyMsg = utf ("El MIDI parece estar en ") + keyName + utf (", pero la sección está en ")
                     + Theory::pitchName (s.tonic) + (s.minor ? " menor" : " mayor")
                     + utf (". Cámbiala arriba si hace falta.");

        Harmonizer::markTopVoice (kept);
        s.imported = kept;
        s.voice.clear();
        proc.rebuild();
        refreshAll();
        proc.stopPlayback();
        lastReport.clear();
        showView (HarmonyView);

        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, utf ("MIDI importado"),
            juce::String ((int) kept.size()) + utf (" notas. Ya marqué la voz superior como melodía (violeta).\n"
                                                   "Toca una nota para elegirla o quitarla, o arrastra un "
                                                   "rectángulo (clic derecho para desmarcar). Las notas verdes se "
                                                   "usan como acordes.\n\n") + keyMsg);
    }
}

void CompositorEditor::runHarmonizer()
{
    auto& s = sec();
    const bool noChords = std::all_of (s.imported.begin(), s.imported.end(), [] (auto& n) { return n.isMelody(); });
    if (noChords && s.items.empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, utf ("Armonizar melodía"),
                                                utf ("No hay acordes: deja notas de acompañamiento sin marcar "
                                                     "o arma la progresión de la sección."));
        return;
    }
    const auto mode = (Harmonizer::Mode) juce::jlimit (0, 3, s.harmonyMode);
    const auto style = (Harmonizer::Style) juce::jlimit (0, 1, s.harmonyStyle);
    int silent = 0;
    const auto results = Harmonizer::apply (s, juce::jmax (1.0, proc.beatsPerBar.load()), entryChanged, silent);
    entryChanged = false;

    juce::StringArray lines;
    for (auto& r : results)
    {
        lines.add (Theory::noteName (r.source.note) + " (" + r.role + ", " + r.chord + ") -> "
                   + Theory::noteName (r.voice.note) + ": " + r.rule);
    }
    proc.hearVoice = true;                              // que la 2ª voz recién creada se oiga
    hearVoiceT.setToggleState (true, juce::dontSendNotification);
    proc.rebuild();

    juce::String msg = lines.joinIntoString ("\n");
    if (silent > 0)
        msg << "\n\n" << silent << utf (" nota(s) quedaron en silencio porque ninguna opción cumplía las reglas.");
    lastReport = msg;
    lastReportTitle = Harmonizer::styleName (style) + ", " + Harmonizer::modeName (mode) + " en "
                      + Theory::pitchName (s.tonic) + (s.minor ? " menor" : " mayor");
    updateHarmonyPanel();
}

#include "PluginEditor.h"

namespace
{
// ---- colours: change these to repaint the whole plug-in ----
const juce::Colour paperColour { 0xfff1ebdd };
const juce::Colour blue        { 0xff33459c };
const juce::Colour pink        { 0xfff2688b };
const juce::Colour faint       { 0xff8d92b8 };
// -------------------------------------------------------------
constexpr float pageW = 900.0f, pageH = 620.0f, inkTop = 74.0f, inkBottom = 322.0f;
constexpr float keyLeft = 40.0f, keyRight = 860.0f, keyTop = 540.0f, keyBottom = 582.0f;
constexpr int lowNote = 48, highNote = 84;
constexpr double blotLife = 14.0;
const char typingKeys[] = "awsedftgyhujkolp";

juce::Font serif(float size, int style = juce::Font::plain)
{
#if JUCE_WINDOWS
    const juce::String face = "Georgia";
#else
    const juce::String face = juce::Font::getDefaultSerifFontName();
#endif
    return juce::Font(juce::FontOptions(face, size, style));
}
bool isBlack(int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
double seconds() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }
}

MadoromiEditor::MadoromiEditor(MadoromiProcessor& p) : AudioProcessorEditor(&p), proc(p)
{
    // paper grain, made once
    paper = juce::Image(juce::Image::RGB, (int) pageW, (int) pageH, true);
    juce::Graphics g(paper);
    g.fillAll(paperColour);
    juce::Random r(7);
    for (int i = 0; i < 26000; ++i)
    {
        g.setColour((r.nextBool() ? juce::Colours::black : juce::Colours::white).withAlpha(r.nextFloat() * 0.07f));
        g.fillRect(r.nextFloat() * pageW, r.nextFloat() * pageH, 1.0f + r.nextFloat(), 1.0f);
    }

    madoromi::NoteEvent e;
    while (proc.engine.popEvent(e)) {}     // drop notes that sounded while the window was closed

    setWantsKeyboardFocus(true);
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio(pageW / pageH);
    setResizeLimits(630, 434, 1800, 1240);
    setSize((int) pageW, (int) pageH);
    layoutSentence();
    startTimerHz(30);
}

MadoromiEditor::~MadoromiEditor()
{
    stopTimer();
    playMouseKey(-1);
    for (int i = 0; i < 16; ++i) if (typing[(size_t) i] != 0) proc.keys.noteOff(1, typing[(size_t) i], 0.0f);
}

void MadoromiEditor::resized() { scale = (float) getWidth() / pageW; }
juce::Point<float> MadoromiEditor::toPage(juce::Point<float> p) const { return p / scale; }
float MadoromiEditor::value(int i) const { return proc.apvts.getRawParameterValue(madoromi::paramInfo[i].id)->load(); }
void MadoromiEditor::setValue(int i, float v)
{
    proc.apvts.getParameter(madoromi::paramInfo[i].id)->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v));
}

void MadoromiEditor::layoutSentence()
{
    using namespace madoromi;
    struct Bit { const char* text; int param; };
    const std::vector<std::vector<Bit>> lines = {
        { { "A bell falls asleep ", -1 }, { "", p_sleep }, { " and sinks ", -1 }, { "", p_depth }, { " into a choir.", -1 } },
        { { "Later it remembers you ", -1 }, { "", p_recall }, { ", ", -1 }, { "", p_wrong }, { " wrong.", -1 } },
        { { "The tape wobbles ", -1 }, { "", p_wobble }, { ", hisses ", -1 }, { "", p_hiss }, { ", and sounds ", -1 }, { "", p_muffle }, { ".", -1 } },
        { { "Play it ", -1 }, { "", p_volume }, { ".", -1 } } };

    pieces.clearQuick();
    const auto plain = serif(23.0f), word = serif(23.0f, juce::Font::italic);
    float y = 350.0f;
    for (auto& line : lines)
    {
        float x = 40.0f;
        for (auto& bit : line)
        {
            const juce::String text = bit.param < 0 ? juce::String(bit.text)
                                                    : juce::String(paramInfo[bit.param].words[wordIndex(value(bit.param))]);
            // spaces around a plain piece become real gaps, so words never stick together
            const auto font = bit.param < 0 ? plain : word;
            const juce::String bare = text.trim();
            const float space = 6.0f, w = juce::GlyphArrangement::getStringWidth(font, bare);
            if (text.startsWithChar(' ')) x += space;
            pieces.add({ bare, bit.param, { x, y, w, 34.0f } });
            x += w;
            if (text.endsWithChar(' ')) x += space;
        }
        y += 43.0f;
    }
}

int MadoromiEditor::wordAt(juce::Point<float> p) const
{
    for (auto& piece : pieces)
        if (piece.param >= 0 && piece.area.expanded(4.0f, 4.0f).contains(p)) return piece.param;
    return -1;
}

int MadoromiEditor::keyAt(juce::Point<float> p) const
{
    if (p.y < keyTop - 6.0f || p.y > keyBottom + 6.0f || p.x < keyLeft || p.x >= keyRight) return -1;
    return lowNote + (int) ((p.x - keyLeft) / (keyRight - keyLeft) * (float) (highNote - lowNote + 1));
}

void MadoromiEditor::playMouseKey(int note)
{
    if (note == mouseKey) return;
    if (mouseKey >= 0) proc.keys.noteOff(1, mouseKey, 0.0f);
    mouseKey = note;
    if (mouseKey >= 0) proc.keys.noteOn(1, mouseKey, 0.75f);
}

void MadoromiEditor::mouseDown(const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    const auto p = toPage(e.position);
    dragging = wordAt(p);
    if (dragging >= 0)
    {
        dragStart = value(dragging);
        proc.apvts.getParameter(madoromi::paramInfo[dragging].id)->beginChangeGesture();
    }
    else playMouseKey(keyAt(p));
}

void MadoromiEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging >= 0) setValue(dragging, dragStart - (float) e.getDistanceFromDragStartY() / (170.0f * scale));
    else if (mouseKey >= 0) { const int k = keyAt(toPage(e.position)); if (k >= 0) playMouseKey(k); }
}

void MadoromiEditor::mouseUp(const juce::MouseEvent&)
{
    if (dragging >= 0) proc.apvts.getParameter(madoromi::paramInfo[dragging].id)->endChangeGesture();
    dragging = -1;
    playMouseKey(-1);
}

void MadoromiEditor::mouseMove(const juce::MouseEvent& e)
{
    hover = wordAt(toPage(e.position));
    setMouseCursor(hover >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void MadoromiEditor::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int i = wordAt(toPage(e.position));
    if (i >= 0) setValue(i, madoromi::paramInfo[i].def);
}

void MadoromiEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = wordAt(toPage(e.position));
    if (i >= 0) setValue(i, value(i) + (w.deltaY > 0 ? 0.04f : -0.04f));
}

bool MadoromiEditor::keyStateChanged(bool)
{
    for (int i = 0; i < 16; ++i)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown(juce::CharacterFunctions::toUpperCase((juce::juce_wchar) typingKeys[i]));
        auto& held = typing[(size_t) i];
        if (down && held == 0)      { held = 60 + i; proc.keys.noteOn(1, held, 0.75f); }
        else if (! down && held != 0) { proc.keys.noteOff(1, held, 0.0f); held = 0; }
    }
    return true;
}

void MadoromiEditor::timerCallback()
{
    const double now = seconds();
    madoromi::NoteEvent e;
    while (proc.engine.popEvent(e))
        blots.add({ e.note, e.velocity, e.recalled, now, juce::Random::getSystemRandom().nextInt(100000) });
    while (blots.size() > 60) blots.remove(0);
    for (int i = blots.size(); --i >= 0;) if (now - blots.getReference(i).born > blotLife) blots.remove(i);
    layoutSentence();
    repaint();
}

// A note on the page: a sharp little bell that softens into a spreading, sinking stain.
void MadoromiEditor::drawBlot(juce::Graphics& g, const Blot& b, double now) const
{
    const float age = (float) (now - b.born);
    const float fall = 9.0f * std::pow(0.08f, value(madoromi::p_sleep));
    const float dream = value(madoromi::p_depth) * juce::jlimit(0.0f, 1.0f, age / fall);
    const float fade = juce::jlimit(0.0f, 1.0f, 1.0f - age / (float) blotLife);
    juce::Random r(b.seed);

    const float x = juce::jmap((float) juce::jlimit(36, 96, b.note), 36.0f, 96.0f, 70.0f, 830.0f) + (r.nextFloat() - 0.5f) * 30.0f;
    const float y = inkTop + 30.0f + r.nextFloat() * 50.0f + 130.0f * (1.0f - std::exp(-age / 6.0f));
    const float radius = (7.0f + 16.0f * b.velocity) * (1.0f + 2.2f * dream * juce::jmin(1.0f, age / 7.0f));

    auto shape = [&](float cx, float cy, float size)
    {
        // every stain gets its own outline: uneven bumps that only appear as it soaks in
        juce::Path path;
        constexpr int n = 24;
        juce::Random q((juce::int64) b.seed * 7919 + 17);
        const float p1 = q.nextFloat() * 6.28f, p2 = q.nextFloat() * 6.28f;
        for (int i = 0; i < n; ++i)
        {
            const float a0 = juce::MathConstants<float>::twoPi * (float) i / (float) n;
            const float star = (i % 6 == 0) ? 1.4f : (i % 3 == 0 ? 0.45f : 0.28f);
            const float round = 0.95f + 0.22f * std::sin(2.0f * a0 + p1) + 0.14f * std::sin(5.0f * a0 + p2) + 0.2f * (q.nextFloat() - 0.5f);
            const float rr = size * (star + (round - star) * dream);
            const float a = a0;
            const juce::Point<float> pt { cx + rr * std::cos(a), cy + rr * std::sin(a) };
            if (i == 0) path.startNewSubPath(pt); else path.lineTo(pt);
        }
        path.closeSubPath();
        return path.createPathWithRoundedCorners(size * dream);
    };

    if (b.recalled)
    {   // a memory: printed slightly out of register
        g.setColour(blue.withAlpha(0.34f * fade));
        g.fillPath(shape(x, y, radius));
        g.setColour(pink.withAlpha(0.55f * fade));
        g.strokePath(shape(x + 7.0f, y - 5.0f, radius), juce::PathStrokeType(1.4f));
    }
    else
    {
        g.setColour(pink.withAlpha(0.16f * fade * dream));
        g.fillPath(shape(x, y, radius * 1.55f));
        g.setColour(pink.withAlpha((0.9f - 0.45f * dream) * fade));
        g.fillPath(shape(x, y, radius));
    }
    g.setColour((b.recalled ? blue : pink).withAlpha(0.45f * fade * dream));
    for (int i = 0; i < 7; ++i)
    {
        const float a = r.nextFloat() * 6.28f, far = radius * (1.25f + r.nextFloat()), d = 1.0f + r.nextFloat() * 3.5f;
        g.fillEllipse(x + far * std::cos(a), y + far * std::sin(a), d, d);
    }
    // the drip it leaves behind
    g.setColour((b.recalled ? blue : pink).withAlpha(0.22f * fade));
    g.drawLine(x, inkTop + 30.0f, x, y - radius, 1.0f);
}

void MadoromiEditor::paint(juce::Graphics& g)
{
    g.addTransform(juce::AffineTransform::scale(scale));
    g.drawImageAt(paper, 0, 0);
    const double now = seconds();

    g.setColour(blue);
    g.setFont(serif(30.0f));
    g.drawText("MADOROMI", 40, 22, 300, 36, juce::Justification::centredLeft);
    g.setFont(serif(15.0f, juce::Font::italic));
    g.drawText("dream diary of a sleeping bell", 460, 28, 400, 26, juce::Justification::centredRight);
    g.fillRect(40.0f, 66.0f, 820.0f, 1.2f);
    g.fillRect(40.0f, inkBottom + 6.0f, 820.0f, 1.2f);

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(juce::Rectangle<int>(40, (int) inkTop, 820, (int) (inkBottom - inkTop)));
        for (auto& b : blots) drawBlot(g, b, now);
        if (blots.isEmpty())
        {
            g.setColour(faint);
            g.setFont(serif(18.0f, juce::Font::italic));
            g.drawText("play something, then wait.", 40, 170, 820, 30, juce::Justification::centred);
        }
    }

    for (auto& piece : pieces)
    {
        if (piece.param < 0)
        {
            g.setColour(blue);
            g.setFont(serif(23.0f));
        }
        else
        {
            const bool lit = piece.param == hover || piece.param == dragging;
            const auto a = piece.area;
            g.setColour(pink.withAlpha(0.22f));
            g.fillRect(a.getX(), a.getBottom() - 4.0f, a.getWidth(), 5.0f);
            g.setColour(pink);
            g.fillRect(a.getX(), a.getBottom() - 4.0f, a.getWidth() * value(piece.param), 5.0f);   // exact amount
            if (lit)
            {
                g.setFont(serif(12.0f));
                g.drawText(juce::String(juce::roundToInt(value(piece.param) * 100.0f)),
                           a.withY(a.getY() - 10.0f).withHeight(12.0f).expanded(20.0f, 0.0f), juce::Justification::centred);
            }
            g.setColour(lit ? pink : blue);
            g.setFont(serif(23.0f, juce::Font::italic));
        }
        g.drawText(piece.text, piece.area.expanded(3.0f, 0.0f), juce::Justification::centred, false);
    }

    // keyboard: a row of pencil strokes
    const float step = (keyRight - keyLeft) / (float) (highNote - lowNote + 1);
    for (int n = lowNote; n <= highNote; ++n)
    {
        const float x = keyLeft + step * (float) (n - lowNote);
        const bool on = proc.keys.isNoteOnForChannels(0xffff, n);
        const float bottom = isBlack(n) ? keyTop + 25.0f : keyBottom;
        g.setColour(on ? pink : blue.withAlpha(isBlack(n) ? 0.85f : 0.16f));
        g.fillRoundedRectangle(x + 2.0f, keyTop, step - 4.0f, bottom - keyTop, 3.0f);
    }
    g.setColour(faint);
    g.setFont(serif(12.0f, juce::Font::italic));
    g.drawText("drag the underlined words up or down.  double-click to reset.", 40, 590, 600, 18, juce::Justification::centredLeft);
    g.drawText("BedroomLab", 660, 590, 200, 18, juce::Justification::centredRight);
}

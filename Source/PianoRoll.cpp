#include "PianoRoll.h"

using namespace hpui;

PianoRoll::PianoRoll()
{
    setWantsKeyboardFocus(true);
}

//==============================================================================
//  API
//==============================================================================
void PianoRoll::setNotes(const std::vector<hp::Note>& n, double total)
{
    notes = n;
    sel.clear();
    undoStack.clear();
    redoStack.clear();
    totalBeats = juce::jmax(total, 0.0);
    for (auto& x : notes) totalBeats = juce::jmax(totalBeats, x.end());
    scrollBeat = 0.0;
    playhead = -1.0;
    if (!notes.empty())
    {
        int lo = 127, hi = 0;
        for (auto& x : notes) { lo = juce::jmin(lo, x.pitch); hi = juce::jmax(hi, x.pitch); }
        const int rows = visibleRows();
        topPitch = juce::jlimit(20, 127, juce::jmax(hi + 2, (hi + lo) / 2 + rows / 2));
        const double avail = juce::jmax(100, getWidth() - keyW - 8);
        if (totalBeats > 0) pxPerBeat = juce::jlimit(12.0, 240.0, avail / totalBeats);
    }
    repaint();
    notifyView();
}

void PianoRoll::setExtras(const hp::ChordResult& r) { extras = r; repaint(); }
void PianoRoll::setScale(const hp::Key& k) { scale = k; repaint(); }

void PianoRoll::setPlayhead(double beat)
{
    playhead = beat;
    if (beat >= 0)
    {
        const double view = (getWidth() - keyW) / pxPerBeat;
        if (beat < scrollBeat || beat > scrollBeat + view * 0.9)
        {
            scrollBeat = juce::jmax(0.0, beat - view * 0.1);
            notifyView();
        }
    }
    repaint();
}

void PianoRoll::setBusy(bool b, float progress, const juce::String& t)
{
    busy = b;
    busyProgress = progress;
    busyText = t;
    repaint();
}

void PianoRoll::setDropHighlight(bool on)
{
    if (dropHighlight == on) return;
    dropHighlight = on;
    repaint();
}

//==============================================================================
//  Sửa nốt / Undo
//==============================================================================
void PianoRoll::pushUndo()
{
    undoStack.push_back(notes);
    if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
    redoStack.clear();
}

void PianoRoll::commit()
{
    repaint();
    if (onEdited) onEdited(notes);
}

void PianoRoll::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back(notes);
    notes = undoStack.back();
    undoStack.pop_back();
    sel.clear();
    commit();
}

void PianoRoll::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back(notes);
    notes = redoStack.back();
    redoStack.pop_back();
    sel.clear();
    commit();
}

std::vector<size_t> PianoRoll::target() const
{
    std::vector<size_t> t;
    if (!sel.empty()) t.assign(sel.begin(), sel.end());
    else for (size_t i = 0; i < notes.size(); ++i) t.push_back(i);
    return t;
}

void PianoRoll::selectAll()
{
    sel.clear();
    for (size_t i = 0; i < notes.size(); ++i) sel.insert(i);
    repaint();
}

void PianoRoll::deleteSelected()
{
    if (sel.empty()) return;
    pushUndo();
    std::vector<hp::Note> keep;
    for (size_t i = 0; i < notes.size(); ++i)
        if (!sel.count(i)) keep.push_back(notes[i]);
    notes.swap(keep);
    sel.clear();
    commit();
}

void PianoRoll::transposeSel(int semis)
{
    auto t = target();
    if (t.empty() || semis == 0) return;
    pushUndo();
    for (auto i : t) notes[i].pitch = juce::jlimit(0, 127, notes[i].pitch + semis);
    commit();
}

void PianoRoll::legato()
{
    auto t = target();
    if (t.empty()) return;
    pushUndo();
    std::set<size_t> tset(t.begin(), t.end());
    std::vector<size_t> order(notes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return notes[a].start < notes[b].start; });
    for (size_t k = 0; k + 1 < order.size(); ++k)
    {
        auto& cur = notes[order[k]];
        if (!tset.count(order[k])) continue;
        const double gap = notes[order[k + 1]].start - cur.end();
        if (gap > 0 && gap < 0.7) cur.length += gap;   // 0,7 beat ~ 0,35 s ở 120 BPM
    }
    commit();
}

void PianoRoll::humanize()
{
    auto t = target();
    if (t.empty()) return;
    pushUndo();
    juce::Random rnd;
    for (auto i : t)
    {
        notes[i].start = juce::jmax(0.0, notes[i].start + (rnd.nextDouble() - 0.5) * 0.06);
        notes[i].velocity = juce::jlimit(20, 127, notes[i].velocity + rnd.nextInt(17) - 8);
    }
    commit();
}

//==============================================================================
//  Toạ độ / hit test
//==============================================================================
juce::Rectangle<float> PianoRoll::noteRect(const hp::Note& n) const
{
    const float x1 = xOf(n.start), x2 = xOf(n.end());
    return { x1, yOf(n.pitch) + 1.0f, juce::jmax(3.0f, x2 - x1 - 1.0f), (float) rowH - 2.0f };
}

int PianoRoll::hitTest(juce::Point<int> p, bool& edge) const
{
    edge = false;
    if (p.x < keyW || p.y < rulerH) return -1;
    for (int i = (int) notes.size() - 1; i >= 0; --i)
    {
        auto r = noteRect(notes[(size_t) i]);
        if (r.contains(p.toFloat()))
        {
            edge = r.getWidth() > 14.0f && (float) p.x > r.getRight() - 6.0f;
            return i;
        }
    }
    return -1;
}

//==============================================================================
//  Vẽ
//==============================================================================
void PianoRoll::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff1c1c1f));

    const int rows = visibleRows() + 1;
    const int top = topP();
    const bool hasScale = scale.valid;
    bool inScale[12] = {};
    if (hasScale)
    {
        static const int majorSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int minorSteps[7] = { 0, 2, 3, 5, 7, 8, 10 };
        for (int k = 0; k < 7; ++k) inScale[((scale.minor ? minorSteps[k] : majorSteps[k]) + scale.tonic) % 12] = true;
    }

    // hàng nền + tô sáng thang âm
    for (int r = 0; r < rows; ++r)
    {
        const int pitch = top - r;
        if (pitch < 0) break;
        juce::Colour c = hp::isBlackKey(pitch) ? juce::Colour(0xff18181b) : juce::Colour(0xff222226);
        if (hasScale && inScale[pitch % 12])
        {
            if (pitch % 12 == scale.tonic) c = juce::Colour(0xff3e341e);
            else c = hp::isBlackKey(pitch) ? juce::Colour(0xff222430) : juce::Colour(0xff2c2e38);
        }
        const float y = (float) (rulerH + r * rowH);
        g.setColour(c);
        g.fillRect((float) keyW, y, (float) (getWidth() - keyW), (float) rowH);
        if (pitch % 12 == 0)
        {
            g.setColour(juce::Colour(0xff46464e));
            g.drawHorizontalLine((int) (y + rowH), (float) keyW, (float) getWidth());
        }
    }

    // lưới theo beat
    const double viewEnd = scrollBeat + (getWidth() - keyW) / pxPerBeat;
    for (long b = (long) std::floor(scrollBeat); b <= viewEnd + 1; ++b)
    {
        const float x = xOf((double) b);
        if (x < keyW) continue;
        g.setColour(b % 4 == 0 ? juce::Colour(0xff4b4b54) : juce::Colour(0xff2c2c32));
        g.drawVerticalLine((int) x, (float) rulerH, (float) getHeight());
    }

    g.saveState();
    g.reduceClipRegion(keyW, rulerH, getWidth() - keyW, getHeight() - rulerH);

    drawLayer(g, extras.bass, juce::Colour(0xffaa78ff));
    drawLayer(g, extras.chords, juce::Colour(0xff46cdbe));

    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        auto rc = noteRect(n);
        if (rc.getRight() < keyW || rc.getX() > getWidth() || rc.getBottom() < rulerH || rc.getY() > getHeight()) continue;
        const bool s = sel.count(i) > 0;
        const juce::uint8 a = (juce::uint8) juce::jmin(255, 170 + n.velocity * 85 / 127);
        g.setColour(s ? juce::Colour(0xffffe478) : noteCol.withAlpha(a));
        g.fillRoundedRectangle(rc, 2.5f);
        g.setColour(s ? juce::Colours::white : juce::Colour(0xff966400));
        g.drawRoundedRectangle(rc, 2.5f, s ? 1.6f : 1.0f);
    }

    if (mode == Mode::Marquee && marquee.getWidth() > 0)
    {
        g.setColour(juce::Colours::white.withAlpha(0.15f));
        g.fillRect(marquee);
        g.setColour(juce::Colours::white.withAlpha(0.8f));
        g.drawRect(marquee, 1.0f);
    }

    if (playhead >= 0)
    {
        g.setColour(juce::Colours::white.withAlpha(0.92f));
        const float px = xOf(playhead);
        g.drawLine(px, (float) rulerH, px, (float) getHeight(), 1.5f);
    }
    g.restoreState();

    drawRuler(g);
    drawKeys(g);
    g.setColour(border);
    g.drawVerticalLine(keyW, 0.0f, (float) getHeight());

    if (notes.empty() && !busy) drawEmpty(g);

    if (dropHighlight)
    {
        g.setColour(accent.withAlpha(0.27f));
        g.fillAll();
        g.setColour(accent);
        g.drawRect(getLocalBounds(), 3);
    }

    if (busy)
    {
        g.setColour(juce::Colour(0x960f0f11));
        g.fillAll();
        const int bw = juce::jmin(360, getWidth() - 80), x = (getWidth() - bw) / 2, y = getHeight() / 2;
        g.setColour(juce::Colour(0xff46464c));
        g.fillRect(x, y, bw, 6);
        g.setColour(accent);
        g.fillRect(x, y, (int) (bw * juce::jlimit(0.0f, 1.0f, busyProgress)), 6);
        g.setColour(text);
        g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        g.drawText(busyText, x - 40, y - 42, bw + 80, 30, juce::Justification::centred);
    }
}

void PianoRoll::drawLayer(juce::Graphics& g, const std::vector<hp::Note>& list, juce::Colour c)
{
    for (const auto& n : list)
    {
        auto rc = noteRect(n);
        if (rc.getRight() < keyW || rc.getX() > getWidth() || rc.getBottom() < rulerH || rc.getY() > getHeight()) continue;
        g.setColour(c.withAlpha(0.47f));
        g.fillRect(rc);
        g.setColour(c.withAlpha(0.78f));
        g.drawRect(rc, 1.0f);
    }
}

void PianoRoll::drawRuler(juce::Graphics& g)
{
    g.setColour(juce::Colour(0xff26262b));
    g.fillRect(0, 0, getWidth(), rulerH);
    g.setColour(border);
    g.drawHorizontalLine(rulerH - 1, 0.0f, (float) getWidth());

    g.saveState();
    g.reduceClipRegion(keyW, 0, getWidth() - keyW, rulerH);
    g.setFont(11.0f);

    if (!extras.segs.empty())
    {
        for (const auto& s : extras.segs)
        {
            const float x1 = xOf(s.start), x2 = xOf(s.start + s.length);
            if (x2 < keyW || x1 > getWidth()) continue;
            juce::Rectangle<float> rc(x1 + 1, 2.0f, juce::jmax(2.0f, x2 - x1 - 2), (float) rulerH - 5);
            g.setColour(juce::Colour(0xff46cdbe).withAlpha(0.27f));
            g.fillRect(rc);
            g.setColour(juce::Colour(0xffc8fff0));
            g.drawText(juce::String(s.name), rc.toNearestInt(), juce::Justification::centred, false);
        }
    }
    else
    {
        g.setColour(muted);
        for (long b = (long) std::floor(scrollBeat / 4.0); b * 4.0 <= scrollBeat + (getWidth() - keyW) / pxPerBeat; ++b)
        {
            const float x = xOf(b * 4.0);
            if (x < keyW) continue;
            g.drawText(juce::String(b + 1), (int) x + 3, 4, 40, 16, juce::Justification::centredLeft, false);
        }
    }
    g.restoreState();
    g.setColour(juce::Colour(0xff26262b));
    g.fillRect(0, 0, keyW, rulerH);
}

void PianoRoll::drawKeys(juce::Graphics& g)
{
    const int rows = visibleRows() + 1;
    const int top = topP();
    g.setFont(10.0f);
    for (int r = 0; r < rows; ++r)
    {
        const int pitch = top - r;
        if (pitch < 0) break;
        const int y = rulerH + r * rowH;
        const bool black = hp::isBlackKey(pitch);
        g.setColour(juce::Colour(0xffe8e8e8));
        g.fillRect(0, y, keyW, rowH);
        if (black)
        {
            g.setColour(juce::Colour(0xff121214));
            g.fillRect(0, y, keyW * 62 / 100, rowH);
        }
        g.setColour(juce::Colour(0xff8c8c8c));
        g.drawHorizontalLine(y + rowH - 1, 0.0f, (float) keyW);

        if (scale.valid && pitch % 12 == scale.tonic && !black)
        {
            g.setColour(juce::Colour(0xffffcd78));
            g.fillRect(0, y + 1, 4, rowH - 1);
        }
        if (pitch % 12 == 0 || (!black && pitch % 12 == 9))
        {
            g.setColour(juce::Colour(0xff3c3c3c));
            g.drawText(juce::String(hp::noteName(pitch)), 0, y, keyW - 4, rowH, juce::Justification::centredRight, false);
        }
    }
}

void PianoRoll::drawEmpty(juce::Graphics& g)
{
    const int bw = juce::jmin(460, getWidth() - keyW - 60), bh = 150;
    juce::Rectangle<float> box((float) (keyW + (getWidth() - keyW - bw) / 2),
                               (float) (rulerH + (getHeight() - rulerH - bh) / 2), (float) bw, (float) bh);
    g.setColour(juce::Colour(0x78141416));
    g.fillRoundedRectangle(box, 16.0f);

    juce::Path p;
    p.addRoundedRectangle(box, 16.0f);
    juce::Path dashed;
    const float dash[] = { 6.0f, 5.0f };
    juce::PathStrokeType(1.6f).createDashedStroke(dashed, p, dash, 2);
    g.setColour(accent.withAlpha(0.47f));
    g.fillPath(dashed);

    g.setColour(accent);
    g.setFont(juce::FontOptions(34.0f));
    g.drawText(T("⤓"), box.withHeight(80.0f).toNearestInt(), juce::Justification::centred, false);
    g.setColour(text);
    g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText(T("Kéo thả file audio vào đây"), box.withTrimmedTop(78.0f).withHeight(30.0f).toNearestInt(),
               juce::Justification::centred, false);
    g.setColour(muted);
    g.setFont(13.0f);
    g.drawText("WAV · MP3 · FLAC · OGG · AIFF  -  hoac bam BROWSE", box.withTrimmedTop(110.0f).withHeight(24.0f).toNearestInt(),
               juce::Justification::centred, false);
}

//==============================================================================
//  Chuột / phím
//==============================================================================
void PianoRoll::resized() { notifyView(); }

void PianoRoll::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float dy = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
    if (e.mods.isCtrlDown() || e.mods.isCommandDown())
    {
        const double beatAtCursor = beatAt((float) e.x);
        pxPerBeat = juce::jlimit(8.0, 400.0, pxPerBeat * (dy > 0 ? 1.15 : 1.0 / 1.15));
        scrollBeat = juce::jmax(0.0, beatAtCursor - (e.x - keyW) / pxPerBeat);
    }
    else if (e.mods.isShiftDown())
    {
        scrollBeat = juce::jmax(0.0, scrollBeat - dy * 8.0 * 60.0 / pxPerBeat);
    }
    else
    {
        topPitch = juce::jlimit((double) (visibleRows() - 1), 127.0, topPitch + (dy > 0 ? 3 : -3));
    }
    repaint();
    notifyView();
}

void PianoRoll::mouseDown(const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    downPt = lastPt = e.getPosition();
    changedInDrag = false;

    if (e.mods.isRightButtonDown() || e.mods.isMiddleButtonDown())
    {
        mode = Mode::Pan;
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        return;
    }
    if (!e.mods.isLeftButtonDown() || e.x < keyW || e.y < rulerH) return;

    const bool ctrl = e.mods.isCtrlDown() || e.mods.isCommandDown();
    bool edge = false;
    const int hit = hitTest(e.getPosition(), edge);
    if (hit >= 0)
    {
        const size_t h = (size_t) hit;
        if (ctrl) { if (!sel.erase(h)) sel.insert(h); }
        else if (!sel.count(h)) { sel.clear(); sel.insert(h); }

        if (sel.count(h))
        {
            primary = h;
            orig = notes;
            mode = edge ? Mode::Resize : Mode::Move;
        }
    }
    else
    {
        baseSel = ctrl ? sel : std::set<size_t>();
        sel = baseSel;
        mode = Mode::Marquee;
        marquee = juce::Rectangle<float>((float) e.x, (float) e.y, 0.0f, 0.0f);
    }
    repaint();
}

void PianoRoll::mouseDrag(const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    switch (mode)
    {
        case Mode::Pan:
            scrollBeat = juce::jmax(0.0, scrollBeat - (pos.x - lastPt.x) / pxPerBeat);
            topPitch = juce::jlimit((double) (visibleRows() - 1), 127.0, topPitch + (pos.y - lastPt.y) / (double) rowH);
            lastPt = pos;
            repaint();
            notifyView();
            break;

        case Mode::Move:
        {
            if (!changedInDrag && std::abs(pos.x - downPt.x) + std::abs(pos.y - downPt.y) < 3) break;
            if (!changedInDrag)
            {
                undoStack.push_back(orig);
                if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
                redoStack.clear();
                changedInDrag = true;
            }
            const double dBeat = (pos.x - downPt.x) / pxPerBeat;
            const int dp = (int) std::lround((downPt.y - pos.y) / (double) rowH);
            const double shift = snapBeat(orig[primary].start + dBeat) - orig[primary].start;
            for (auto i : sel)
            {
                notes[i].start = juce::jmax(0.0, orig[i].start + shift);
                notes[i].pitch = juce::jlimit(0, 127, orig[i].pitch + dp);
            }
            repaint();
            break;
        }

        case Mode::Resize:
        {
            if (!changedInDrag && std::abs(pos.x - downPt.x) < 3) break;
            if (!changedInDrag)
            {
                undoStack.push_back(orig);
                if (undoStack.size() > 100) undoStack.erase(undoStack.begin());
                redoStack.clear();
                changedInDrag = true;
            }
            const double dBeat = (pos.x - downPt.x) / pxPerBeat;
            const double minLen = snap > 0 ? snap : 0.05;
            const double newEnd = snapBeat(orig[primary].end() + dBeat);
            const double deltaLen = juce::jmax(minLen, newEnd - orig[primary].start) - orig[primary].length;
            for (auto i : sel) notes[i].length = juce::jmax(minLen, orig[i].length + deltaLen);
            repaint();
            break;
        }

        case Mode::Marquee:
        {
            marquee = juce::Rectangle<float>((float) std::min(downPt.x, pos.x), (float) std::min(downPt.y, pos.y),
                                             (float) std::abs(pos.x - downPt.x), (float) std::abs(pos.y - downPt.y));
            sel = baseSel;
            for (size_t i = 0; i < notes.size(); ++i)
                if (noteRect(notes[i]).intersects(marquee)) sel.insert(i);
            repaint();
            break;
        }

        case Mode::None: break;
    }
}

void PianoRoll::mouseUp(const juce::MouseEvent&)
{
    const Mode m = mode;
    mode = Mode::None;
    marquee = {};
    setMouseCursor(juce::MouseCursor::NormalCursor);
    if ((m == Mode::Move || m == Mode::Resize) && changedInDrag) commit();
    else repaint();
}

void PianoRoll::mouseMove(const juce::MouseEvent& e)
{
    bool edge = false;
    const int hit = hitTest(e.getPosition(), edge);
    setMouseCursor(hit < 0 ? juce::MouseCursor::NormalCursor
                           : edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
}

void PianoRoll::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown() || e.x < keyW || e.y < rulerH) return;
    bool edge = false;
    const int hit = hitTest(e.getPosition(), edge);
    pushUndo();
    if (hit >= 0)
    {
        notes.erase(notes.begin() + hit);   // double-click vào nốt = xoá
        sel.clear();
    }
    else
    {
        const double grid = snap > 0 ? snap : 0.25;
        hp::Note n;
        n.start = juce::jmax(0.0, snap > 0 ? std::floor(beatAt((float) e.x) / grid) * grid : beatAt((float) e.x));
        n.length = grid;
        n.pitch = juce::jlimit(0, 127, pitchAt((float) e.y));
        n.velocity = 100;
        notes.push_back(n);
        sel.clear();
        sel.insert(notes.size() - 1);
    }
    commit();
}

bool PianoRoll::keyPressed(const juce::KeyPress& k)
{
    const bool ctrl = k.getModifiers().isCtrlDown() || k.getModifiers().isCommandDown();
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }
    if (ctrl && k.getKeyCode() == 'Z') { undo(); return true; }
    if (ctrl && k.getKeyCode() == 'Y') { redo(); return true; }
    if (ctrl && k.getKeyCode() == 'A') { selectAll(); return true; }
    if (k == juce::KeyPress::upKey && !sel.empty()) { transposeSel(k.getModifiers().isShiftDown() ? 12 : 1); return true; }
    if (k == juce::KeyPress::downKey && !sel.empty()) { transposeSel(k.getModifiers().isShiftDown() ? -12 : -1); return true; }
    return false;
}

//==============================================================================
//  WaveView
//==============================================================================
void WaveView::setWave(std::vector<float> mn, std::vector<float> mx, int sampleRate, int block)
{
    wmin = std::move(mn);
    wmax = std::move(mx);
    sr = sampleRate;
    blk = block;
    repaint();
}

void WaveView::setView(double scrollBeat, double pxPerBeat)
{
    scroll = scrollBeat;
    ppb = pxPerBeat;
    repaint();
}

void WaveView::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff18181b));
    const int keyW = PianoRoll::keyW;
    const int h = getHeight(), mid = h / 2;

    g.setColour(juce::Colour(0xff32323a));
    g.drawHorizontalLine(mid, (float) keyW, (float) getWidth());

    if (!wmin.empty())
    {
        g.setColour(accent.withAlpha(0.78f));
        const double blocksPerSec = sr / (double) blk;
        const double secPerBeat = 60.0 / bpm;
        const float half = h / 2.0f - 4.0f;
        for (int x = keyW; x < getWidth(); ++x)
        {
            const double b0 = scroll + (x - keyW) / ppb;
            const double b1 = b0 + 1.0 / ppb;
            const long i0 = (long) (b0 * secPerBeat * blocksPerSec);
            long i1 = juce::jmax(i0, (long) (b1 * secPerBeat * blocksPerSec));
            if (i0 >= (long) wmin.size()) break;
            i1 = juce::jmin(i1, (long) wmin.size() - 1);
            float lo = 0.0f, hi = 0.0f;
            for (long i = i0; i <= i1; ++i) { lo = juce::jmin(lo, wmin[(size_t) i]); hi = juce::jmax(hi, wmax[(size_t) i]); }
            g.drawVerticalLine(x, mid - hi * half, mid - lo * half + 1.0f);
        }
    }

    if (playhead >= 0)
    {
        const float px = (float) (keyW + (playhead - scroll) * ppb);
        g.setColour(juce::Colours::white.withAlpha(0.92f));
        g.drawLine(px, 0.0f, px, (float) h, 1.5f);
    }

    g.setColour(juce::Colour(0xff202024));
    g.fillRect(0, 0, keyW, h);
    g.setColour(muted);
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.drawText("WAVE", 0, 0, keyW, h, juce::Justification::centred);
    g.setColour(border);
    g.drawVerticalLine(keyW, 0.0f, (float) h);
}

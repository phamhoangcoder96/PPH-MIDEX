#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <set>
#include "Dsp/Analysis.h"

namespace hpui
{
const juce::Colour bg(0xff18181a), panel(0xff202023), panel2(0xff28282c), border(0xff3a3a40),
                   text(0xffebebee), muted(0xff96969e), accent(0xffffaa1e), accentHover(0xffffc150),
                   noteCol(0xffffc61a), ok(0xff78e646), error(0xffff5a5a);

inline juce::String T(const char* utf8) { return juce::String::fromUTF8(utf8); }
} // namespace hpui

/** Piano roll tự vẽ, đơn vị thời gian là BEAT (quarter note) nên khớp với tempo của host. */
class PianoRoll : public juce::Component
{
public:
    static constexpr int keyW = 52;
    static constexpr int rulerH = 24;
    static constexpr int rowH = 16;

    PianoRoll();

    std::function<void(const std::vector<hp::Note>&)> onEdited;   // sau mỗi thao tác sửa nốt
    std::function<void()> onViewChanged;

    void setNotes(const std::vector<hp::Note>& n, double totalBeats);
    void setExtras(const hp::ChordResult& r);
    void setScale(const hp::Key& k);
    void setPlayhead(double beat);                  // < 0 = ẩn
    void setSnap(double beats) { snap = beats; }
    void setBusy(bool b, float progress, const juce::String& text);
    void setDropHighlight(bool on);

    void undo();
    void redo();
    void deleteSelected();
    void selectAll();
    void transposeSel(int semis);
    void legato();
    void humanize();

    const std::vector<hp::Note>& getNotes() const { return notes; }
    int selectionCount() const { return (int) sel.size(); }
    double getScrollBeat() const { return scrollBeat; }
    double getPxPerBeat() const { return pxPerBeat; }

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    enum class Mode { None, Move, Resize, Marquee, Pan };

    int topP() const { return juce::roundToInt(topPitch); }
    int visibleRows() const { return juce::jmax(1, (getHeight() - rulerH) / rowH); }
    float xOf(double beat) const { return (float) (keyW + (beat - scrollBeat) * pxPerBeat); }
    double beatAt(float x) const { return scrollBeat + (x - keyW) / pxPerBeat; }
    float yOf(int pitch) const { return (float) (rulerH + (topP() - pitch) * rowH); }
    int pitchAt(float y) const { return topP() - (int) std::floor((y - rulerH) / rowH); }
    juce::Rectangle<float> noteRect(const hp::Note& n) const;
    int hitTest(juce::Point<int> p, bool& edge) const;
    double snapBeat(double b) const { return snap > 0 ? std::round(b / snap) * snap : b; }

    void pushUndo();
    void commit();
    void notifyView() { if (onViewChanged) onViewChanged(); }
    std::vector<size_t> target() const;

    void drawLayer(juce::Graphics&, const std::vector<hp::Note>&, juce::Colour);
    void drawRuler(juce::Graphics&);
    void drawKeys(juce::Graphics&);
    void drawEmpty(juce::Graphics&);

    std::vector<hp::Note> notes;
    hp::ChordResult extras;
    hp::Key scale;
    std::set<size_t> sel;
    std::vector<std::vector<hp::Note>> undoStack, redoStack;

    double totalBeats = 0.0;
    double playhead = -1.0;
    double snap = 0.25;
    double scrollBeat = 0.0;
    double pxPerBeat = 60.0;
    double topPitch = 84.0;

    Mode mode = Mode::None;
    juce::Point<int> downPt, lastPt;
    std::vector<hp::Note> orig;
    std::set<size_t> baseSel;
    size_t primary = 0;
    bool changedInDrag = false;
    juce::Rectangle<float> marquee;

    bool busy = false;
    float busyProgress = 0.0f;
    juce::String busyText;
    bool dropHighlight = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoRoll)
};

/** Dải sóng âm dưới piano roll, đồng bộ cuộn/zoom. */
class WaveView : public juce::Component
{
public:
    void setWave(std::vector<float> mn, std::vector<float> mx, int sampleRate, int block);
    void setBpm(double b) { bpm = b > 0 ? b : 120.0; repaint(); }
    void setView(double scrollBeat, double pxPerBeat);
    void setPlayhead(double beat) { playhead = beat; repaint(); }
    void paint(juce::Graphics&) override;

private:
    std::vector<float> wmin, wmax;
    int sr = 22050, blk = 128;
    double bpm = 120.0, scroll = 0.0, ppb = 60.0, playhead = -1.0;
};

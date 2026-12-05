#pragma once
#include "PluginProcessor.h"
#include "PianoRoll.h"

/** Look & feel tối với màu nhấn cam. */
class HoangLookAndFeel : public juce::LookAndFeel_V4
{
public:
    HoangLookAndFeel();
};

/** Nút kéo MIDI ra ngoài (FL Studio): giữ chuột và kéo. */
class DragButton : public juce::TextButton
{
public:
    std::function<void()> onDragStart;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
private:
    bool dragged = false;
};

/** Panel cài đặt + công cụ chỉnh sửa (đặt trong Viewport để cuộn). */
class SettingsPanel : public juce::Component
{
public:
    SettingsPanel(HoangProcessor& p, PianoRoll& r);
    int layout(int width);                 // trả về chiều cao nội dung
    void loadFromProcessor();
    void paint(juce::Graphics& g) override { g.fillAll(hpui::panel); }

    std::function<void(const juce::String&)> onMessage;

private:
    juce::Label& section(const juce::String& title);
    juce::ToggleButton& toggle(const juce::String& text);
    juce::Slider& slider(double mn, double mx, double step, const juce::String& suffix);
    juce::Label& rowLabel(const juce::String& text);

    HoangProcessor& proc;
    PianoRoll& roll;

    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<juce::ToggleButton> toggles;
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::TextButton> buttons;

    juce::ToggleButton *tAutoBpm {}, *tSnap {}, *tSplit {}, *tHints {}, *tChords {}, *tBass {},
                       *tOutMel {}, *tOutCh {}, *tOutBass {}, *tSound {};
    juce::Slider *sBpm {}, *sTranspose {}, *sGate {}, *sConf {}, *sMinMs {};
    juce::ComboBox cQuant, cStyle;
    juce::Label *lBpm {}, *lQuant {}, *lTranspose {}, *lGate {}, *lConf {}, *lMinMs {}, *lStyle {};
    juce::Label *secAnalysis {}, *secFilter {}, *secChords {}, *secEdit {}, *secOut {}, *secTools {};
    juce::TextButton *bUndo {}, *bRedo {}, *bLegato {}, *bHuman {}, *bOctUp {}, *bOctDn {}, *bAll {}, *bDel {}, *bScores {};

    bool loading = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SettingsPanel)
};

class HoangEditor : public juce::AudioProcessorEditor,
                    public juce::FileDragAndDropTarget,
                    public juce::DragAndDropContainer,
                    private juce::Timer
{
public:
    explicit HoangEditor(HoangProcessor&);
    ~HoangEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { roll.setDropHighlight(true); }
    void fileDragExit(const juce::StringArray&) override { roll.setDropHighlight(false); }

private:
    void timerCallback() override;
    void syncFromProcessor();
    void updateInfo();
    void browse();
    void saveAs();
    void startDrag();
    void setStatus(const juce::String& s, juce::Colour c);

    HoangProcessor& proc;
    HoangLookAndFeel laf;

    PianoRoll roll;
    WaveView wave;
    SettingsPanel panel;
    juce::Viewport viewport;

    juce::Label statusLabel, fileLabel, infoLabel;
    juce::TextButton browseBtn { "BROWSE" }, analyzeBtn { "RE-ANALYZE" }, resetBtn { "RESET" };
    juce::TextButton playBtn { "PLAY" }, saveBtn { "SAVE MIDI" };
    DragButton dragBtn;

    std::unique_ptr<juce::FileChooser> chooser;
    int seenRevision = -1, seenExtras = -1;
    double lastPlayhead = -2.0;
    juce::String overrideInfo;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HoangEditor)
};

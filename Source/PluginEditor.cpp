#include "PluginEditor.h"

using namespace hpui;

//==============================================================================
HoangLookAndFeel::HoangLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, bg);
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xff363639));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff46464c));
    setColour(juce::TextButton::textColourOffId, text);
    setColour(juce::TextButton::textColourOnId, text);
    setColour(juce::ToggleButton::textColourId, text);
    setColour(juce::ToggleButton::tickColourId, accent);
    setColour(juce::ToggleButton::tickDisabledColourId, muted);
    setColour(juce::Slider::thumbColourId, accent);
    setColour(juce::Slider::trackColourId, accent.withAlpha(0.8f));
    setColour(juce::Slider::backgroundColourId, panel2);
    setColour(juce::Slider::textBoxTextColourId, text);
    setColour(juce::Slider::textBoxOutlineColourId, border);
    setColour(juce::Slider::textBoxBackgroundColourId, panel2);
    setColour(juce::ComboBox::backgroundColourId, panel2);
    setColour(juce::ComboBox::textColourId, text);
    setColour(juce::ComboBox::outlineColourId, border);
    setColour(juce::ComboBox::arrowColourId, accent);
    setColour(juce::PopupMenu::backgroundColourId, panel);
    setColour(juce::PopupMenu::textColourId, text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xff1e1605));
    setColour(juce::Label::textColourId, text);
    setColour(juce::ScrollBar::thumbColourId, juce::Colour(0xff55555c));
}

//==============================================================================
void DragButton::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragged && e.getDistanceFromDragStart() > 6)
    {
        dragged = true;
        if (onDragStart) onDragStart();
        dragged = false;               // vòng kéo thả của hệ điều hành đã kết thúc
        return;
    }
    juce::TextButton::mouseDrag(e);
}

void DragButton::mouseUp(const juce::MouseEvent& e)
{
    dragged = false;
    juce::TextButton::mouseUp(e);
}

//==============================================================================
//  SettingsPanel
//==============================================================================
juce::Label& SettingsPanel::section(const juce::String& title)
{
    auto* l = labels.add(new juce::Label({}, title));
    l->setColour(juce::Label::textColourId, accent);
    l->setFont(juce::FontOptions(13.0f, juce::Font::bold));
    addAndMakeVisible(l);
    return *l;
}

juce::Label& SettingsPanel::rowLabel(const juce::String& t)
{
    auto* l = labels.add(new juce::Label({}, t));
    l->setColour(juce::Label::textColourId, muted);
    l->setFont(13.0f);
    addAndMakeVisible(l);
    return *l;
}

juce::ToggleButton& SettingsPanel::toggle(const juce::String& t)
{
    auto* b = toggles.add(new juce::ToggleButton(t));
    addAndMakeVisible(b);
    return *b;
}

juce::Slider& SettingsPanel::slider(double mn, double mx, double step, const juce::String& suffix)
{
    auto* s = sliders.add(new juce::Slider(juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
    s->setRange(mn, mx, step);
    s->setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 22);
    s->setTextValueSuffix(suffix);
    addAndMakeVisible(s);
    return *s;
}

SettingsPanel::SettingsPanel(HoangProcessor& p, PianoRoll& r) : proc(p), roll(r)
{
    // ---------------- Phân tích ----------------
    secAnalysis = &section(T("PHÂN TÍCH"));
    tAutoBpm = &toggle(T("Tự nhận BPM"));
    lBpm = &rowLabel("BPM");
    sBpm = &slider(40, 240, 0.1, "");
    lQuant = &rowLabel("Quantize");
    {
        juce::StringArray items;
        items.add(T("Tắt")); items.add("1/4"); items.add("1/8"); items.add("1/16"); items.add("1/32");
        cQuant.addItemList(items, 1);
    }
    addAndMakeVisible(cQuant);
    lTranspose = &rowLabel(T("Transpose (nửa cung)"));
    sTranspose = &slider(-24, 24, 1, "");
    tSnap = &toggle(T("Ép nốt về đúng key"));

    // ---------------- Bộ lọc ----------------
    secFilter = &section(T("BỘ LỌC"));
    lGate = &rowLabel("Noise gate");
    sGate = &slider(-80, -20, 1, " dB");
    lConf = &rowLabel(T("Độ tin cậy pitch"));
    sConf = &slider(30, 98, 1, " %");
    lMinMs = &rowLabel(T("Nốt ngắn nhất"));
    sMinMs = &slider(20, 500, 1, " ms");
    tSplit = &toggle(T("Tách nốt lặp lại"));
    tHints = &toggle(T("Đọc BPM / key từ tên file"));

    // ---------------- Hợp âm & bass ----------------
    secChords = &section(T("HỢP ÂM & BASS TỰ ĐỘNG"));
    tChords = &toggle(T("Thêm track hợp âm"));
    tBass = &toggle(T("Thêm track bass"));
    lStyle = &rowLabel(T("Kiểu hợp âm"));
    {
        juce::StringArray items;
        items.add(T("Bấm cả ô")); items.add("Arpeggio");
        cStyle.addItemList(items, 1);
    }
    addAndMakeVisible(cStyle);

    // ---------------- Chỉnh sửa ----------------
    secEdit = &section(T("CHỈNH SỬA NỐT"));
    auto mk = [this](const juce::String& t, std::function<void()> fn) -> juce::TextButton*
    {
        auto* b = buttons.add(new juce::TextButton(t));
        b->onClick = std::move(fn);
        addAndMakeVisible(b);
        return b;
    };
    bUndo = mk(T("↶ Undo"), [this] { roll.undo(); });
    bRedo = mk(T("↷ Redo"), [this] { roll.redo(); });
    bLegato = mk("Legato", [this] { roll.legato(); });
    bHuman = mk("Humanize", [this] { roll.humanize(); });
    bOctUp = mk("Octave +", [this] { roll.transposeSel(12); });
    bOctDn = mk(T("Octave −"), [this] { roll.transposeSel(-12); });
    bAll = mk(T("Chọn tất cả"), [this] { roll.selectAll(); });
    bDel = mk(T("Xoá nốt chọn"), [this] { roll.deleteSelected(); });

    // ---------------- Đầu ra MIDI ----------------
    secOut = &section(T("ĐẦU RA MIDI TỚI FL STUDIO"));
    tOutMel = &toggle(T("Gửi giai điệu (kênh 1)"));
    tOutCh = &toggle(T("Gửi hợp âm (kênh 2)"));
    tOutBass = &toggle(T("Gửi bass (kênh 3)"));
    tSound = &toggle(T("Âm thanh nghe thử tích hợp"));

    secTools = &section(T("CÔNG CỤ"));
    bScores = mk(T("LƯU VÀO THƯ MỤC SCORES CỦA FL"), [this]
    {
        auto f = proc.exportToFlScores();
        if (onMessage) onMessage(f != juce::File() ? T("Đã lưu: ") + f.getFullPathName() : T("Chưa có MIDI để lưu"));
    });

    // ---------------- Sự kiện ----------------
    auto rebuild = [this](std::function<void(hp::Settings&)> fn)
    {
        if (loading) return;
        proc.updateSettings(fn, true);
    };
    auto light = [this](std::function<void(hp::Settings&)> fn)
    {
        if (loading) return;
        proc.updateSettings(fn, false);
    };

    tAutoBpm->onClick = [=] { bool v = tAutoBpm->getToggleState(); sBpm->setEnabled(!v); rebuild([v](hp::Settings& s) { s.autoBpm = v; }); };
    sBpm->onValueChange = [=] { double v = sBpm->getValue(); rebuild([v](hp::Settings& s) { s.bpm = v; }); };
    cQuant.onChange = [=]
    {
        static const int q[5] = { 0, 4, 8, 16, 32 };
        int v = q[juce::jlimit(0, 4, cQuant.getSelectedItemIndex())];
        rebuild([v](hp::Settings& s) { s.quantize = v; });
    };
    sTranspose->onValueChange = [=] { int v = (int) sTranspose->getValue(); rebuild([v](hp::Settings& s) { s.transpose = v; }); };
    tSnap->onClick = [=] { bool v = tSnap->getToggleState(); rebuild([v](hp::Settings& s) { s.snapToKey = v; }); };
    sGate->onValueChange = [=] { double v = sGate->getValue(); rebuild([v](hp::Settings& s) { s.noiseGateDb = v; }); };
    sConf->onValueChange = [=] { double v = sConf->getValue() / 100.0; rebuild([v](hp::Settings& s) { s.minConfidence = v; }); };
    sMinMs->onValueChange = [=] { double v = sMinMs->getValue(); rebuild([v](hp::Settings& s) { s.minNoteMs = v; }); };
    tSplit->onClick = [=] { bool v = tSplit->getToggleState(); rebuild([v](hp::Settings& s) { s.splitRepeated = v; }); };
    tHints->onClick = [=] { bool v = tHints->getToggleState(); rebuild([v](hp::Settings& s) { s.useFileNameHints = v; }); };

    tChords->onClick = [=] { bool v = tChords->getToggleState(); light([v](hp::Settings& s) { s.genChords = v; }); };
    tBass->onClick = [=] { bool v = tBass->getToggleState(); light([v](hp::Settings& s) { s.genBass = v; }); };
    cStyle.onChange = [=] { int v = juce::jmax(0, cStyle.getSelectedItemIndex()); light([v](hp::Settings& s) { s.chordStyle = v; }); };
    tOutMel->onClick = [=] { bool v = tOutMel->getToggleState(); light([v](hp::Settings& s) { s.outMelody = v; }); };
    tOutCh->onClick = [=] { bool v = tOutCh->getToggleState(); light([v](hp::Settings& s) { s.outChords = v; }); };
    tOutBass->onClick = [=] { bool v = tOutBass->getToggleState(); light([v](hp::Settings& s) { s.outBass = v; }); };
    tSound->onClick = [=] { bool v = tSound->getToggleState(); light([v](hp::Settings& s) { s.internalSound = v; }); };

    loadFromProcessor();
}

void SettingsPanel::loadFromProcessor()
{
    loading = true;
    const auto s = proc.getSettings();
    tAutoBpm->setToggleState(s.autoBpm, juce::dontSendNotification);
    sBpm->setValue(s.bpm, juce::dontSendNotification);
    sBpm->setEnabled(!s.autoBpm);
    int qi = s.quantize == 4 ? 1 : s.quantize == 8 ? 2 : s.quantize == 16 ? 3 : s.quantize == 32 ? 4 : 0;
    cQuant.setSelectedItemIndex(qi, juce::dontSendNotification);
    sTranspose->setValue(s.transpose, juce::dontSendNotification);
    tSnap->setToggleState(s.snapToKey, juce::dontSendNotification);
    sGate->setValue(s.noiseGateDb, juce::dontSendNotification);
    sConf->setValue(s.minConfidence * 100.0, juce::dontSendNotification);
    sMinMs->setValue(s.minNoteMs, juce::dontSendNotification);
    tSplit->setToggleState(s.splitRepeated, juce::dontSendNotification);
    tHints->setToggleState(s.useFileNameHints, juce::dontSendNotification);
    tChords->setToggleState(s.genChords, juce::dontSendNotification);
    tBass->setToggleState(s.genBass, juce::dontSendNotification);
    cStyle.setSelectedItemIndex(juce::jlimit(0, 1, s.chordStyle), juce::dontSendNotification);
    tOutMel->setToggleState(s.outMelody, juce::dontSendNotification);
    tOutCh->setToggleState(s.outChords, juce::dontSendNotification);
    tOutBass->setToggleState(s.outBass, juce::dontSendNotification);
    tSound->setToggleState(s.internalSound, juce::dontSendNotification);
    loading = false;
}

int SettingsPanel::layout(int width)
{
    const int pad = 16, w = width - pad * 2;
    int y = 8;

    auto sec = [&](juce::Label* l) { y += 6; l->setBounds(pad, y, w, 22); y += 28; };
    auto tog = [&](juce::ToggleButton* t) { t->setBounds(pad, y, w, 24); y += 28; };
    auto sliderRow = [&](juce::Label* l, juce::Slider* s)
    {
        l->setBounds(pad, y, w, 18);
        y += 18;
        s->setBounds(pad, y, w, 26);
        y += 32;
    };
    auto comboRow = [&](juce::Label* l, juce::ComboBox& c)
    {
        l->setBounds(pad, y + 2, w - 110, 22);
        c.setBounds(pad + w - 104, y, 104, 26);
        y += 32;
    };
    auto two = [&](juce::TextButton* a, juce::TextButton* b)
    {
        const int bw = (w - 8) / 2;
        a->setBounds(pad, y, bw, 28);
        b->setBounds(pad + bw + 8, y, bw, 28);
        y += 36;
    };

    sec(secAnalysis);
    tog(tAutoBpm);
    sliderRow(lBpm, sBpm);
    comboRow(lQuant, cQuant);
    sliderRow(lTranspose, sTranspose);
    tog(tSnap);

    sec(secFilter);
    sliderRow(lGate, sGate);
    sliderRow(lConf, sConf);
    sliderRow(lMinMs, sMinMs);
    tog(tSplit);
    tog(tHints);

    sec(secChords);
    tog(tChords);
    tog(tBass);
    comboRow(lStyle, cStyle);

    sec(secEdit);
    two(bUndo, bRedo);
    two(bLegato, bHuman);
    two(bOctUp, bOctDn);
    two(bAll, bDel);

    sec(secOut);
    tog(tOutMel);
    tog(tOutCh);
    tog(tOutBass);
    tog(tSound);

    sec(secTools);
    bScores->setBounds(pad, y, w, 30);
    y += 44;

    setSize(width, y);
    return y;
}

//==============================================================================
//  HoangEditor
//==============================================================================
HoangEditor::HoangEditor(HoangProcessor& p)
    : juce::AudioProcessorEditor(&p), proc(p), panel(p, roll)
{
    setLookAndFeel(&laf);

    addAndMakeVisible(roll);
    addAndMakeVisible(wave);
    viewport.setViewedComponent(&panel, false);
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);

    fileLabel.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    fileLabel.setText(T("Chưa có file"), juce::dontSendNotification);
    fileLabel.setMinimumHorizontalScale(0.8f);
    addAndMakeVisible(fileLabel);

    statusLabel.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    statusLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(statusLabel);

    infoLabel.setFont(13.0f);
    infoLabel.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(infoLabel);

    for (auto* b : { &browseBtn, &analyzeBtn, &resetBtn, &playBtn, &saveBtn })
        addAndMakeVisible(b);
    dragBtn.setButtonText("DRAG MIDI");
    addAndMakeVisible(dragBtn);

    analyzeBtn.setColour(juce::TextButton::buttonColourId, accent);
    analyzeBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff1e1605));
    dragBtn.setColour(juce::TextButton::buttonColourId, accent);
    dragBtn.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff1e1605));

    browseBtn.onClick = [this] { browse(); };
    analyzeBtn.onClick = [this] { proc.reanalyze(); };
    resetBtn.onClick = [this] { proc.resetAll(); };
    saveBtn.onClick = [this] { saveAs(); };
    playBtn.onClick = [this]
    {
        if (proc.isPreviewing()) proc.stopPreview();
        else proc.startPreview();
    };
    dragBtn.onClick = [this] { setStatus(T("GIỮ CHUỘT VÀ KÉO VÀO FL STUDIO"), accent); };
    dragBtn.onDragStart = [this] { startDrag(); };

    panel.onMessage = [this](const juce::String& m) { overrideInfo = m; infoLabel.setText(m, juce::dontSendNotification); };

    roll.onViewChanged = [this] { wave.setView(roll.getScrollBeat(), roll.getPxPerBeat()); };
    roll.onEdited = [this](const std::vector<hp::Note>& n) { proc.setMelody(n); };

    setResizable(true, true);
    setResizeLimits(900, 560, 2400, 1500);
    setSize(1120, 720);

    syncFromProcessor();
    startTimerHz(30);
}

HoangEditor::~HoangEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void HoangEditor::paint(juce::Graphics& g)
{
    g.fillAll(bg);

    // thanh file
    g.setColour(hpui::panel);
    g.fillRect(0, 64, getWidth(), 56);
    // thanh dưới
    g.fillRect(0, getHeight() - 64, getWidth(), 64);

    // logo
    juce::Rectangle<float> box(22.0f, 13.0f, 38.0f, 38.0f);
    g.setColour(accent);
    g.fillRoundedRectangle(box, 8.0f);
    g.setColour(juce::Colour(0xff281c06));
    for (int i = 0; i < 3; ++i) g.fillRect(box.getX() + 8.0f, box.getY() + 8.0f + i * 9.0f, 22.0f, 4.0f);

    g.setColour(accent);
    g.setFont(juce::FontOptions(28.0f, juce::Font::bold | juce::Font::italic));
    const juce::String part1 = T("HOÀNG PRODUCER");
    g.drawText(part1, 70, 8, 330, 48, juce::Justification::centredLeft, false);

    juce::GlyphArrangement ga;
    ga.addLineOfText(juce::Font(juce::FontOptions(28.0f, juce::Font::bold | juce::Font::italic)), part1, 0.0f, 0.0f);
    const int w = (int) ga.getBoundingBox(0, -1, true).getWidth();
    g.setColour(text);
    g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText("MIDI", 70 + w + 6, 8, 80, 48, juce::Justification::centredLeft, false);
}

void HoangEditor::resized()
{
    auto r = getLocalBounds();

    auto header = r.removeFromTop(64);
    statusLabel.setBounds(header.removeFromRight(420).withTrimmedRight(24));

    auto bar = r.removeFromTop(56).reduced(18, 10);
    resetBtn.setBounds(bar.removeFromRight(84));
    bar.removeFromRight(8);
    analyzeBtn.setBounds(bar.removeFromRight(124));
    bar.removeFromRight(8);
    browseBtn.setBounds(bar.removeFromRight(104));
    bar.removeFromRight(12);
    fileLabel.setBounds(bar);

    auto bottom = r.removeFromBottom(64).reduced(18, 14);
    dragBtn.setBounds(bottom.removeFromRight(130));
    bottom.removeFromRight(8);
    saveBtn.setBounds(bottom.removeFromRight(120));
    bottom.removeFromRight(8);
    playBtn.setBounds(bottom.removeFromRight(86));
    bottom.removeFromRight(12);
    infoLabel.setBounds(bottom);

    viewport.setBounds(r.removeFromRight(300));
    panel.layout(viewport.getMaximumVisibleWidth());

    auto center = r.reduced(16, 8);
    wave.setBounds(center.removeFromBottom(64));
    roll.setBounds(center);
}

//==============================================================================
bool HoangEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File(f).existsAsFile()) return true;
    return false;
}

void HoangEditor::filesDropped(const juce::StringArray& files, int, int)
{
    roll.setDropHighlight(false);
    for (auto& f : files)
        if (juce::File(f).existsAsFile()) { proc.analyzeFile(juce::File(f)); break; }
}

void HoangEditor::browse()
{
    chooser = std::make_unique<juce::FileChooser>(T("Chọn file audio"), juce::File(),
                                                  "*.wav;*.mp3;*.flac;*.ogg;*.aiff;*.aif;*.m4a;*.wma;*.aac");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [this](const juce::FileChooser& fc)
                         {
                             auto f = fc.getResult();
                             if (f.existsAsFile()) proc.analyzeFile(f);
                         });
}

void HoangEditor::saveAs()
{
    if (proc.getMelody().empty()) { setStatus(T("CHƯA CÓ MIDI"), error); return; }
    auto name = proc.getSourceFile() == juce::File() ? juce::String("HoangProducerMidi")
                                                     : proc.getSourceFile().getFileNameWithoutExtension();
    auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                     .getChildFile(juce::File::createLegalFileName(name) + ".mid");
    chooser = std::make_unique<juce::FileChooser>(T("Lưu file MIDI"), start, "*.mid");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                             | juce::FileBrowserComponent::warnAboutOverwriting,
                         [this](const juce::FileChooser& fc)
                         {
                             auto f = fc.getResult();
                             if (f == juce::File()) return;
                             if (f.getFileExtension().isEmpty()) f = f.withFileExtension(".mid");
                             if (proc.writeMidiFile(f)) setStatus(T("ĐÃ LƯU MIDI"), ok);
                             else setStatus(T("KHÔNG LƯU ĐƯỢC"), error);
                         });
}

void HoangEditor::startDrag()
{
    auto f = proc.exportTemp();
    if (f == juce::File())
    {
        setStatus(T("CHƯA CÓ MIDI"), error);
        return;
    }
    juce::DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this);
}

void HoangEditor::setStatus(const juce::String& s, juce::Colour c)
{
    statusLabel.setText(s, juce::dontSendNotification);
    statusLabel.setColour(juce::Label::textColourId, c);
}

//==============================================================================
void HoangEditor::syncFromProcessor()
{
    const auto s = proc.getSettings();
    roll.setSnap(s.quantize > 0 ? 4.0 / s.quantize : 0.25);
    roll.setNotes(proc.getMelody(), proc.getTotalBeats());
    roll.setScale(proc.getKey());
    wave.setBpm(proc.getBpmUsed());
    std::vector<float> mn, mx;
    proc.getWaveform(mn, mx);
    wave.setWave(std::move(mn), std::move(mx), hp::kAnalysisRate, HoangProcessor::kWaveBlock);
    wave.setView(roll.getScrollBeat(), roll.getPxPerBeat());
    roll.setExtras(proc.getExtras());

    auto src = proc.getSourceName();
    fileLabel.setText(src.isEmpty() ? T("Chưa có file") : src, juce::dontSendNotification);
    seenRevision = proc.getRevision();
    seenExtras = proc.getExtrasRevision();
    panel.loadFromProcessor();
    updateInfo();
}

void HoangEditor::updateInfo()
{
    auto notes = roll.getNotes();
    if (notes.empty() && proc.getSourceName().isEmpty())
    {
        infoLabel.setText("HOANG PRODUCER MIDI  -  YIN pitch detection", juce::dontSendNotification);
        return;
    }
    auto k = proc.getKey();
    juce::String t = "Key: " + juce::String(hp::keyName(k)) + "    -    BPM: " + juce::String(proc.getBpmUsed(), 1)
                     + "    -    " + juce::String((int) notes.size()) + " notes";
    auto ex = proc.getExtras();
    if (!ex.segs.empty())
    {
        t += T("    -    Hợp âm: ");
        for (size_t i = 0; i < ex.segs.size() && i < 8; ++i) t += juce::String(ex.segs[i].name) + " ";
        if (ex.segs.size() > 8) t += "...";
    }
    infoLabel.setText(t, juce::dontSendNotification);
}

void HoangEditor::timerCallback()
{
    const bool busy = proc.isBusy();
    roll.setBusy(busy, proc.getProgress(), proc.getStatusText());

    const auto status = proc.getStatusText();
    juce::Colour c = muted;
    if (busy) c = accent;
    else if (status.startsWith("MIDI")) c = ok;
    else if (status.containsIgnoreCase("LỖI") || status.containsIgnoreCase("KHÔNG")) c = error;
    if (statusLabel.getText() != status || statusLabel.findColour(juce::Label::textColourId) != c)
        setStatus(status, c);

    if (proc.getRevision() != seenRevision)
    {
        syncFromProcessor();
    }
    else if (proc.getExtrasRevision() != seenExtras)
    {
        seenExtras = proc.getExtrasRevision();
        roll.setExtras(proc.getExtras());
        overrideInfo = {};
        updateInfo();
    }

    const double ph = proc.getPlayheadBeat();
    if (ph != lastPlayhead)
    {
        lastPlayhead = ph;
        roll.setPlayhead(ph);
        wave.setPlayhead(ph);
    }

    const juce::String want = proc.isPreviewing() ? "STOP" : "PLAY";
    if (playBtn.getButtonText() != want) playBtn.setButtonText(want);
}

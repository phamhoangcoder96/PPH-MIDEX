#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::String T(const char* utf8) { return juce::String::fromUTF8(utf8); }

//==============================================================================
HoangProcessor::HoangProcessor()
    : juce::AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    formatManager.registerBasicFormats();
    synth.addSound(new HpSineSound());
    for (int i = 0; i < 10; ++i) synth.addVoice(new HpSineVoice());
    setStatus("DROP AUDIO");
}

HoangProcessor::~HoangProcessor()
{
    cancelFlag = true;
    worker.stopThread(5000);
}

bool HoangProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void HoangProcessor::prepareToPlay(double sampleRate, int)
{
    synth.setCurrentPlaybackSampleRate(sampleRate);
    lastEndBeat = -1.0;
    wasPlaying = false;
    std::memset(active, 0, sizeof(active));
}

juce::AudioProcessorEditor* HoangProcessor::createEditor() { return new HoangEditor(*this); }

//==============================================================================
//  Audio thread: phát MIDI theo transport của host (FL Studio)
//==============================================================================
void HoangProcessor::releaseAll(juce::MidiBuffer& midi, int samplePos)
{
    for (int ch = 0; ch < 16; ++ch)
        for (int p = 0; p < 128; ++p)
            if (active[ch][p])
            {
                midi.addEvent(juce::MidiMessage::noteOff(ch + 1, p), samplePos);
                active[ch][p] = false;
            }
}

void HoangProcessor::emitNotes(const std::vector<hp::Note>& notes, int channel, double startBeat, double endBeat,
                               double bps, juce::MidiBuffer& midi)
{
    const int blockLen = (int) std::max(1.0, std::round((endBeat - startBeat) / bps));
    auto offsetOf = [&](double beat)
    {
        return juce::jlimit(0, blockLen - 1, (int) ((beat - startBeat) / bps));
    };

    for (const auto& note : notes)
    {
        if (note.start >= endBeat) break;                 // danh sách đã sắp theo start
        const double e = note.end();
        if (e < startBeat) continue;
        const int p = juce::jlimit(0, 127, note.pitch);

        if (note.start >= startBeat)
        {
            midi.addEvent(juce::MidiMessage::noteOn(channel + 1, p, (juce::uint8) juce::jlimit(1, 127, note.velocity)),
                          offsetOf(note.start));
            active[channel][p] = true;
        }
        if (e >= startBeat && e < endBeat && active[channel][p])
        {
            midi.addEvent(juce::MidiMessage::noteOff(channel + 1, p), offsetOf(e));
            active[channel][p] = false;
        }
    }
}

void HoangProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    midi.clear();
    const int n = buffer.getNumSamples();

    bool hostPlaying = false;
    double ppq = 0.0, hostBpm = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hostPlaying = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition()) ppq = *p;
            if (auto b = pos->getBpm()) hostBpm = *b;
        }

    double bpm = hostBpm > 0.0 ? hostBpm : bpmUsed.load();
    if (bpm <= 0.0) bpm = 120.0;

    if (previewRestart.exchange(false))
    {
        previewPos = 0.0;
        releaseAll(midi, 0);
        lastEndBeat = -1.0;
    }

    const bool previewing = previewOn.load() && !hostPlaying;
    const bool playing = hostPlaying || previewing;

    if (!playing)
    {
        if (wasPlaying) releaseAll(midi, 0);
        wasPlaying = false;
        lastEndBeat = -1.0;
        playheadBeat = -1.0;
        synth.renderNextBlock(buffer, midi, 0, n);   // cho các nốt đang tắt dần kết thúc
        return;
    }
    wasPlaying = true;

    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    const double bps = bpm / 60.0 / sr;                        // beat mỗi sample
    const double startBeat = hostPlaying ? ppq : previewPos;
    const double endBeat = startBeat + n * bps;

    if (lastEndBeat >= 0.0 && std::abs(startBeat - lastEndBeat) > 0.02)   // nhảy vị trí / loop
        releaseAll(midi, 0);
    lastEndBeat = endBeat;
    playheadBeat = startBeat;

    {
        juce::ScopedTryLock sl(lock);
        if (sl.isLocked())
        {
            if (aOutMel.load()) emitNotes(melody, 0, startBeat, endBeat, bps, midi);
            if (aOutCh.load()) emitNotes(extras.chords, 1, startBeat, endBeat, bps, midi);
            if (aOutBass.load()) emitNotes(extras.bass, 2, startBeat, endBeat, bps, midi);
        }
    }

    if (previewing)
    {
        previewPos = endBeat;
        if (endBeat > totalBeats.load() + 1.0) previewOn = false;
    }

    if (aSound.load() || previewing)
        synth.renderNextBlock(buffer, midi, 0, n);
}

void HoangProcessor::startPreview()
{
    previewRestart = true;
    previewOn = true;
}

void HoangProcessor::stopPreview() { previewOn = false; }

//==============================================================================
//  Phân tích
//==============================================================================
void HoangProcessor::setStatus(const juce::String& s)
{
    const juce::ScopedLock sl(lock);
    statusText = s;
}

juce::String HoangProcessor::getStatusText() const
{
    const juce::ScopedLock sl(lock);
    return statusText;
}

juce::String HoangProcessor::getSourceName() const
{
    const juce::ScopedLock sl(lock);
    return sourceFile.getFileName();
}

void HoangProcessor::analyzeFile(const juce::File& f)
{
    if (!f.existsAsFile())
    {
        setStatus(T("FILE KHÔNG TỒN TẠI"));
        return;
    }
    cancelFlag = true;
    worker.stopThread(8000);
    {
        const juce::ScopedLock sl(lock);
        pendingFile = f;
        sourceFile = f;
    }
    cancelFlag = false;
    busy = true;
    progress = 0.0f;
    stopPreview();
    setStatus("ANALYZING...");
    worker.startThread();
}

void HoangProcessor::reanalyze()
{
    juce::File f;
    { const juce::ScopedLock sl(lock); f = sourceFile; }
    if (f != juce::File()) analyzeFile(f);
}

void HoangProcessor::resetAll()
{
    cancelFlag = true;
    worker.stopThread(8000);
    stopPreview();
    {
        const juce::ScopedLock sl(lock);
        track = {};
        melody.clear();
        extras = {};
        waveMin.clear();
        waveMax.clear();
        key = {};
        sourceFile = juce::File();
        audioDuration = 0.0;
    }
    busy = false;
    totalBeats = 0.0;
    setStatus("DROP AUDIO");
    ++revision;
    ++extrasRevision;
}

bool HoangProcessor::loadMono(const juce::File& f, std::vector<float>& out, double& durationSec)
{
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(f));
    if (reader == nullptr || reader->lengthInSamples <= 0) return false;

    const juce::int64 total = reader->lengthInSamples;
    const int channels = (int) reader->numChannels;
    const double srcRate = reader->sampleRate;
    std::vector<float> mono((size_t) total, 0.0f);

    constexpr int chunk = 65536;
    juce::AudioBuffer<float> buf(juce::jmax(1, channels), chunk);
    for (juce::int64 pos = 0; pos < total; pos += chunk)
    {
        if (cancelFlag.load()) return false;
        const int num = (int) juce::jmin<juce::int64>(chunk, total - pos);
        reader->read(&buf, 0, num, pos, true, channels > 1);
        for (int i = 0; i < num; ++i)
        {
            float s = 0.0f;
            for (int c = 0; c < channels; ++c) s += buf.getSample(c, i);
            mono[(size_t) (pos + i)] = s / (float) juce::jmax(1, channels);
        }
        progress = 0.25f * (float) pos / (float) total;
    }

    const double ratio = srcRate / (double) hp::kAnalysisRate;
    if (std::abs(ratio - 1.0) < 1e-6)
    {
        out = std::move(mono);
    }
    else
    {
        // lọc thông thấp đơn giản (trung bình trượt) trước khi hạ tần số lấy mẫu để giảm aliasing
        if (ratio > 1.5)
        {
            const int w = (int) std::round(ratio);
            std::vector<float> filtered(mono.size());
            double acc = 0.0;
            for (size_t i = 0; i < mono.size(); ++i)
            {
                acc += mono[i];
                if (i >= (size_t) w) acc -= mono[i - (size_t) w];
                filtered[i] = (float) (acc / w);
            }
            mono.swap(filtered);
        }
        const int outN = (int) std::floor((double) mono.size() / ratio);
        out.assign((size_t) juce::jmax(0, outN), 0.0f);
        juce::LagrangeInterpolator interp;
        interp.process(ratio, mono.data(), out.data(), outN);
    }

    float peak = 0.0f;
    for (float v : out) peak = std::max(peak, std::abs(v));
    if (peak > 1e-6f)
    {
        const float g = 0.99f / peak;
        for (auto& v : out) v *= g;
    }
    durationSec = (double) out.size() / hp::kAnalysisRate;
    return !out.empty();
}

void HoangProcessor::runAnalysis()
{
    juce::File f;
    { const juce::ScopedLock sl(lock); f = pendingFile; }

    setStatus(T("Đang đọc audio..."));
    std::vector<float> mono;
    double dur = 0.0;
    if (!loadMono(f, mono, dur))
    {
        if (!cancelFlag.load()) setStatus(T("LỖI ĐỌC FILE"));
        busy = false;
        return;
    }

    setStatus(T("Đang dò cao độ..."));
    auto tr = hp::analyzeYin(mono, hp::kAnalysisRate, cancelFlag,
                             [this](float p) { progress = 0.25f + 0.75f * p; });
    if (cancelFlag.load()) { busy = false; return; }

    const double eb = hp::estimateBpm(tr);

    // sóng âm thu gọn cho UI
    std::vector<float> mn, mx;
    const size_t blocks = (mono.size() + kWaveBlock - 1) / kWaveBlock;
    mn.assign(blocks, 0.0f);
    mx.assign(blocks, 0.0f);
    for (size_t b = 0; b < blocks; ++b)
    {
        float lo = 0.0f, hi = 0.0f;
        const size_t end = std::min(mono.size(), (b + 1) * (size_t) kWaveBlock);
        for (size_t i = b * (size_t) kWaveBlock; i < end; ++i) { lo = std::min(lo, mono[i]); hi = std::max(hi, mono[i]); }
        mn[b] = lo;
        mx[b] = hi;
    }

    {
        const juce::ScopedLock sl(lock);
        track = std::move(tr);
        estBpm = eb;
        audioDuration = dur;
        waveMin = std::move(mn);
        waveMax = std::move(mx);
    }
    rebuildNotes();
    progress = 1.0f;
    busy = false;
}

void HoangProcessor::rebuildNotes()
{
    hp::PitchTrack tr;
    hp::Settings s;
    double eb = 120.0, dur = 0.0;
    juce::String name;
    {
        const juce::ScopedLock sl(lock);
        tr = track;
        s = settings;
        eb = estBpm;
        dur = audioDuration;
        name = sourceFile.getFileNameWithoutExtension();
    }
    if (tr.count() == 0) return;

    auto raw = hp::segmentNotes(tr, s);
    hp::FileHints hints;
    if (s.useFileNameHints) hints = hp::parseFileName(name.toStdString());

    const double bpm = s.autoBpm ? (hints.hasBpm ? hints.bpm : eb) : s.bpm;

    hp::Key k;
    if (hints.hasKey) { k.tonic = hints.tonic; k.minor = hints.minor; k.valid = true; }
    else k = hp::detectKey(raw);

    auto notes = hp::postProcessNotes(raw, s, bpm, k);
    const double total = dur * bpm / 60.0;

    {
        const juce::ScopedLock sl(lock);
        melody = std::move(notes);
        key = k;
        totalBeats = total;
        regenExtrasLocked(s);
    }
    bpmUsed = bpm;
    setStatus(melody.empty() ? T("KHÔNG TÌM THẤY NỐT") : "MIDI READY");
    ++revision;
    ++extrasRevision;
}

void HoangProcessor::regenExtrasLocked(const hp::Settings& s)
{
    if ((s.genChords || s.genBass) && key.valid && !melody.empty())
        extras = hp::generateChords(melody, key, totalBeats.load(), s.chordStyle, s.genChords, s.genBass);
    else
        extras = {};
}

//==============================================================================
//  Dữ liệu cho UI
//==============================================================================
hp::Settings HoangProcessor::getSettings() const
{
    const juce::ScopedLock sl(lock);
    return settings;
}

void HoangProcessor::syncAtomics(const hp::Settings& s)
{
    aOutMel = s.outMelody;
    aOutCh = s.outChords;
    aOutBass = s.outBass;
    aSound = s.internalSound;
}

void HoangProcessor::updateSettings(const std::function<void(hp::Settings&)>& fn, bool rebuild)
{
    hp::Settings s;
    bool haveTrack = false;
    juce::File src;
    {
        const juce::ScopedLock sl(lock);
        fn(settings);
        s = settings;
        haveTrack = track.count() > 0;
        src = sourceFile;
    }
    syncAtomics(s);

    if (rebuild)
    {
        if (haveTrack) rebuildNotes();
        else if (src.existsAsFile() && !busy.load()) analyzeFile(src);   // vừa khôi phục project: phân tích lại từ file gốc
    }
    else
    {
        {
            const juce::ScopedLock sl(lock);
            regenExtrasLocked(s);
        }
        ++extrasRevision;
    }
}

std::vector<hp::Note> HoangProcessor::getMelody() const
{
    const juce::ScopedLock sl(lock);
    return melody;
}

void HoangProcessor::setMelody(const std::vector<hp::Note>& notes)
{
    hp::Settings s;
    {
        const juce::ScopedLock sl(lock);
        melody = notes;
        std::stable_sort(melody.begin(), melody.end(),
                         [](const hp::Note& a, const hp::Note& b) { return a.start < b.start; });
        s = settings;
        regenExtrasLocked(s);
    }
    ++extrasRevision;
}

hp::ChordResult HoangProcessor::getExtras() const
{
    const juce::ScopedLock sl(lock);
    return extras;
}

void HoangProcessor::getWaveform(std::vector<float>& mn, std::vector<float>& mx) const
{
    const juce::ScopedLock sl(lock);
    mn = waveMin;
    mx = waveMax;
}

hp::Key HoangProcessor::getKey() const
{
    const juce::ScopedLock sl(lock);
    return key;
}

//==============================================================================
//  Xuất MIDI
//==============================================================================
bool HoangProcessor::writeMidiFile(const juce::File& file) const
{
    std::vector<hp::Note> mel;
    hp::ChordResult ex;
    hp::Settings s;
    {
        const juce::ScopedLock sl(lock);
        mel = melody;
        ex = extras;
        s = settings;
    }
    if (mel.empty()) return false;

    const double bpm = bpmUsed.load() > 0 ? bpmUsed.load() : 120.0;
    constexpr int ppq = 480;

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote(ppq);

    juce::MidiMessageSequence tempo;
    tempo.addEvent(juce::MidiMessage::textMetaEvent(3, "HOANG PRODUCER MIDI"), 0);
    tempo.addEvent(juce::MidiMessage::tempoMetaEvent((int) std::round(60000000.0 / bpm)), 0);
    tempo.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0);
    mf.addTrack(tempo);

    auto addTrack = [&](const char* name, const std::vector<hp::Note>& notes, int channel)
    {
        juce::MidiMessageSequence seq;
        seq.addEvent(juce::MidiMessage::textMetaEvent(3, name), 0);
        for (const auto& n : notes)
        {
            const double on = std::round(n.start * ppq);
            double off = std::round(n.end() * ppq);
            if (off <= on) off = on + 1;
            const int p = juce::jlimit(0, 127, n.pitch);
            seq.addEvent(juce::MidiMessage::noteOn(channel, p, (juce::uint8) juce::jlimit(1, 127, n.velocity)), on);
            seq.addEvent(juce::MidiMessage::noteOff(channel, p), off);
        }
        seq.updateMatchedPairs();
        mf.addTrack(seq);
    };

    addTrack("Melody", mel, 1);
    if (s.genChords && !ex.chords.empty()) addTrack("Chords", ex.chords, 2);
    if (s.genBass && !ex.bass.empty()) addTrack("Bass", ex.bass, 3);

    file.getParentDirectory().createDirectory();
    juce::FileOutputStream os(file);
    if (!os.openedOk()) return false;
    os.setPosition(0);
    os.truncate();
    return mf.writeTo(os, 1);
}

static juce::String safeName(const juce::File& src)
{
    juce::String n = src == juce::File() ? juce::String("HoangProducerMidi") : src.getFileNameWithoutExtension();
    return juce::File::createLegalFileName(n);
}

juce::File HoangProcessor::exportTemp() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("HoangProducerMidi");
    dir.createDirectory();
    juce::File src;
    { const juce::ScopedLock sl(lock); src = sourceFile; }
    auto f = dir.getChildFile(safeName(src) + ".mid");
    return writeMidiFile(f) ? f : juce::File();
}

juce::File HoangProcessor::flScoresFolder()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Image-Line").getChildFile("FL Studio").getChildFile("Presets").getChildFile("Scores");
}

juce::File HoangProcessor::exportToFlScores() const
{
    auto dir = flScoresFolder().getChildFile("HOANG PRODUCER MIDI");
    dir.createDirectory();
    juce::File src;
    { const juce::ScopedLock sl(lock); src = sourceFile; }
    auto f = dir.getChildFile(safeName(src) + ".mid");
    return writeMidiFile(f) ? f : juce::File();
}

//==============================================================================
//  Lưu / khôi phục project (FL lưu cùng file .flp)
//==============================================================================
void HoangProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::XmlElement xml("HOANGMIDI");
    {
        const juce::ScopedLock sl(lock);
        xml.setAttribute("noiseGate", settings.noiseGateDb);
        xml.setAttribute("minConf", settings.minConfidence);
        xml.setAttribute("minNoteMs", settings.minNoteMs);
        xml.setAttribute("quantize", settings.quantize);
        xml.setAttribute("autoBpm", settings.autoBpm);
        xml.setAttribute("bpm", settings.bpm);
        xml.setAttribute("transpose", settings.transpose);
        xml.setAttribute("split", settings.splitRepeated);
        xml.setAttribute("snapKey", settings.snapToKey);
        xml.setAttribute("hints", settings.useFileNameHints);
        xml.setAttribute("genChords", settings.genChords);
        xml.setAttribute("genBass", settings.genBass);
        xml.setAttribute("chordStyle", settings.chordStyle);
        xml.setAttribute("outMel", settings.outMelody);
        xml.setAttribute("outCh", settings.outChords);
        xml.setAttribute("outBass", settings.outBass);
        xml.setAttribute("sound", settings.internalSound);
        xml.setAttribute("source", sourceFile.getFullPathName());
        xml.setAttribute("bpmUsed", bpmUsed.load());
        xml.setAttribute("totalBeats", totalBeats.load());
        xml.setAttribute("keyTonic", key.tonic);
        xml.setAttribute("keyMinor", key.minor);
        xml.setAttribute("keyValid", key.valid);
        for (const auto& n : melody)
        {
            auto* e = xml.createNewChildElement("N");
            e->setAttribute("s", n.start);
            e->setAttribute("l", n.length);
            e->setAttribute("p", n.pitch);
            e->setAttribute("v", n.velocity);
        }
    }
    copyXmlToBinary(xml, destData);
}

void HoangProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml == nullptr || !xml->hasTagName("HOANGMIDI")) return;

    hp::Settings s;
    {
        const juce::ScopedLock sl(lock);
        settings.noiseGateDb = xml->getDoubleAttribute("noiseGate", settings.noiseGateDb);
        settings.minConfidence = xml->getDoubleAttribute("minConf", settings.minConfidence);
        settings.minNoteMs = xml->getDoubleAttribute("minNoteMs", settings.minNoteMs);
        settings.quantize = xml->getIntAttribute("quantize", settings.quantize);
        settings.autoBpm = xml->getBoolAttribute("autoBpm", settings.autoBpm);
        settings.bpm = xml->getDoubleAttribute("bpm", settings.bpm);
        settings.transpose = xml->getIntAttribute("transpose", settings.transpose);
        settings.splitRepeated = xml->getBoolAttribute("split", settings.splitRepeated);
        settings.snapToKey = xml->getBoolAttribute("snapKey", settings.snapToKey);
        settings.useFileNameHints = xml->getBoolAttribute("hints", settings.useFileNameHints);
        settings.genChords = xml->getBoolAttribute("genChords", settings.genChords);
        settings.genBass = xml->getBoolAttribute("genBass", settings.genBass);
        settings.chordStyle = xml->getIntAttribute("chordStyle", settings.chordStyle);
        settings.outMelody = xml->getBoolAttribute("outMel", settings.outMelody);
        settings.outChords = xml->getBoolAttribute("outCh", settings.outChords);
        settings.outBass = xml->getBoolAttribute("outBass", settings.outBass);
        settings.internalSound = xml->getBoolAttribute("sound", settings.internalSound);
        s = settings;

        sourceFile = juce::File(xml->getStringAttribute("source"));
        bpmUsed = xml->getDoubleAttribute("bpmUsed", 120.0);
        totalBeats = xml->getDoubleAttribute("totalBeats", 0.0);
        key.tonic = xml->getIntAttribute("keyTonic", 0);
        key.minor = xml->getBoolAttribute("keyMinor", false);
        key.valid = xml->getBoolAttribute("keyValid", false);

        melody.clear();
        for (auto* e : xml->getChildWithTagNameIterator("N"))
        {
            hp::Note n;
            n.start = e->getDoubleAttribute("s");
            n.length = e->getDoubleAttribute("l");
            n.pitch = e->getIntAttribute("p", 60);
            n.velocity = e->getIntAttribute("v", 100);
            melody.push_back(n);
        }
        regenExtrasLocked(s);
    }
    syncAtomics(s);
    setStatus(melody.empty() ? "DROP AUDIO" : "MIDI READY");
    ++revision;
    ++extrasRevision;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HoangProcessor(); }

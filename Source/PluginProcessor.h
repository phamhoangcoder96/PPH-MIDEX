#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Dsp/Analysis.h"

/** Giọng sine đơn giản để nghe thử MIDI ngay trong plugin. */
struct HpSineSound : public juce::SynthesiserSound
{
    bool appliesToNote(int) override { return true; }
    bool appliesToChannel(int) override { return true; }
};

struct HpSineVoice : public juce::SynthesiserVoice
{
    bool canPlaySound(juce::SynthesiserSound* s) override { return dynamic_cast<HpSineSound*>(s) != nullptr; }

    void startNote(int midiNote, float velocity, juce::SynthesiserSound*, int) override
    {
        const double freq = 440.0 * std::pow(2.0, (midiNote - 69) / 12.0);
        delta = juce::MathConstants<double>::twoPi * freq / getSampleRate();
        level = velocity * 0.22f;
        phase = 0.0;
        env = 0.0f;
        releasing = false;
    }

    void stopNote(float, bool allowTailOff) override
    {
        if (allowTailOff) releasing = true;
        else { clearCurrentNote(); env = 0.0f; }
    }

    void pitchWheelMoved(int) override {}
    void controllerMoved(int, int) override {}

    void renderNextBlock(juce::AudioBuffer<float>& out, int start, int num) override
    {
        if (!isVoiceActive()) return;
        while (--num >= 0)
        {
            env = releasing ? env * 0.9965f : juce::jmin(1.0f, env + 0.004f);
            const float s = (float) (std::sin(phase) + 0.30 * std::sin(2.0 * phase) + 0.10 * std::sin(3.0 * phase))
                            * level * env;
            for (int ch = 0; ch < out.getNumChannels(); ++ch) out.addSample(ch, start, s);
            phase += delta;
            ++start;
            if (releasing && env < 0.0008f) { clearCurrentNote(); break; }
        }
    }

    double phase = 0.0, delta = 0.0;
    float level = 0.2f, env = 0.0f;
    bool releasing = false;
};

class HoangProcessor : public juce::AudioProcessor
{
public:
    HoangProcessor();
    ~HoangProcessor() override;

    // ---- AudioProcessor ----
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "HOANG PRODUCER MIDI"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ---- Phân tích ----
    void analyzeFile(const juce::File& f);
    void reanalyze();
    void resetAll();
    bool isBusy() const { return busy.load(); }
    float getProgress() const { return progress.load(); }
    juce::String getStatusText() const;
    juce::File getSourceFile() const { return sourceFile; }
    juce::String getSourceName() const;

    // ---- Dữ liệu cho UI (copy, an toàn luồng) ----
    hp::Settings getSettings() const;
    void updateSettings(const std::function<void(hp::Settings&)>& fn, bool rebuild);
    std::vector<hp::Note> getMelody() const;
    void setMelody(const std::vector<hp::Note>& notes);   // sau khi người dùng sửa tay
    hp::ChordResult getExtras() const;
    void getWaveform(std::vector<float>& mn, std::vector<float>& mx) const;
    int getRevision() const { return revision.load(); }
    int getExtrasRevision() const { return extrasRevision.load(); }
    hp::Key getKey() const;
    double getBpmUsed() const { return bpmUsed.load(); }
    double getTotalBeats() const { return totalBeats.load(); }
    double getPlayheadBeat() const { return playheadBeat.load(); }
    bool isPreviewing() const { return previewOn.load(); }
    void startPreview();
    void stopPreview();

    // ---- Xuất MIDI ----
    bool writeMidiFile(const juce::File& file) const;
    juce::File exportTemp() const;
    juce::File exportToFlScores() const;
    static juce::File flScoresFolder();

    static constexpr int kWaveBlock = 128;

private:
    class Worker : public juce::Thread
    {
    public:
        explicit Worker(HoangProcessor& p) : juce::Thread("HoangMidiAnalysis"), owner(p) {}
        void run() override { owner.runAnalysis(); }
        HoangProcessor& owner;
    };

    void runAnalysis();
    bool loadMono(const juce::File& f, std::vector<float>& out, double& durationSec);
    void syncAtomics(const hp::Settings& s);
    void rebuildNotes();                       // từ pitch track hiện có
    void regenExtrasLocked(const hp::Settings& s);
    void setStatus(const juce::String& s);
    void emitNotes(const std::vector<hp::Note>& notes, int channel, double startBeat, double endBeat,
                   double beatsPerSample, juce::MidiBuffer& midi);
    void releaseAll(juce::MidiBuffer& midi, int samplePos);

    // dữ liệu dùng chung (bảo vệ bởi lock)
    mutable juce::CriticalSection lock;
    hp::Settings settings;
    hp::PitchTrack track;
    std::vector<hp::Note> melody;
    hp::ChordResult extras;
    std::vector<float> waveMin, waveMax;
    hp::Key key;
    double estBpm = 120.0;
    double audioDuration = 0.0;
    juce::String statusText;
    juce::File sourceFile;
    juce::File pendingFile;

    std::atomic<int> revision { 0 };         // đổi khi nốt được dựng lại (phân tích / đổi cài đặt)
    std::atomic<int> extrasRevision { 0 };   // đổi khi hợp âm/bass thay đổi
    std::atomic<bool> aOutMel { true }, aOutCh { true }, aOutBass { true }, aSound { true };
    std::atomic<bool> busy { false };
    std::atomic<bool> cancelFlag { false };
    std::atomic<float> progress { 0.0f };
    std::atomic<double> bpmUsed { 120.0 };
    std::atomic<double> totalBeats { 0.0 };
    std::atomic<double> playheadBeat { -1.0 };
    std::atomic<bool> previewOn { false };
    std::atomic<bool> previewRestart { false };

    juce::AudioFormatManager formatManager;
    Worker worker { *this };

    // chỉ dùng ở luồng audio
    juce::Synthesiser synth;
    bool active[16][128] = {};
    bool wasPlaying = false;
    double lastEndBeat = -1.0;
    double previewPos = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HoangProcessor)
};

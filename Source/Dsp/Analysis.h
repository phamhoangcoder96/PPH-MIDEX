#pragma once
#include "Types.h"
#include <atomic>
#include <functional>

/** Phần phân tích thuần C++ (không phụ thuộc JUCE): YIN, tách nốt, BPM, key, hợp âm. */
namespace hp
{
constexpr int kAnalysisRate = 22050;

const char* pitchClassName(int pc);
std::string noteName(int midi);     // quy ước FL Studio: 60 = C5
bool isBlackKey(int midi);

PitchTrack analyzeYin(const std::vector<float>& x, int sampleRate,
                      std::atomic<bool>& cancel,
                      const std::function<void(float)>& progress);

/** Tách nốt thô từ pitch track. start/length tính bằng GIÂY. */
std::vector<Note> segmentNotes(const PitchTrack& t, const Settings& s);

/** Snap theo key, transpose, đổi sang BEAT theo bpm, quantize, giữ đơn âm. Kết quả tính bằng BEAT. */
std::vector<Note> postProcessNotes(const std::vector<Note>& rawSeconds, const Settings& s,
                                   double bpm, const Key& key);

double estimateBpm(const PitchTrack& t);
Key detectKey(const std::vector<Note>& notes);   // trọng số theo độ dài
std::string keyName(const Key& k);
FileHints parseFileName(const std::string& fileNameNoExt);

ChordResult generateChords(const std::vector<Note>& melodyBeats, const Key& key, double totalBeats,
                           int style, bool wantChords, bool wantBass);
} // namespace hp

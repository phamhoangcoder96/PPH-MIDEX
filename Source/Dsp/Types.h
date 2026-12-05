#pragma once
#include <string>
#include <vector>

namespace hp
{
/** Một nốt MIDI. Đơn vị start/length phụ thuộc ngữ cảnh: giây (nốt thô) hoặc beat/quarter note (nốt cuối cùng). */
struct Note
{
    double start = 0.0;
    double length = 0.0;
    int pitch = 60;
    int velocity = 100;
    double end() const { return start + length; }
};

struct ChordSeg
{
    double start = 0.0;   // beats
    double length = 0.0;  // beats
    std::string name;
};

struct Key
{
    int tonic = 0;
    bool minor = false;
    bool valid = false;
};

struct Settings
{
    double noiseGateDb = -45.0;
    double minConfidence = 0.75;
    double minNoteMs = 60.0;
    int lowestNote = 36;
    int highestNote = 96;
    int quantize = 16;          // 0 = tắt; 4, 8, 16, 32
    bool autoBpm = true;
    double bpm = 120.0;
    int transpose = 0;
    bool splitRepeated = true;
    bool snapToKey = false;
    bool useFileNameHints = true;
    bool genChords = false;
    bool genBass = false;
    int chordStyle = 0;         // 0 = bấm cả ô nhịp, 1 = arpeggio
    // Đầu ra MIDI tới host
    bool outMelody = true;
    bool outChords = true;
    bool outBass = true;
    bool internalSound = true;
};

struct PitchTrack
{
    std::vector<float> freq;    // Hz, 0 = không có pitch
    std::vector<float> conf;    // 0..1
    std::vector<float> rms;
    double hopSeconds = 0.0;
    double frameOffsetSeconds = 0.0;
    size_t count() const { return freq.size(); }
};

struct ChordResult
{
    std::vector<Note> chords;   // beats
    std::vector<Note> bass;     // beats
    std::vector<ChordSeg> segs; // beats
};

struct FileHints
{
    bool hasBpm = false;
    double bpm = 0.0;
    bool hasKey = false;
    int tonic = 0;
    bool minor = false;
};
} // namespace hp

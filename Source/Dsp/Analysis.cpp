#include "Analysis.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <regex>
#include <set>
#include <thread>

namespace hp
{
// ---------------------------------------------------------------------------
//  Tên nốt
// ---------------------------------------------------------------------------
static const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

const char* pitchClassName(int pc) { return kNames[((pc % 12) + 12) % 12]; }
std::string noteName(int midi) { return std::string(pitchClassName(midi)) + std::to_string(midi / 12); }

bool isBlackKey(int midi)
{
    int pc = ((midi % 12) + 12) % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

// ---------------------------------------------------------------------------
//  YIN
// ---------------------------------------------------------------------------
PitchTrack analyzeYin(const std::vector<float>& x, int sr, std::atomic<bool>& cancel,
                      const std::function<void(float)>& progress)
{
    constexpr int Window = 1024;
    constexpr int Hop = 256;
    constexpr float MinHz = 55.0f;
    constexpr float MaxHz = 2200.0f;
    constexpr float Threshold = 0.15f;

    const int maxTau = (int) (sr / MinHz);
    const int minTau = std::max(2, (int) (sr / MaxHz));
    const long need = Window + maxTau + 2;
    const long frames = (long) x.size() >= need ? ((long) x.size() - need) / Hop + 1 : 0;

    PitchTrack t;
    t.freq.assign((size_t) frames, 0.0f);
    t.conf.assign((size_t) frames, 0.0f);
    t.rms.assign((size_t) frames, 0.0f);
    t.hopSeconds = Hop / (double) sr;
    t.frameOffsetSeconds = (Window / 2.0) / sr;
    if (frames == 0) return t;

    std::atomic<long> next { 0 };
    std::atomic<long> done { 0 };

    auto worker = [&]()
    {
        std::vector<float> d((size_t) maxTau + 2), cm((size_t) maxTau + 2);
        for (;;)
        {
            long i = next.fetch_add(1);
            if (i >= frames || cancel.load()) break;
            const float* p = x.data() + i * Hop;

            double energy = 0;
            for (int j = 0; j < Window; ++j) energy += (double) p[j] * p[j];
            float rms = (float) std::sqrt(energy / Window);
            t.rms[(size_t) i] = rms;

            if (rms >= 1e-4f)
            {
                for (int tau = 1; tau <= maxTau; ++tau)
                {
                    double sum = 0;
                    const float* q = p + tau;
                    for (int j = 0; j < Window; ++j)
                    {
                        float diff = p[j] - q[j];
                        sum += (double) diff * diff;
                    }
                    d[(size_t) tau] = (float) sum;
                }

                cm[0] = 1.0f;
                double run = 0;
                for (int tau = 1; tau <= maxTau; ++tau)
                {
                    run += d[(size_t) tau];
                    cm[(size_t) tau] = run > 0 ? (float) (d[(size_t) tau] * tau / run) : 1.0f;
                }

                int est = -1;
                for (int tau = minTau; tau < maxTau; ++tau)
                {
                    if (cm[(size_t) tau] < Threshold)
                    {
                        while (tau + 1 < maxTau && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                        est = tau;
                        break;
                    }
                }
                if (est < 0)
                {
                    float best = 1e9f;
                    for (int tau = minTau; tau < maxTau; ++tau)
                        if (cm[(size_t) tau] < best) { best = cm[(size_t) tau]; est = tau; }
                    if (best > 0.4f) est = -1;
                }

                if (est > 0)
                {
                    float better = (float) est;
                    if (est > 1 && est < maxTau)
                    {
                        float s0 = cm[(size_t) est - 1], s1 = cm[(size_t) est], s2 = cm[(size_t) est + 1];
                        float den = 2.0f * (s0 - 2.0f * s1 + s2);
                        if (std::fabs(den) > 1e-9f) better = est + (s0 - s2) / den;
                    }
                    t.freq[(size_t) i] = sr / better;
                    t.conf[(size_t) i] = std::clamp(1.0f - cm[(size_t) est], 0.0f, 1.0f);
                }
            }

            long c = done.fetch_add(1) + 1;
            if ((c & 255) == 0 && progress) progress((float) c / (float) frames);
        }
    };

    unsigned hw = std::thread::hardware_concurrency();
    unsigned nThreads = hw > 1 ? hw - 1 : 1;
    std::vector<std::thread> pool;
    for (unsigned k = 0; k < nThreads; ++k) pool.emplace_back(worker);
    for (auto& th : pool) th.join();

    if (progress) progress(1.0f);
    return t;
}

// ---------------------------------------------------------------------------
//  Tách nốt
// ---------------------------------------------------------------------------
static double toDb(float rms) { return 20.0 * std::log10(std::max(rms, 1e-6f)); }

std::vector<Note> segmentNotes(const PitchTrack& t, const Settings& s)
{
    const int n = (int) t.count();
    std::vector<Note> notes;
    if (n == 0) return notes;

    const float gate = (float) std::pow(10.0, s.noiseGateDb / 20.0);
    std::vector<int> midi((size_t) n, -1);
    for (int i = 0; i < n; ++i)
    {
        if (t.freq[(size_t) i] > 0 && t.conf[(size_t) i] >= s.minConfidence && t.rms[(size_t) i] >= gate)
        {
            int r = (int) std::lround(69 + 12 * std::log2(t.freq[(size_t) i] / 440.0));
            if (r >= s.lowestNote && r <= s.highestNote) midi[(size_t) i] = r;
        }
    }

    // Median 5 frame
    std::vector<int> sm((size_t) n, -1);
    for (int i = 0; i < n; ++i)
    {
        if (midi[(size_t) i] < 0) continue;
        int buf[5], c = 0;
        for (int k = -2; k <= 2; ++k)
        {
            int idx = i + k;
            if (idx >= 0 && idx < n && midi[(size_t) idx] >= 0) buf[c++] = midi[(size_t) idx];
        }
        for (int a = 1; a < c; ++a)   // insertion sort (c <= 5)
            for (int b = a; b > 0 && buf[b - 1] > buf[b]; --b) std::swap(buf[b - 1], buf[b]);
        sm[(size_t) i] = buf[c / 2];
    }

    // Lấp khoảng trống ngắn (<= 2 frame) giữa hai frame cùng cao độ
    for (int i = 1; i < n; ++i)
    {
        if (sm[(size_t) i] >= 0) continue;
        int j = i;
        while (j < n && sm[(size_t) j] < 0) ++j;
        if (j < n && j - i <= 2 && sm[(size_t) i - 1] >= 0 && sm[(size_t) i - 1] == sm[(size_t) j])
            for (int k = i; k < j; ++k) sm[(size_t) k] = sm[(size_t) i - 1];
        i = j;
    }

    const double hop = t.hopSeconds;
    int p = 0;
    while (p < n)
    {
        if (sm[(size_t) p] < 0) { ++p; continue; }
        const int pitch = sm[(size_t) p];
        const int start = p;
        int q = p + 1;
        double sumDb = toDb(t.rms[(size_t) p]);
        while (q < n && sm[(size_t) q] == pitch)
        {
            if (s.splitRepeated && q - start >= 3)
            {
                float prevMin = std::min(t.rms[(size_t) q - 1], t.rms[(size_t) q - 2]);
                if (t.rms[(size_t) q] > prevMin * 2.0f && t.rms[(size_t) q] > gate * 2.0f) break;
            }
            sumDb += toDb(t.rms[(size_t) q]);
            ++q;
        }

        const int frames = q - start;
        const double dur = frames * hop;
        if (dur >= s.minNoteMs / 1000.0)
        {
            double avgDb = sumDb / frames;
            int vel = (int) std::clamp(45.0 + (avgDb + 40.0) * (75.0 / 37.0), 30.0, 127.0);
            Note nt;
            nt.pitch = pitch;
            nt.start = std::max(0.0, t.frameOffsetSeconds + start * hop - hop / 2);
            nt.length = dur;
            nt.velocity = vel;
            notes.push_back(nt);
        }
        p = q;
    }
    return notes;
}

std::vector<Note> postProcessNotes(const std::vector<Note>& raw, const Settings& s, double bpm, const Key& key)
{
    static const int MajorScale[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int MinorScale[7] = { 0, 2, 3, 5, 7, 8, 10 };

    std::vector<Note> notes = raw;

    if (s.snapToKey && key.valid)
    {
        std::set<int> scale;
        for (int k = 0; k < 7; ++k) scale.insert(((key.minor ? MinorScale[k] : MajorScale[k]) + key.tonic) % 12);
        for (auto& n : notes)
        {
            if (scale.count(n.pitch % 12)) continue;
            for (int d = 1; d <= 2; ++d)
            {
                if (scale.count(((n.pitch - d) % 12 + 12) % 12)) { n.pitch -= d; break; }
                if (scale.count((n.pitch + d) % 12)) { n.pitch += d; break; }
            }
        }
    }

    if (s.transpose != 0)
        for (auto& n : notes) n.pitch = std::clamp(n.pitch + s.transpose, 0, 127);

    // giây -> beat
    const double toBeats = bpm / 60.0;
    for (auto& n : notes)
    {
        n.start *= toBeats;
        n.length *= toBeats;
    }

    if (s.quantize > 0)
    {
        const double grid = 4.0 / s.quantize;
        for (auto& n : notes)
        {
            double st = std::round(n.start / grid) * grid;
            double en = std::round(n.end() / grid) * grid;
            if (en <= st) en = st + grid;
            n.start = st;
            n.length = en - st;
        }
    }

    std::sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    std::vector<Note> result;
    result.reserve(notes.size());
    for (size_t i = 0; i < notes.size(); ++i)
    {
        Note cur = notes[i];
        if (i + 1 < notes.size())
        {
            double gap = notes[i + 1].start - cur.start;
            if (gap <= 1e-9) continue;
            if (cur.length > gap) cur.length = gap;
        }
        result.push_back(cur);
    }
    return result;
}

// ---------------------------------------------------------------------------
//  BPM / Key
// ---------------------------------------------------------------------------
double estimateBpm(const PitchTrack& t)
{
    const int n = (int) t.count();
    const double hop = t.hopSeconds;
    if (n < 300 || hop <= 0) return 120.0;

    std::vector<double> env((size_t) n, 0.0);
    for (int i = 1; i < n; ++i)
    {
        double d = std::log(t.rms[(size_t) i] + 1e-4) - std::log(t.rms[(size_t) i - 1] + 1e-4);
        env[(size_t) i] = std::max(0.0, d);
    }

    const int minLag = (int) std::floor(60.0 / 200.0 / hop);
    const int maxLag = std::min((int) std::ceil(60.0 / 60.0 / hop), n / 2 - 1);
    if (maxLag <= minLag + 2) return 120.0;

    auto ac = [&](int lag)
    {
        if (lag >= n) return 0.0;
        double sum = 0;
        for (int i = 0; i + lag < n; ++i) sum += env[(size_t) i] * env[(size_t) i + (size_t) lag];
        return sum / (n - lag);
    };

    std::vector<double> score((size_t) maxLag + 2, 0.0);
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double bpm = 60.0 / (lag * hop);
        double z = std::log(bpm / 120.0) / std::log(2.0);
        double prior = std::exp(-0.5 * z * z);
        score[(size_t) lag] = (ac(lag) + 0.5 * ac(lag * 2)) * prior;
    }

    int best = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag)
        if (score[(size_t) lag] > score[(size_t) best]) best = lag;

    double refined = best;
    if (best > minLag && best < maxLag)
    {
        double a = score[(size_t) best - 1], b = score[(size_t) best], c = score[(size_t) best + 1];
        double den = a - 2 * b + c;
        if (std::fabs(den) > 1e-12) refined = best + 0.5 * (a - c) / den;
    }
    return std::round(60.0 / (refined * hop) * 10.0) / 10.0;
}

static double pearson(const double* a, const double* b)
{
    double ma = 0, mb = 0;
    for (int i = 0; i < 12; ++i) { ma += a[i]; mb += b[i]; }
    ma /= 12; mb /= 12;
    double num = 0, da = 0, db = 0;
    for (int i = 0; i < 12; ++i)
    {
        num += (a[i] - ma) * (b[i] - mb);
        da += (a[i] - ma) * (a[i] - ma);
        db += (b[i] - mb) * (b[i] - mb);
    }
    return (da <= 0 || db <= 0) ? 0.0 : num / std::sqrt(da * db);
}

Key detectKey(const std::vector<Note>& notes)
{
    static const double Maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double Min[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    double hist[12] = {};
    double total = 0;
    for (auto& n : notes) { hist[n.pitch % 12] += n.length; total += n.length; }
    Key k;
    if (total <= 0) return k;

    double bestR = -1e9;
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        for (int m = 0; m < 2; ++m)
        {
            double rot[12];
            for (int i = 0; i < 12; ++i) rot[i] = hist[(tonic + i) % 12];
            double r = pearson(rot, m ? Min : Maj);
            if (r > bestR) { bestR = r; k.tonic = tonic; k.minor = (m == 1); }
        }
    }
    k.valid = true;
    return k;
}

std::string keyName(const Key& k)
{
    if (!k.valid) return "-";
    return std::string(pitchClassName(k.tonic)) + (k.minor ? "m" : "");
}

FileHints parseFileName(const std::string& name)
{
    FileHints h;

    // BPM: "138", "138bpm"
    try
    {
        std::regex re(R"((?:^|[^\d.])(\d{2,3})(?!\d)\s*(bpm)?)", std::regex::icase);
        double candidate = 0;
        for (auto it = std::sregex_iterator(name.begin(), name.end(), re); it != std::sregex_iterator(); ++it)
        {
            int v = std::stoi((*it)[1].str());
            if (v < 60 || v > 200) continue;
            if ((*it)[2].matched) { h.hasBpm = true; h.bpm = v; candidate = 0; break; }
            if (candidate == 0) candidate = v;
        }
        if (!h.hasBpm && candidate > 0) { h.hasBpm = true; h.bpm = candidate; }

        // Key ở đầu tên: "Am - ...", "F#m_..."
        std::regex rk(R"(^\s*([A-Ga-g])([#b]?)(m|min|maj)?\s*[-_–—])");
        std::smatch m;
        if (std::regex_search(name, m, rk))
        {
            int pc = 0;
            switch (std::toupper((unsigned char) m[1].str()[0]))
            {
                case 'C': pc = 0; break; case 'D': pc = 2; break; case 'E': pc = 4; break;
                case 'F': pc = 5; break; case 'G': pc = 7; break; case 'A': pc = 9; break;
                default: pc = 11; break;
            }
            if (m[2].str() == "#") ++pc; else if (m[2].str() == "b") --pc;
            h.hasKey = true;
            h.tonic = ((pc % 12) + 12) % 12;
            std::string q = m[3].str();
            h.minor = (q == "m" || q == "min");
        }
    }
    catch (...) {}
    return h;
}

// ---------------------------------------------------------------------------
//  Hợp âm + bass (đơn vị: beat)
// ---------------------------------------------------------------------------
static std::string chordName(int root, int third, int fifth)
{
    int i3 = ((third - root) % 12 + 12) % 12;
    int i5 = ((fifth - root) % 12 + 12) % 12;
    std::string suffix = i5 == 6 ? "dim" : (i3 == 3 ? "m" : "");
    return std::string(pitchClassName(root)) + suffix;
}

ChordResult generateChords(const std::vector<Note>& melody, const Key& key, double totalBeats,
                           int style, bool wantChords, bool wantBass)
{
    ChordResult res;
    if (melody.empty() || !key.valid) return res;

    static const int Major[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int Minor[7] = { 0, 2, 3, 5, 7, 8, 10 };
    int scale[7];
    for (int d = 0; d < 7; ++d) scale[d] = ((key.minor ? Minor[d] : Major[d]) + key.tonic) % 12;

    int triads[7][3];
    for (int d = 0; d < 7; ++d) { triads[d][0] = scale[d]; triads[d][1] = scale[(d + 2) % 7]; triads[d][2] = scale[(d + 4) % 7]; }

    const double biasMaj[7] = { 0.15, 0.0, 0.0, 0.12, 0.12, 0.08, 0.0 };
    const double biasMin[7] = { 0.15, 0.0, 0.05, 0.12, 0.10, 0.05, 0.05 };
    const double* bias = key.minor ? biasMin : biasMaj;

    double endBeat = totalBeats;
    for (auto& n : melody) endBeat = std::max(endBeat, n.end());
    const int bars = std::max(1, (int) std::ceil(endBeat / 4.0 - 1e-6));

    int prev = -1;
    for (int b = 0; b < bars; ++b)
    {
        const double t0 = b * 4.0, t1 = t0 + 4.0;
        double w[12] = {};
        double total = 0;
        for (auto& n : melody)
        {
            double ov = std::min(n.end(), t1) - std::max(n.start, t0);
            if (ov <= 0) continue;
            double weight = ov;
            double rel = n.start - t0;
            if (n.start >= t0 && (rel < 0.25 || std::fabs(rel - 2.0) < 0.25)) weight *= 1.5;
            w[n.pitch % 12] += weight;
            total += weight;
        }

        int best = 0;
        if (total <= 0)
        {
            best = prev >= 0 ? prev : 0;
        }
        else
        {
            double bestScore = -1e9;
            for (int d = 0; d < 7; ++d)
            {
                int r = triads[d][0], th = triads[d][1], fi = triads[d][2];
                double inChord = w[r] * 1.15 + w[th] + w[fi];
                double outChord = total - (w[r] + w[th] + w[fi]);
                double score = (inChord - 0.45 * outChord) / total + bias[d];
                if (d == prev) score -= 0.04;
                if (score > bestScore) { bestScore = score; best = d; }
            }
        }
        prev = best;

        const int root = triads[best][0], third = triads[best][1], fifth = triads[best][2];
        res.segs.push_back({ t0, 4.0, chordName(root, third, fifth) });

        if (wantChords)
        {
            int r0 = 48 + root;
            int t3 = r0 + (((third - root) % 12) + 12) % 12;
            int f5 = r0 + (((fifth - root) % 12) + 12) % 12;
            if (style == 1)
            {
                const int seq[8] = { r0, t3, f5, t3 + 12, r0 + 12, f5, t3, f5 };
                for (int i = 0; i < 8; ++i)
                    res.chords.push_back({ t0 + i * 0.5, 0.48, std::min(127, seq[i]), 78 });
            }
            else
            {
                for (int p : { r0, t3, f5 })
                    res.chords.push_back({ t0, 3.92, p, 80 });
            }
        }
        if (wantBass)
        {
            int bp = 36 + root;
            res.bass.push_back({ t0, 1.95, bp, 100 });
            res.bass.push_back({ t0 + 2.0, 1.95, bp, 92 });
        }
    }
    return res;
}
} // namespace hp

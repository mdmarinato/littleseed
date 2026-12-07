#pragma once

namespace seed {

enum KeyMode { Uncertain, KeyMajor, KeyMinor };

struct KeyStatus {
    unsigned listening, note, tonic, mode, confidence;
};

class KeyAnalysis {
public:
    constexpr explicit KeyAnalysis(unsigned rate) : rate_(rate) {}
    void start();
    void freeze();
    void add(float bass, float lead = 0, float pad = 0);
    KeyStatus status() const { return state_; }
    unsigned windows() const { return windows_; }

private:
    static constexpr unsigned firstNote = 31;
    static constexpr unsigned bins = 53;
    static constexpr unsigned window = 2048;
    struct Source {
        float sum = 0, energy = 0, low = 0, low2 = 0;
        float previous[bins]{}, before[bins]{};
    };
    void estimate();
    void resetWindow();

    unsigned rate_;
    unsigned stride_ = 1, decimated_ = 0, frames_ = 0, silentWindows_ = 0, windows_ = 0;
    unsigned candidateTonic_ = 12, candidateMode_ = Uncertain, consistent_ = 0;
    float cosine_ = 1, sine_ = 0;
    float chroma_[12]{};
    float noteHistory_[bins]{};
    float coefficients_[bins]{};
    Source sources_[3]{};
    KeyStatus state_{0, 128, 12, Uncertain, 0};
};

} // namespace seed

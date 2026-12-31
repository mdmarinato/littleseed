#pragma once
#include <stdint.h>
#include <cstring>

namespace seed {

// One cycle is 64 samples at C3. Changing the harmonic weights along the
// recording makes different vowels available without any external audio.
struct Vowel {
    static constexpr unsigned frames = 8192;
    int16_t pcm[frames]{};
    static constexpr float sine(unsigned i) {
        const float x = (int(i & 31) - 16) / 16.0f;
        const float y = (1 - x*x) * (1 - 0.225f*x*x);
        return (i & 32) ? -y : y;
    }
    constexpr Vowel() {
        for (unsigned i = 0; i < frames; ++i) {
            const float a = 0.5f + 0.5f * sine(i / 80);
            const float b = 0.5f + 0.5f * sine(i / 39);
            pcm[i] = int16_t(256 * (31*sine(i) + 38*(a*sine(3*i) + (1-a)*sine(6*i)) +
                            32*(b*sine(8*i) + (1-b)*sine(13*i)) + 18*a*sine(18*i)));
        }
    }
};
inline constexpr Vowel vowel{};

class Sampler {
public:
    static constexpr unsigned size = Vowel::frames;
    void record() { written_ = 0; useTake_ = false; }
    void builtin() { written_ = size; useTake_ = false; }
    bool recording() const { return written_ != size; }
    bool usingTake() const { return useTake_; }
    void capture(float output) {
        if (recording()) {
            pcm_[written_++] = int16_t(output * 32767);
            if (written_ == size) useTake_ = true;
        }
    }
    // Owner-task snapshot/restore for a native-rate take. The caller owns
    // the fixed-size memory and any file I/O. No new data is stored in Sampler.
    static constexpr unsigned wavRate = 22050;
    static constexpr unsigned wavSize = 44 + size * 2;
    bool writeTakeWav(uint8_t* bytes, unsigned length) const {
        if (!useTake_ || !bytes || length != wavSize) return false;
        std::memcpy(bytes, wavHeader, sizeof wavHeader);
        for (unsigned i = 0; i < size; ++i) {
            const auto sample = static_cast<uint16_t>(pcm_[i]);
            bytes[44 + 2 * i] = static_cast<uint8_t>(sample);
            bytes[45 + 2 * i] = static_cast<uint8_t>(sample >> 8);
        }
        return true;
    }
    static bool canonicalTakeWav(const uint8_t* bytes, unsigned length) {
        return bytes && length == wavSize && !std::memcmp(bytes,wavHeader,sizeof wavHeader);
    }
    bool readTakeWav(const uint8_t* bytes, unsigned length) {
        // Accept precisely the canonical WAV format produced by export.
        // Validate completely before changing PCM or capture state.
        if (!canonicalTakeWav(bytes,length)) return false;
        for (unsigned i = 0; i < size; ++i) {
            const unsigned sample = bytes[44 + 2 * i] | (static_cast<unsigned>(bytes[45 + 2 * i]) << 8);
            pcm_[i] = static_cast<int16_t>(sample < 0x8000 ? static_cast<int>(sample) :
                                                          static_cast<int>(sample) - 0x10000);
        }
        written_ = size;
        useTake_ = true;
        return true;
    }
    // Immutable one-operation plan for caller-owned canonical PCM. All-zero
    // crop means original; crop pads, loop tiles, normalize scales peak.
    struct TakePlan {
        enum class Mode : uint16_t { Crop, Loop, Normalize };
        uint16_t start=0,end=0,fade=0;
        Mode mode=Mode::Crop;
        uint16_t percent=0;
        bool normalize() const { return mode==Mode::Normalize; }
        bool loop() const { return mode==Mode::Loop; }
        bool original() const { return mode==Mode::Crop && !start && !end && !fade && !percent; }
        bool valid() const {
            if (normalize()) return !start && !end && !fade && percent>=1 && percent<=100;
            return original() || ((mode==Mode::Crop || loop()) && !percent && start<end && end<=size &&
                                  fade<=(end-start)/2 && (!loop() || fade!=1));
        }
        unsigned period() const { return unsigned(end-start-fade); } // validated loop only
    };
    static int16_t takeWavFrame(const uint8_t* bytes,unsigned i) {
        const unsigned raw=bytes[44+2*i] | (unsigned(bytes[45+2*i])<<8);
        return int16_t(raw<32768 ? int(raw) : int(raw)-65536);
    }
    struct TakePlanContext { uint32_t peak=0,target=0; };
    // Validate source and derive gain from actual PCM, not UI-supplied peak.
    // Silent and >16x gain plans are rejected before any PCM changes.
    static bool prepareTakePlan(const uint8_t* bytes,unsigned length,TakePlan plan,TakePlanContext& context) {
        if (!plan.valid() || !canonicalTakeWav(bytes,length)) return false;
        TakePlanContext prepared{};
        if (plan.normalize()) {
            for (unsigned i=0;i<size;++i) {
                const auto level=magnitude(takeWavFrame(bytes,i));
                if (level>prepared.peak) prepared.peak=level;
            }
            prepared.target=(32767u*plan.percent+50u)/100u;
            if (!prepared.peak || prepared.target>prepared.peak*16u) return false;
        }
        context=prepared;
        return true;
    }
    // Caller validates canonical bytes and plan once. Shared exact integer
    // mapping for preview and owner import; no scratch PCM.
    static int16_t takePlanFrame(const uint8_t* bytes,TakePlan plan,TakePlanContext context,unsigned i) {
        if (plan.normalize()) {
            const int16_t sample=takeWavFrame(bytes,i);
            const uint32_t level=(magnitude(sample)*context.target+context.peak/2u)/context.peak;
            return int16_t(sample<0 ? -int32_t(level) : int32_t(level));
        }
        if (plan.loop()) {
            const unsigned period=plan.period();
            const unsigned index=i%period;
            const int16_t head=takeWavFrame(bytes,plan.start+index);
            if (index>=plan.fade) return head;
            const int32_t denominator=int32_t(plan.fade-1);
            const int32_t tail=takeWavFrame(bytes,plan.start+period+index);
            const int32_t sum=tail*(denominator-int32_t(index))+int32_t(head)*int32_t(index);
            return int16_t(sum<0 ? -((-sum+denominator/2)/denominator)
                                  : (sum+denominator/2)/denominator);
        }
        if (!plan.original() && i>=unsigned(plan.end-plan.start)) return 0;
        const int16_t sample=takeWavFrame(bytes,plan.start+i);
        if (!plan.fade) return sample;
        const unsigned length=plan.end-plan.start;
        const unsigned distance=i<length-1-i ? i : length-1-i;
        if (distance>=plan.fade) return sample;
        if (plan.fade==1) return 0;
        const unsigned last=plan.fade-1;
        const unsigned level=((sample<0 ? unsigned(-int(sample)) : unsigned(sample))*distance+last/2)/last;
        return int16_t(sample<0 ? -int(level) : int(level));
    }
    bool readTakePlanWav(const uint8_t* bytes,unsigned length,TakePlan plan) {
        TakePlanContext context{};
        if (!prepareTakePlan(bytes,length,plan,context)) return false;
        if (plan.original()) return readTakeWav(bytes,length);
        // Compute blended loop period once; subsequent frames repeat PCM
        // already written to this owner-local sampler, no repeated division.
        const unsigned first=plan.loop() ? plan.period() : size;
        for (unsigned i=0;i<first;++i) pcm_[i]=takePlanFrame(bytes,plan,context,i);
        for (unsigned i=first;i<size;++i) pcm_[i]=pcm_[i-first];
        written_=size;
        useTake_=true;
        return true;
    }
    // Owner-task edits of the complete volatile take. No extra PCM or
    // playback-mode state; the caller must stop active/paused voices first.
    bool reverseTake() {
        if (!editableTake()) return false;
        reverseRange(0, size);
        return true;
    }
    // A positive shift moves the onset earlier; a negative shift moves it
    // later. Circular rotation is lossless, including signed PCM extrema.
    bool rotateTake(int shift) {
        if (!editableTake() || shift <= -int(size) || shift >= int(size)) return false;
        const unsigned offset = shift < 0 ? unsigned(int(size) + shift) : unsigned(shift);
        if (!offset) return true;
        reverseRange(0, offset);
        reverseRange(offset, size);
        reverseRange(0, size);
        return true;
    }
    // Fixed-length onset alignment: move only exact leading zero samples to
    // the tail. Do not discard quiet nonzero material or all-silent takes.
    bool trimTake() {
        if (!editableTake()) return false;
        unsigned first = 0;
        while (first < size && pcm_[first] == 0) ++first;
        return first < size && rotateTake(int(first));
    }
    // Explicit peak normalization with rounded integer arithmetic. A 16x
    // per-call boost cap prevents unbounded amplification of near-zero noise.
    // Unlike rotation, gain quantization is not reversible; save the original.
    bool normalizeTake(unsigned percent = 80) {
        if (!editableTake() || !percent || percent > 100) return false;
        uint32_t peak = 0;
        for (auto sample : pcm_) {
            const auto level = magnitude(sample);
            if (level > peak) peak = level;
        }
        const uint32_t target = (32767u * percent + 50u) / 100u;
        if (!peak || target > peak * 16u) return false; // reject before touching PCM
        if (target == peak) return true;
        for (auto& sample : pcm_) {
            // Max product 32768 * 32767 + 16384 < 2^31. Scaling
            // by the measured peak bounds the new magnitude to target.
            const uint32_t level = (magnitude(sample) * target + peak / 2u) / peak;
            sample = int16_t(sample < 0 ? -int32_t(level) : int32_t(level));
        }
        return true;
    }
    // Independent edge fades. Length zero leaves an edge untouched; length
    // one zeros exactly the endpoint. Reject overlap before touching PCM.
    // Each longer ramp is linear from zero to exact unity, using rounded
    // integer attenuation, so signed extrema never overflow or amplify.
    bool fadeTake(unsigned inFrames, unsigned outFrames) {
        if (!editableTake() || inFrames > size || outFrames > size - inFrames) return false;
        fadeEdge(inFrames, false, size);
        fadeEdge(outFrames, true, size);
        return true;
    }

    // Keep exactly [start,end), move it to frame zero and zero-pad the
    // fixed-length take. Optional symmetric ramps apply at the retained
    // segment's actual edges, not at the end of the padding.
    bool cropTake(unsigned start, unsigned end, unsigned fadeFrames = 0) {
        if (!editableTake() || start >= end || end > size) return false;
        const unsigned length = end - start;
        if (fadeFrames > length / 2) return false; // no overlapping ramps
        if (start) std::memmove(pcm_, pcm_ + start, length * sizeof pcm_[0]);
        for (unsigned i = length; i < size; ++i) pcm_[i] = 0;
        fadeEdge(fadeFrames, false, length);
        fadeEdge(fadeFrames, true, length);
        return true;
    }

    // Bake a selected loop into the existing fixed take, with optional
    // linear overlap-add at each seam. No new playback flag or PCM buffer.
    // For a crossfade of N frames, period = length-N. The first N frames
    // blend the tail into the head; the seam enters/exits at adjacent source
    // frames, not a zero fade. Zero fade tiles the exact original range.
    bool loopTake(unsigned start, unsigned end, unsigned crossfade = 0) {
        if (!editableTake() || start >= end || end > size) return false;
        const unsigned length = end-start;
        if (crossfade == 1 || crossfade > length/2) return false;
        const unsigned period = length-crossfade;
        if (start) std::memmove(pcm_, pcm_+start, length*sizeof pcm_[0]);
        if (crossfade) {
            const int32_t denominator = int32_t(crossfade-1);
            for (unsigned i = 0; i < crossfade; ++i) {
                const int32_t head = int32_t(i), tail = denominator-head;
                // Convex combination of signed PCM values; round symmetrically
                // without overflow, attenuation beyond endpoints or gain.
                const int32_t sum = int32_t(pcm_[period+i])*tail + int32_t(pcm_[i])*head;
                pcm_[i] = int16_t(sum < 0 ? -((-sum + denominator/2)/denominator)
                                          : (sum + denominator/2)/denominator);
            }
        }
        for (unsigned i = period; i < size; ++i) pcm_[i] = pcm_[i-period];
        return true;
    }

    struct TakeStats {
        uint64_t sumSquares = 0;
        int32_t sum = 0;
        unsigned peak = 0, nonzero = 0, fullScale = 0;
        unsigned leadingZeros = size, trailingZeros = size;
        int16_t first = 0, last = 0;
    };
    // Read-only owner snapshot. Exact integer accumulators; no floating point
    // or display/file work here. False leaves the caller's stats unchanged.
    bool inspectTake(TakeStats& stats) const {
        if (!editableTake()) return false;
        TakeStats result;
        result.first = pcm_[0];
        result.last = pcm_[size - 1];
        for (unsigned i = 0; i < size; ++i) {
            const auto sample = pcm_[i];
            const auto level = magnitude(sample);
            result.sum += sample; // max |sum| = 8192 * 32768 < 2^31
            result.sumSquares += uint64_t(level) * level;
            if (level > result.peak) result.peak = level;
            result.fullScale += level >= 32767;
            if (level) {
                if (!result.nonzero) result.leadingZeros = i;
                ++result.nonzero;
                result.trailingZeros = size - 1 - i;
            }
        }
        stats = result;
        return true;
    }

    // Fixed visual envelope shared by caller-WAV preview and live owner
    // inspection. Each source frame contributes once; no PCM copy.
    struct TakeEnvelope {
        static constexpr unsigned bins=16;
        struct Bin { int16_t minimum=0,maximum=0; };
        uint16_t peak=0,nonzero=0;
        Bin waveform[bins]{};
        void observe(unsigned i,int16_t sample) {
            constexpr unsigned width=size/bins;
            static_assert(width*bins==size,"Exact complete bins");
            const unsigned level=sample<0 ? unsigned(-int(sample)) : unsigned(sample);
            if (level>peak) peak=uint16_t(level);
            nonzero+=sample!=0;
            auto& bin=waveform[i/width];
            if (i%width==0) bin.minimum=bin.maximum=sample;
            else {
                if (sample<bin.minimum) bin.minimum=sample;
                if (sample>bin.maximum) bin.maximum=sample;
            }
        }
        bool valid() const {
            if (peak>32768 || nonzero>size || bool(peak)!=bool(nonzero)) return false;
            unsigned max=0;
            for (const auto& bin:waveform) {
                if (bin.minimum>bin.maximum) return false;
                const unsigned a=bin.minimum<0 ? unsigned(-int(bin.minimum)) : unsigned(bin.minimum);
                const unsigned b=bin.maximum<0 ? unsigned(-int(bin.maximum)) : unsigned(bin.maximum);
                if (a>max) max=a;
                if (b>max) max=b;
            }
            return max==peak;
        }
    };
    static_assert(sizeof(TakeEnvelope)<=72,"Envelope metadata only");
    bool inspectEnvelope(TakeEnvelope& output) const {
        if (!editableTake()) return false;
        TakeEnvelope result{};
        for (unsigned i=0;i<size;++i) result.observe(i,pcm_[i]);
        output=result;
        return true;
    }

    // Caller-owned waveform snapshot, bounded to 32 half-open bins. A
    // short zoom uses one bin per sample; longer zooms divide the interval
    // proportionally without gaps, overlap or dropped remainder frames.
    struct Waveform {
        static constexpr unsigned capacity = 32;
        struct Bin { int16_t minimum = 0, maximum = 0; };
        unsigned start = 0, end = 0, count = 0;
        Bin bins[capacity]{};
        unsigned boundary(unsigned i) const { return count && i <= count ? start + (end - start) * i / count : end; }
    };
    static_assert(sizeof(Waveform) <= 160, "Waveform snapshot must not own PCM storage");
    template<typename Read>
    static bool summarizeWaveform(Waveform& waveform,unsigned start,unsigned end,Read&& read) {
        if (start>=end || end>size) return false;
        Waveform result;
        result.start = start;
        result.end = end;
        result.count = end - start < Waveform::capacity ? end - start : Waveform::capacity;
        for (unsigned bin = 0; bin < result.count; ++bin) {
            const unsigned first = result.boundary(bin), limit = result.boundary(bin + 1);
            auto& range = result.bins[bin];
            range.minimum = range.maximum = read(first);
            for (unsigned i = first + 1; i < limit; ++i) {
                const auto sample = read(i);
                if (sample < range.minimum) range.minimum = sample;
                if (sample > range.maximum) range.maximum = sample;
            }
        }
        waveform = result;
        return true;
    }

    bool inspectWaveform(Waveform& waveform,unsigned start=0,unsigned end=size) const {
        return editableTake() && summarizeWaveform(waveform,start,end,[&](unsigned i){return pcm_[i];});
    }
    static bool inspectWavWaveform(const uint8_t* bytes,unsigned length,Waveform& waveform,unsigned start,unsigned end) {
        return canonicalTakeWav(bytes,length) && summarizeWaveform(waveform,start,end,
            [&](unsigned i){return takeWavFrame(bytes,i);});
    }

    // Read-only bounded suggestions for a half-open cut. A boundary is
    // between adjacent samples; select the smallest retained endpoint
    // magnitude among genuine sign changes/zeros, then nearest distance,
    // then smaller frame. Never move across the requested midpoint; if
    // no qualifying crossing exists the requested point remains unchanged.
    struct CutPoint {
        unsigned requested = 0, frame = 0;
        int16_t before = 0, after = 0;
        bool crossing = false;
    };
    struct CutPoints {
        static constexpr unsigned maxRadius = 512;
        CutPoint start, end;
        unsigned radius = 0;
    };
    static_assert(sizeof(CutPoints) <= 40, "Cut suggestions must not own PCM storage");
    template<typename Read>
    static bool suggestCutPoints(CutPoints& points,unsigned start,unsigned end,unsigned radius,Read&& read) {
        if (start>=end || end>size || radius>CutPoints::maxRadius) return false;
        const unsigned middle=start+(end-start-1)/2;
        CutPoints result{};
        result.radius=radius;
        result.start=suggestCut(start,radius,0,middle,true,read);
        result.end=suggestCut(end,radius,middle+1,size,false,read);
        points=result;
        return true;
    }
    bool inspectCutPoints(CutPoints& points, unsigned start, unsigned end, unsigned radius = 64) const {
        return editableTake() && suggestCutPoints(points,start,end,radius,[&](unsigned i){return pcm_[i];});
    }
    static bool inspectWavCutPoints(const uint8_t* bytes,unsigned length,CutPoints& points,
                                   unsigned start,unsigned end,unsigned radius=64) {
        return canonicalTakeWav(bytes,length) && suggestCutPoints(points,start,end,radius,
            [&](unsigned i){return takeWavFrame(bytes,i);});
    }

    // The first head fades out while the second fades in. Restart a head
    // only at zero weight. Slice mode instead reads once to a faded end.
    float play(bool grains, unsigned position, float& cursor, float increment, unsigned rate) const {
        const int16_t* data = useTake_ ? pcm_ : vowel.pcm;
        const float speed = increment * (useTake_ ? rate / 130.81278f : 64.0f);
        auto read = [&](float index) {
            const unsigned i = unsigned(index);
            return (data[i] + (data[i + 1] - data[i]) * (index - i)) / 32768.0f;
        };
        if (!grains) {
            const float start = (size - 1024) * position / 100;
            const float index = start + cursor;
            if (index >= size - 1) return 0;
            cursor += speed;
            const float left = size - 1 - index;
            return read(index) * (left < 64 ? left / 64 : 1.0f);
        }
        constexpr unsigned window = 1024, half = window / 2;
        const float start = (size - window - 129) * position / 100;
        // Oscillator locks can switch from a one-shot mid-note.
        if (cursor >= window) cursor -= unsigned(cursor / window) * window;
        const float other = cursor < half ? cursor + half : cursor - half;
        const float weight = cursor < half ? cursor / half : 2 - cursor / half;
        const float sample = read(start + cursor) * weight + read(start + 128 + other) * (1 - weight);
        cursor += speed;
        return sample;
    }
private:
    bool editableTake() const { return useTake_ && !recording(); }
    static uint32_t magnitude(int16_t sample) {
        return sample < 0 ? uint32_t(-int32_t(sample)) : uint32_t(sample);
    }
    template<typename Read>
    static CutPoint suggestCut(unsigned requested,unsigned radius,unsigned minimum,unsigned maximum,bool start,Read&& read) {
        const unsigned low = requested > radius ? requested-radius : 0;
        const unsigned from = low > minimum ? low : minimum;
        const unsigned high = requested+radius;
        const unsigned to = high < maximum ? high : maximum;
        const auto describe = [&](unsigned frame) {
            CutPoint point;
            point.requested = requested;
            point.frame = frame;
            point.before = frame ? read(frame-1) : 0;
            point.after = frame < size ? read(frame) : 0;
            // Outside-buffer silence is for display only: an outer edge
            // is a crossing only when its real endpoint is exactly zero.
            point.crossing = frame == 0 ? point.after == 0 :
                             frame == size ? point.before == 0 :
                             !point.before || !point.after || ((point.before < 0) != (point.after < 0));
            return point;
        };
        CutPoint best = describe(requested);
        unsigned bestLevel = UINT32_MAX, bestDistance = UINT32_MAX;
        for (unsigned frame = from; frame <= to; ++frame) {
            const CutPoint candidate = describe(frame);
            if (!candidate.crossing) continue;
            const unsigned level = magnitude(start ? candidate.after : candidate.before);
            const unsigned distance = frame > requested ? frame-requested : requested-frame;
            if (level < bestLevel || (level == bestLevel && distance < bestDistance)) {
                best = candidate;
                bestLevel = level;
                bestDistance = distance;
            }
        }
        return best;
    }
    void fadeEdge(unsigned frames, bool tail, unsigned length) {
        if (!frames) return;
        if (frames == 1) {
            pcm_[tail ? length - 1 : 0] = 0;
            return;
        }
        const uint32_t last = frames - 1;
        // Keep the unity endpoint byte-exact, including -32768.
        for (uint32_t i = 0; i < last; ++i) {
            auto& sample = pcm_[tail ? length - 1 - i : i];
            const uint32_t level = (magnitude(sample) * i + last / 2u) / last;
            sample = int16_t(sample < 0 ? -int32_t(level) : int32_t(level));
        }
    }
    void reverseRange(unsigned first, unsigned end) {
        while (end > first + 1) {
            --end;
            const auto sample = pcm_[first];
            pcm_[first++] = pcm_[end];
            pcm_[end] = sample;
        }
    }
    static constexpr unsigned pcmBytes = size * 2;
    static constexpr unsigned riffBytes = 36 + pcmBytes;
    static constexpr unsigned byteRate = wavRate * 2;
    static_assert(pcmBytes < 65536 && riffBytes < 65536 && byteRate < 65536);
    inline static constexpr uint8_t wavHeader[] = {
        'R', 'I', 'F', 'F', uint8_t(riffBytes), uint8_t(riffBytes >> 8), 0, 0,
        'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
        uint8_t(wavRate), uint8_t(wavRate >> 8), 0, 0,
        uint8_t(byteRate), uint8_t(byteRate >> 8), 0, 0, 2, 0, 16, 0,
        'd', 'a', 't', 'a', uint8_t(pcmBytes), uint8_t(pcmBytes >> 8), 0, 0,
    };
    static_assert(sizeof wavHeader + pcmBytes == wavSize);
    int16_t pcm_[size]{};
    unsigned written_ = size;
    bool useTake_ = false;
};

} // namespace seed

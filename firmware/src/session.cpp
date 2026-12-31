#include "session.h"
#include "numbered_patterns.h"

namespace seed {

struct Session::Cursor {
    const uint8_t* bytes;
    unsigned size;
    uint8_t* output;
    bool writing, apply;
    unsigned pos = 0;
    bool ok = true;
    unsigned version = 2;
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    Info* info=nullptr;
#endif

    Cursor(Session& slot, bool write, bool commit, unsigned start = 0)
        : bytes(slot.bytes), size(slot.size), output(slot.bytes), writing(write), apply(commit), pos(start) {}
    Cursor(const uint8_t* data, unsigned length, bool commit)
        : bytes(data), size(length), output(nullptr), writing(false), apply(commit) {}

    unsigned number(unsigned value, unsigned high, unsigned low = 0) {
        if (!writing) value = 0;
        for (unsigned shift = 0; shift < 32 && (high >> shift); shift += 8) {
            if (pos >= (writing ? capacity : size)) { ok = false; return low; }
            if (writing) output[pos] = static_cast<uint8_t>(value >> shift);
            else value |= static_cast<unsigned>(bytes[pos]) << shift;
            ++pos;
        }
        if (value < low || value > high) { ok = false; return low; }
        return value;
    }
    template<typename T>
    unsigned field(T& value, unsigned high = 100, unsigned low = 0) {
        const unsigned n = number(static_cast<unsigned>(value), high, low);
        if (apply) value = static_cast<T>(n);
        return n;
    }
    void percent(float& value) {
        const auto n = number(static_cast<unsigned>(value * 100 + 0.5f), 100);
        if (apply) value = n * 0.01f;
    }
};

static unsigned checksum(const uint8_t* bytes, unsigned length) {
    unsigned hash = 2166136261u;
    for (unsigned i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

void Session::bindings(Cursor& c, Hotkeys* keys) {
    const auto magic = c.number(0x0244534c, 0xffffffffu);
    c.version = magic >> 24;
    if (magic != 0x0144534c && magic != 0x0244534c) c.ok = false;
    for (unsigned i = 0; i < 12; ++i) {
        auto* pad = keys ? &keys->pads_[i] : nullptr;
        const unsigned chord = c.number(pad ? pad->chord : 0, 0x1fffff);
        unsigned length = 0;
        if (c.writing && chord) while (pad->command[length]) ++length;
        length = c.number(length, lineCapacity - 1);
        if ((!length) != (!chord)) c.ok = false;
        for (unsigned j = 0; j < length; ++j) {
            const auto ch = c.number(pad ? static_cast<unsigned char>(pad->command[j]) : 0, 126, 32);
            if (pad && c.apply) pad->command[j] = static_cast<char>(ch);
        }
        if (pad && c.apply) { pad->command[length] = 0; pad->chord = chord; }
    }
}

void Session::packKeys(Hotkeys& keys) {
    Cursor c{*this, true, false};
    bindings(c, &keys);
    size = c.ok ? c.pos : 0;
}

bool Session::restoreKeys(Hotkeys& keys) {
    if (size > capacity) return false;
    Cursor check{*this, false, false};
    bindings(check, nullptr);
    if (!check.ok) return false;
    Cursor apply{*this, false, true};
    bindings(apply, &keys);
    return true;
}

void Session::settings(Cursor& c, Terminal& t) {
    constexpr unsigned patterns = sizeof numberedPatterns / sizeof *numberedPatterns;
    const auto last = Terminal::FirstNumbered + patterns - 1;
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    const auto bpm=c.field(t.bpm_,240,40);
    if(c.info) c.info->bpm=uint8_t(bpm);
#else
    c.field(t.bpm_, 240, 40);
#endif
    c.field(t.softClip_, 1);
    c.percent(t.masterLevel_);
    c.percent(t.sendLevel_);
    c.percent(t.delayFeedback_);
    c.field(t.delayMilliseconds_, 150, 1);
    c.field(t.kit_, Terminal::Acid303);
    c.field(t.sessionPattern_, last, Terminal::FirstNumbered);
    c.field(t.tonic_, 11);
    c.field(t.scale_, 2);
    const int shift = static_cast<int>(c.number(t.transpose_ + 24, 48)) - 24;
    if (c.apply) t.transpose_ = shift;
    const auto chords = c.field(t.progression_.count, 8);
    for (unsigned i = 0; i < chords; ++i) c.field(t.progression_.chords[i], 24, 1);
    auto recipe = [&](Terminal::GrooveSettings& g) {
        c.field(g.family, Terminal::Subculture);
        c.field(g.variation, Terminal::Broken);
        c.field(g.seed, 999999999);
    };
    for (auto& g : t.grooves_) {
        if (c.field(g.defined, 1)) {
            recipe(g.settings);
            if (c.apply) g = Terminal::makeGroove(g.settings);
        }
    }
    for (auto& channel : t.channels_) { c.percent(channel.level); c.percent(channel.send); }
    unsigned used = 0;
    for (unsigned i = 0; i < Terminal::slotCount; ++i) {
        auto& fx = t.effects_[i];
        c.field(fx.mode, Terminal::Highpass);
        c.field(fx.target);
        if (c.apply) fx.cutoff = fx.from = static_cast<float>(fx.target);
        c.percent(fx.drive);
        c.percent(fx.tremolo);
        auto& sc = t.sidechains_[i];
        if (c.field(sc.targets, (1u << Terminal::slotCount) - 1)) {
            c.percent(sc.monitor);
            c.percent(sc.amount);
            auto time = [&](float& factor) {
                unsigned ms = factor > 0 ? static_cast<unsigned>((1000 / factor - 1000) / t.rate_ + 0.5f) : 1;
                c.field(ms, 2000, 1);
                if (c.apply) factor = 1000.0f / (1000 + t.rate_ * ms);
            };
            time(sc.attack);
            time(sc.release);
        }
        auto& track = t.tracks_[i];
        if (!c.field(track.enabled, 1)) continue;
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
        if(c.info) ++c.info->tracks;
#endif
        const unsigned channel = c.field(track.channel, mixerChannels, 1);
        if (used & (1u << channel)) c.ok = false;
        used |= 1u << channel;
        c.field(track.role, Terminal::LayerCount - 1);
        c.field(track.id, 8);
        c.field(track.transport, Terminal::Parked);
        c.field(track.followsKit, 1);
        c.field(track.pattern, last);
        c.field(track.sound, c.version == 1 ? Terminal::Pulse : Terminal::Drum909);
        c.field(track.grooveId, grooveCount);
        recipe(track.groove);
        const unsigned cycle = c.field(track.cycle, 64, 1);
        const uint64_t lo = c.number(static_cast<unsigned>(track.steps), 0xffffffffu);
        const uint64_t hi = c.number(track.steps >> 32, 0xffffffffu);
        const uint64_t mask = lo | (hi << 32);
        if (cycle < 64 && (mask >> cycle)) c.ok = false;
        if (c.apply) track.steps = mask;
        const int note = static_cast<int>(c.number(track.note + 1, 128)) - 1;
        if (c.apply) track.note = note;
        const auto count = c.field(track.notes.count, 64);
        for (unsigned j = 0; j < count; ++j) c.field(track.notes.values[j], 127);
        auto& s = track.synth;
        c.field(s.tune); c.field(s.attack); c.field(s.decay); c.field(s.tone);
        c.field(s.resonance); c.field(s.accent); c.field(s.slide); c.field(s.solo, 1);
        auto& cue = t.performance_[i];
        c.percent(cue.target);
        c.percent(cue.saved);
        c.field(cue.canReturn, 1);
        if (c.apply) cue.gain = cue.target;
    }
    auto scene = [&](DroneSettings& s) {
        c.field(s.seed, 999999999);
        c.field(s.root, 220);
        c.field(s.midiRoot, 128);
        c.field(s.voices, 6, 1);
        c.field(s.air); c.field(s.drift); c.field(s.time); c.field(s.bloom);
        c.field(s.space); c.field(s.sub); c.field(s.volume);
        c.field(s.journey, 60, 1); c.field(s.evolve, 600);
        c.field(s.mood, Nature); c.field(s.scale, MoodScale); c.field(s.tuning, Drift);
        c.field(s.safe, 1);
    };
    c.field(t.numberedDrone_, 1);
    c.field(t.extraDroneConfigured_, 1);
    for (unsigned i = 0; i < 2; ++i) {
        auto& drone = i ? t.extraDrone_ : t.drone_;
        auto& parked = i ? t.extraDroneParked_ : t.droneParked_;
        auto& stored = i ? t.extraDroneSettings_ : t.parkedDrone_;
        auto& transport = i ? t.extraDroneTransport_ : t.droneTransport_;
        c.field(transport, Terminal::Parked);
        c.field(i ? t.extraDroneMuted_ : t.droneMuted_, 1);
        c.percent(i ? t.extraDroneLevel_ : t.numberedDroneLevel_);
        const bool present = c.number(drone.active() || parked || transport == Terminal::Parked, 1);
        if (present) {
            auto value = drone.active() ? drone.sceneSettings() : stored;
            scene(value);
            if (c.apply) { stored = value; parked = transport != Terminal::Parked; }
        }
        const auto slots = c.field(t.savedDroneSlots_[i], 1023);
        for (unsigned j = 0; j < 10; ++j)
            if (slots & (1u << j)) scene(t.droneSlots_[i][j]);
    }
    if (c.version == 1) return;
    auto& data = t.studio_;
    for (unsigned i = 0; i < BusCount; ++i) c.field(data.bus[i], busMax(i));
    for (auto& lane : data.lanes) {
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
        for(unsigned p=0;p<Tune;++p) {
            const auto value=c.field(lane.patch[p],paramMax(p));
            if(c.info && p==Osc && value>=6) c.info->sampleReference=true;
        }
#else
        for (unsigned p = 0; p < Tune; ++p) c.field(lane.patch[p], paramMax(p));
#endif
        // A bitmap keeps unedited patterns small enough for the board's NVS.
        for (unsigned base = 0; base < 64; base += 8) {
            unsigned mask = 0;
            for (unsigned i = 0; i < 8; ++i)
                if (lane.steps[base + i].edited()) mask |= 1u << i;
            mask = c.number(mask, 255);
            for (unsigned i = 0; i < 8; ++i) {
                if (!(mask & (1u << i))) continue;
                auto& hit = lane.steps[base + i];
                c.field(hit.note, 128);
                c.field(hit.velocity);
                c.field(hit.gate);
                c.field(hit.chance);
                c.field(hit.shift, 99, 1);
            }
        }
    }
    const unsigned count = c.field(data.count, StudioData::capacity);
    for (unsigned i = 0; i < count; ++i) {
        auto& lock = data.locks[i];
        c.field(lock.channel, mixerChannels, 1);
        c.field(lock.step, 63);
        const unsigned p = c.field(lock.param, ParamCount - 1);
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
        const auto value=c.field(lock.value,paramMax(p));
        if(c.info && p==Osc && value>=6) c.info->sampleReference=true;
#else
        c.field(lock.value, paramMax(p));
#endif
    }
}

bool Session::save(Terminal& t) {
    if (!size || size > capacity || t.queued_ || t.droneWaiting()) return false;
    Cursor c{*this, true, false, size};
    settings(c, t);
    c.number(checksum(bytes, c.pos), 0xffffffffu);
    size = c.ok ? c.pos : 0;
    return c.ok;
}

bool Session::load(Terminal& t) {
    return loadBytes(t, bytes, size);
}

bool Session::loadBytes(Terminal& t, const uint8_t* bytes, unsigned size) {
    if (!validate(t, bytes, size)) return false;
    applyValidated(t, bytes, size);
    return true;
}

bool Session::validate(Terminal& t, const uint8_t* bytes, unsigned size
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
                       ,Info* info
#endif
) {
    if (!bytes || size < 8 || size > capacity) return false;
    Cursor check{bytes, size, false};
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    check.info=info;
#endif
    bindings(check, nullptr);
    settings(check, t);
#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
    const auto sum=checksum(bytes,size-4);
    if(check.number(0,0xffffffffu)!=sum || !check.ok || check.pos!=size) return false;
    if(info) {
        info->version=uint8_t(check.version);info->bytes=uint16_t(size);
        uint32_t digest=sum;
        for(unsigned i=size-4;i<size;++i) digest=(digest^bytes[i])*16777619u;
        info->sourceHash=digest;
    }
#else
    if (check.number(0, 0xffffffffu) != checksum(bytes, size - 4) || !check.ok || check.pos != size) return false;
#endif

    return true;
}

#if defined(SEED_SESSION_INSPECT_PROBE) || !defined(ARDUINO) && !defined(__wasm__)
Session::InfoResult Session::inspectStopped(Terminal& t,const uint8_t* bytes,unsigned size,Info& output) {
    const auto status=t.status();
    if(status.running || status.paused || !status.stopped) return InfoResult::RequireStop;
    Info candidate{};
    if(!validate(t,bytes,size,&candidate)) return InfoResult::Invalid;
    output=candidate;
    return InfoResult::Ok;
}
#endif

// Only an immutable, validated factory scene can defer this pass.
void Session::applyValidated(Terminal& t, const uint8_t* bytes, unsigned size) {
    t.resetSession();
    Cursor apply{bytes, size, true};
    bindings(apply, nullptr);
    settings(apply, t);
    t.refreshRouting();
}

} // namespace seed

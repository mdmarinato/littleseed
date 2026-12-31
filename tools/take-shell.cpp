#include "../firmware/src/take_slots.h"
#include "../firmware/src/native_fifo.h"
#include "../firmware/src/library.h"
#include "../firmware/src/audio_stats.h"
#include "take-transfer.h"
#include "take-inspect.h"
#include "set-rehearsal.h"
#include "mix-file.h"
#include "set-midi.h"
#include "set-cues.h"
#include "set-recipe.h"
#include "take-audition.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

namespace {
using Slots = seed::TakeSlots;
using Code = Slots::Code;
namespace fs = std::filesystem;

class FileBank final : public seed::TakeSlotBank {
public:
    explicit FileBank(fs::path root) : root_(std::move(root)) {}
    seed::TakeStorage::Result read(unsigned slot, Slots::Buffer& bytes) override {
        using R = seed::TakeStorage::Result;
        const auto* name = seed::TakeSlotCommand::filename(slot);
        if (!name) return R::Invalid;
        if (!take_store::directory(root_)) return R::Unavailable;
        const auto path = root_ / name;
        if (take_store::pathAbsent(path)) return R::Missing;
        if (!take_store::regular(path)) return R::Invalid; // never follow a slot symlink
        const auto filename = path.string();
        take_transfer::FileStorage store(filename.c_str());
        return store.read(bytes);
    }
    seed::TakeStorage::Result write(unsigned slot, const Slots::Buffer& bytes) override {
        using R = seed::TakeStorage::Result;
        const auto* name = seed::TakeSlotCommand::filename(slot);
        if (!name) return R::Invalid;
        if (!take_store::directory(root_)) return R::Unavailable;
        const auto filename = (root_ / name).string();
        take_transfer::FileStorage store(filename.c_str());
        return store.write(bytes);
    }
private:
    fs::path root_;
};

// Deterministic, fixed-depth host rehearsal FIFO. Host commands tick/drain
// explicitly schedule owner events; the same FIFO holds console transport
// commands and take tickets. UI polling always happens after owner service.
using Event = seed::NativeEvent;

// Explicit volatile host-only storage. Never touches files or target SD;
// slot ownership, no-overwrite and caller buffer match the file bank.
class RamBank final : public seed::TakeSlotBank {
public:
    seed::TakeStorage::Result read(unsigned slot, Slots::Buffer& bytes) override {
        using R = seed::TakeStorage::Result;
        if (!seed::TakeSlotCommand::filename(slot)) return R::Invalid;
        if (!present_[slot-1]) return R::Missing;
        bytes = slots_[slot-1];
        return R::Ok;
    }
    seed::TakeStorage::Result write(unsigned slot, const Slots::Buffer& bytes) override {
        using R = seed::TakeStorage::Result;
        if (!seed::TakeSlotCommand::filename(slot)) return R::Invalid;
        if (present_[slot-1]) return R::Conflict;
        slots_[slot-1] = bytes;
        present_[slot-1] = true;
        return R::Ok;
    }
private:
    std::array<Slots::Buffer, seed::TakeSlotCommand::count> slots_{};
    bool present_[seed::TakeSlotCommand::count]{};
};

class Harness {
public:
    explicit Harness(std::unique_ptr<seed::TakeSlotBank> bank, bool ram)
        : bank_(std::move(bank)), bytes_(std::make_unique<Slots::Buffer>()), slots_(*bytes_, *bank_), ram_(ram) {}

    void submit(const char* line) {
        if (!std::strcmp(line, "tick")) { tick(); return; }
        if (!std::strcmp(line, "drain")) { while (!fifo_.empty()) tick(); return; }
        if (!std::strcmp(line, "poll")) { poll(true); return; }
        if(slotInfoUi_.active()) {
            if(!std::strcmp(line,"slot cancel") || seed::SessionInfoStopIntent::plainStop(line)) {
                slotInfoUi_.dismiss();
                if(seed::SessionInfoStopIntent::plainStop(line)) slotInfoStop_=true;
                std::puts("slot-info: closing");
            } else {
                std::puts("slot-info: drain reservation first");
                inputError_=true;
            }
            return;
        }
        if(!std::strcmp(line,"slot cancel")) {
            std::puts("slot-info: no inspection");
            return;
        }
        if (!std::strcmp(line, "inspect")) { inspect(); return; }
        if (!std::strcmp(line, "waveform")) { waveform(0, seed::Sampler::size); return; }
        if (!std::strncmp(line, "waveform ", 9)) {
            unsigned start, end;
            if (take_inspect::range(line+9, start, end)) waveform(start, end);
            else { std::puts("waveform: choose 0 <= START < END <= 8192"); inputError_ = true; }
            return;
        }
        if (!std::strncmp(line, "cutpoints", 9) && (!line[9] || line[9] == ' ' || line[9] == '\t')) {
            unsigned start, end, radius = 64;
            if (take_inspect::cutRange(line+9, start, end, radius)) cutpoints(start, end, radius);
            else { std::puts("cutpoints: choose START END [RADIUS 0-512]"); inputError_ = true; }
            return;
        }
        if (!std::strncmp(line, "render ", 7)) { render(line + 7, false); return; }
        if (!std::strncmp(line, "measure ", 8)) { render(line + 8, true); return; }
        if (requestMixFile(line)) return;
        if (requestSet(line)) return;
        if (requestSessionInfo(line)) return;
        if (ram_ && requestSession(line)) return;
        const auto reply = slots_.submit(line, [&](Slots::Ticket ticket) noexcept {
            return push(Event::take(ticket.epoch));
        });
        if (reply.handled()) {
            print(reply);
            if (reply.code == Code::Usage) inputError_ = true;
            return;
        }
        Event event{};
        if (!Event::console(event, line)) {
            std::puts("console: line-too-long");
            inputError_ = true;
            return;
        }
        if (!push(event)) {
            std::puts("console: queue-full");
            inputError_ = true;
        } else std::puts("console: queued");
    }

    int finish() {
        if (!fifo_.empty() || slots_.active() || sessionPending_) {
            std::fputs("Pending FIFO or take operation; no implicit drain or save.\n", stderr);
            return 1;
        }
        const auto& status = slots_.status();
        return inputError_ || (status.phase == seed::TakeController::Phase::Finished &&
                status.outcome != seed::TakeController::Outcome::Success &&
                status.outcome != seed::TakeController::Outcome::Cancelled) ? 1 : 0;
    }

private:
    bool push(const Event& event) noexcept { return fifo_.push(event); }
    bool requestMixFile(const char* line) {
        const bool importing=!std::strcmp(line,"mix import") || !std::strncmp(line,"mix import ",11);
        const bool exporting=!std::strcmp(line,"mix export") || !std::strncmp(line,"mix export ",11);
        if(!importing && !exporting) return false;
        if(!ram_) {std::puts("mix-file: available only in --ram");inputError_=true;return true;}
        if(std::strlen(line)<14 || line[11]<'1' || line[11]>'4' || line[12]!=' ') {
            std::puts("mix-file: use mix import/export 1-4 PATH.lsm");inputError_=true;return true;
        }
        if(!fifo_.empty() || slots_.active() || sessionPending_) {
            std::puts("mix-file: drain FIFO and finish take/session operation first");inputError_=true;return true;
        }
        const auto status=engine_.status();
        if(status.running || status.paused || !status.stopped) {
            std::puts("mix-file: stop first");inputError_=true;return true;
        }
        const fs::path path(line+13);
        if(path.extension()!=".lsm") {
            std::puts("mix-file: choose an explicit .lsm file");inputError_=true;return true;
        }
        const unsigned index=unsigned(line[11]-'1');
        auto& slot=mixSlots_[index];
        seed::Session::Info info{};
        if(importing) {
            if(slot.size) {std::puts("mix-file: RAM slot occupied; choose empty slot");inputError_=true;return true;}
            if(!mix_file::readRecord(path,slot,info)) {
                std::puts("mix-file: invalid, unavailable or oversized record");inputError_=true;return true;
            }
        } else {
            if(!slot.size) {std::puts("mix-file: missing RAM slot");inputError_=true;return true;}
            if(!mix_file::publish(path,slot,info)) {
                std::puts("mix-file: export failed; no replacement");inputError_=true;return true;
            }
        }
        const auto hash=host_sha256::digest(slot.bytes,slot.size);
        std::printf("mix-file: %s slot=%u bytes=%u version=%u bpm=%u tracks=%u sample_ref=%u source=%08x sha256=%s\n",
                    importing?"imported":"exported",index+1,unsigned(info.bytes),unsigned(info.version),
                    unsigned(info.bpm),unsigned(info.tracks),unsigned(info.sampleReference),unsigned(info.sourceHash),hash.data());
        return true;
    }
    bool requestSet(const char* line) {
        if (std::strncmp(line, "set", 3) || (line[3] && line[3] != ' ')) return false;
        if (!ram_) { std::puts("set: available only in --ram"); inputError_=true; return true; }
        if (!fifo_.empty() || slots_.active() || sessionPending_) {
            std::puts("set: drain FIFO and finish take/session operation first"); inputError_=true; return true;
        }
        if (!std::strncmp(line,"set plan ",9)) {
            const auto result=setPlan_.prepare(line+9,mixSlots_);
            std::printf("set: %s\n",set_rehearsal::message(result));
            if(result!=set_rehearsal::Result::Ok) inputError_=true;
            return true;
        }
        const bool recipeImport=!std::strcmp(line,"set import-recipe") || !std::strncmp(line,"set import-recipe ",18);
        const bool recipeExport=!std::strcmp(line,"set export-recipe") || !std::strncmp(line,"set export-recipe ",18);
        if(recipeImport || recipeExport) {
            if(std::strlen(line)<=18) {
                std::puts("set: use set import-recipe EXISTING.lsset or set export-recipe NEW.lsset");
                inputError_=true;return true;
            }
            const fs::path path(line+18);
            if(path.extension()!=".lsset") {
                std::puts("set: choose an explicit .lsset file");inputError_=true;return true;
            }
            if(recipeImport) {
                set_recipe::Diagnostic detail{};
                const auto result=set_recipe::open(path,mixSlots_,setPlan_,&detail);
                std::printf("set recipe: %s\n",set_recipe::message(result));
                if(result==set_recipe::Result::Stale && detail.entry) {
                    std::printf("set recipe detail: entry=%u ref=%s expected_bytes=%u expected_sha256=%s actual_bytes=%u actual_sha256=%s\n",
                                detail.entry,detail.source,detail.expectedBytes,detail.expectedHash.data(),
                                detail.actualBytes,detail.actualHash.data());
                } else if(result==set_recipe::Result::Source && detail.entry) {
                    const char* reason=detail.admission==set_rehearsal::Result::Usage?"unknown or invalid source reference":
                                      set_rehearsal::message(detail.admission);
                    std::printf("set recipe detail: entry=%u ref=%s reason=%s expected_bytes=%u expected_sha256=%s\n",
                                detail.entry,detail.source,reason,detail.expectedBytes,detail.expectedHash.data());
                } else if(result==set_recipe::Result::Invalid && detail.entry) {
                    std::printf("set recipe detail: entry=%u malformed or over-limit row\n",detail.entry);
                }
                if(result!=set_recipe::Result::Ok) inputError_=true;
            } else {
                unsigned bytes=0;
                if(!setPlan_.count()) {std::puts("set: no admitted plan");inputError_=true;return true;}
                if(!set_recipe::publish(path,setPlan_,bytes)) {
                    std::puts("set recipe: export failed; no replacement");inputError_=true;return true;
                }
                std::printf("set recipe: exported %u bytes, %u entries\n",bytes,setPlan_.count());
            }
            return true;
        }
        const bool exporting=!std::strncmp(line,"set export ",11);
        const bool midiExport=!std::strncmp(line,"set export-midi ",16);
        const bool cueExport=!std::strncmp(line,"set export-cues ",16);
        if (exporting || midiExport || cueExport || !std::strcmp(line,"set show") || !std::strcmp(line,"set rehearse")) {
            if(!setPlan_.count()) {std::puts("set: no admitted plan");inputError_=true;return true;}
            const bool rehearse=exporting || midiExport || cueExport || !std::strcmp(line,"set rehearse");
            set_rehearsal::Render result{};
            set_midi::Report midi{};
            set_cues::Report cues{};
            if(exporting || midiExport || cueExport) {
                const fs::path target(line+((midiExport||cueExport)?16:11));
                auto stage=target;stage += ".ls-set-pending";
                if(target.extension()!=(midiExport?".mid":cueExport?".json":".wav") || !take_store::directory(take_store::parentOf(target)) ||
                   !take_store::pathAbsent(target) || !take_store::pathAbsent(stage)) {
                    std::puts(midiExport?"set: choose new .mid with existing parent and no pending stage":
                              cueExport?"set: choose new .json with existing parent and no pending stage":
                              "set: choose new .wav with existing parent and no pending stage");
                    inputError_=true;return true;
                }
                if(midiExport) {
                    smf::Bytes file;
                    if(!set_midi::make(setPlan_,file,midi)) {
                        std::puts("set: bounded native note trace failed or empty, no MIDI published");inputError_=true;return true;
                    }
                    if(!take_audition::publish(target,file,".ls-set-pending","set.mid","Set MIDI export")) {
                        inputError_=true;return true;
                    }
                    result=midi.render;
                    std::printf("set: exported MIDI %zu bytes notes=%u tempos=%u end_tick=%u ppqn=%u\n",
                                file.size(),midi.notes,setPlan_.count(),unsigned(midi.endTick),smf::ppqn);
                } else if(cueExport) {
                    smf::Bytes file;
                    if(!set_cues::make(setPlan_,file,cues)) {
                        std::puts("set: cue rehearsal or bound failed, no JSON published");inputError_=true;return true;
                    }
                    if(!take_audition::publish(target,file,".ls-set-pending","cues.json","Set cues export")) {
                        inputError_=true;return true;
                    }
                    result=cues.render;
                    std::printf("set: exported cues %zu bytes end_tick=%u ppqn=%u\n",
                                file.size(),unsigned(cues.timeline.endTick),smf::ppqn);
                } else {
                    // Exactly the admitted frame count, allocated before rendering.
                    // No file is opened until every source/boundary has completed.
                    std::vector<uint8_t> wav(44+2*setPlan_.frames());
                    take_audition::header(wav);
                    size_t pos=44;
                    if(!setPlan_.render(result,[&](int16_t sample) {
                        if(pos+2>wav.size()) return false;
                        take_audition::little(wav,unsigned(pos),uint16_t(sample),2);pos+=2;return true;
                    }) || pos!=wav.size()) {
                        std::puts("set: boundary render failed, no WAV published");inputError_=true;return true;
                    }
                    if(!take_audition::publish(target,wav,".ls-set-pending","set.wav","Set export")) {
                        inputError_=true;return true;
                    }
                    std::printf("set: exported %zu bytes\n",wav.size());
                }
            } else if(rehearse && !setPlan_.rehearse(result)) {
                std::puts("set: boundary rehearsal failed");inputError_=true;return true;
            }
            unsigned frame=0;
            for(unsigned i=0;i<setPlan_.count();++i) {
                const auto& e=setPlan_.entry(i);
                std::printf("set[%u]: %s bars=%u bpm=%u start=%u end=%u bytes=%u source=%08x",
                            i+1,e.source,e.bars,e.bpm,frame,frame+e.frames,e.snapshot.size,unsigned(e.digest));
                if(rehearse) std::printf(" pcm=%08x",unsigned(result.section[i]));
                if(midiExport) std::printf(" tick_start=%u tick_end=%u notes=%u",unsigned(midi.sections[i].startTick),unsigned(midi.sections[i].endTick),midi.sections[i].notes);
                if(cueExport) std::printf(" tick_start=%u tick_end=%u",unsigned(cues.timeline.segments[i].startTick),unsigned(cues.timeline.segments[i].endTick));
                std::putchar('\n');frame+=e.frames;
            }
            std::printf("set: %u entries %u frames",setPlan_.count(),setPlan_.frames());
            if(rehearse) std::printf(" pcm=%08x",unsigned(result.pcm));
            std::putchar('\n');return true;
        }
        if(!std::strcmp(line,"set clear")) {setPlan_={};std::puts("set: cleared");return true;}
        std::puts(set_rehearsal::message(set_rehearsal::Result::Usage));inputError_=true;return true;
    }


    // RAM rehearsal of the real session owner exchange. The UI prepares or
    // copies bytes before enqueue, writes the RAM slot only after owner ACK.
    bool requestSessionInfo(const char* line) {
        if(std::strcmp(line,"slot info") && std::strncmp(line,"slot info ",10)) return false;
        if(!ram_) {std::puts("slot-info: available only in --ram");inputError_=true;return true;}
        if(std::strlen(line)!=11 || line[10]<'1' || line[10]>'4') {
            std::puts("slot-info: use slot info 1-4");inputError_=true;return true;
        }
        const auto status=engine_.status();
        if(sessionPending_ || !fifo_.empty() || slots_.active() || status.running || status.paused || !status.stopped) {
            std::puts("slot-info: drain FIFO and stop first");inputError_=true;return true;
        }
        const unsigned slot=unsigned(line[10]-'1');
        if(!mixSlots_[slot].size) {std::puts("slot-info: missing");inputError_=true;return true;}
        if(!push(Event::session(Event::Kind::SessionInspectReserve))) {
            std::puts("slot-info: queue-full");inputError_=true;return true;
        }
        sessionIndex_=slot;sessionPending_=true;slotInfoUi_.admit();
        std::puts("slot-info: checking");return true;
    }
    bool requestSession(const char* line) {
        const bool save = !std::strncmp(line, "save ", 5);
        if (!save && std::strncmp(line, "load ", 5)) return false;
        if (std::strlen(line) != 6 || line[5] < '1' || line[5] > '4') {
            std::puts("session: usage"); inputError_ = true; return true;
        }
        if (sessionPending_) { std::puts("session: busy"); return true; }
        const unsigned slot = unsigned(line[5]-'1');
        if (save) session_.packKeys(hotkeys_);
        else {
            if (!mixSlots_[slot].size) {
                std::puts("session: missing"); inputError_ = true; return true;
            }
            session_ = mixSlots_[slot];
        }
        if (!push(Event::session(save ? Event::Kind::Save : Event::Kind::Load))) {
            std::puts("session: queue-full"); inputError_ = true; return true;
        }
        sessionIndex_ = slot;
        sessionPending_ = true;
        std::puts(save ? "session: saving" : "session: loading");
        return true;
    }
    void finishSession(const Event& event, bool success) {
        const bool save = event.kind == Event::Kind::Save;
        sessionPending_ = false;
        if (success) {
            if (save) mixSlots_[sessionIndex_] = session_;
            else success = session_.restoreKeys(hotkeys_);
        }
        std::puts(success ? (save ? "session: saved" : "session: loaded") : "session: failed");
        if (!success) inputError_ = true;
    }

    void print(Slots::Reply reply) {
        std::printf("take[%u]: %s | %s\n", reply.slot, Slots::token(reply.code), Slots::message(reply.code));
        last_ = reply;
    }
    void poll(bool force = false) {
        const auto reply = slots_.poll();
        if (force || reply.code != last_.code || reply.slot != last_.slot) print(reply);
    }
    void tick() {
        Event event{};
        if (fifo_.pop(event)) {
            using S=seed::SessionInfoReservation::Service;
            using G=seed::SessionInfoExchange::Grant;
            const auto service=slotInfoOwner_.service(event,engine_,session_,slotInfo_,slotInfoResult_);
            if(service==S::Grant) {
                const auto grant=slotInfoUi_.grant(true);
                const bool read=grant==G::Read && mixSlots_[sessionIndex_].size;
                if(read) session_=mixSlots_[sessionIndex_]; // only after actual owner grant
                slotInfoUi_.close(read);
            } else if(service==S::Refuse || service==S::Complete || service==S::Cancelled) {
                if(service==S::Refuse) slotInfoUi_.grant(false);
                bool busy=false;
                const char* feedback=nullptr;
                const bool present=slotInfoUi_.complete("finished",busy,feedback);
                sessionPending_=false;
                if(service==S::Cancelled || !present) std::puts("slot-info: cancelled");
                else if(service==S::Refuse || slotInfoResult_!=seed::Session::InfoResult::Ok) {
                    std::puts(service==S::Refuse || slotInfoResult_==seed::Session::InfoResult::RequireStop?
                              "slot-info: stop first":"slot-info: invalid");
                    inputError_=true;
                } else {
                    std::printf("slot-info: slot=%u bytes=%u version=%u bpm=%u tracks=%u sample_ref=%u source=%08x\n",
                                sessionIndex_+1,unsigned(slotInfo_.bytes),unsigned(slotInfo_.version),unsigned(slotInfo_.bpm),
                                unsigned(slotInfo_.tracks),unsigned(slotInfo_.sampleReference),unsigned(slotInfo_.sourceHash));
                }
            } else if(service==S::Rejected) {
                std::puts("owner: slot reserved");
                inputError_=true;
            } else if (event.kind == Event::Kind::Take) {
                std::printf("owner: %s\n", slots_.service(engine_, {event.epoch}) ? "take" : "stale");
            } else if (event.isSession()) {
                const bool success = event.serviceSession(engine_, session_, player_);
                finishSession(event, success);
            } else {
                const auto reply = player_.submit(engine_, event.line);
                std::printf("owner: %s\n", seed::message(reply));
            }
        }
        slotInfoUi_.retryClose([&](const Event& close) {return push(close);});
        if(slotInfoStop_ && !sessionPending_) {
            Event stop{};
            if(Event::console(stop,"stop") && push(stop)) slotInfoStop_=false;
        }
        poll();
    }
    void inspect() {
        seed::Sampler::TakeStats stats;
        if (!fifo_.empty() || slots_.active() || engine_.inspectTake(stats) != seed::Terminal::TakeResult::Ok) {
            std::puts("inspect: drain FIFO, finish take operation and stop with a completed take");
            inputError_ = true;
            return;
        }
        take_inspect::print(stats);
    }

    void waveform(unsigned start, unsigned end) {
        seed::Sampler::Waveform overview;
        if (!fifo_.empty() || slots_.active() || engine_.inspectWaveform(overview, start, end) != seed::Terminal::TakeResult::Ok) {
            std::puts("waveform: drain FIFO, finish take operation and stop with a completed take");
            inputError_ = true;
            return;
        }
        take_inspect::print(overview);
    }

    void cutpoints(unsigned start, unsigned end, unsigned radius) {
        seed::Sampler::CutPoints points;
        if (!fifo_.empty() || slots_.active() || engine_.inspectCutPoints(points, start, end, radius) != seed::Terminal::TakeResult::Ok) {
            std::puts("cutpoints: drain FIFO, finish take operation and stop with a completed take");
            inputError_ = true;
            return;
        }
        take_inspect::print(points);
    }

    void render(const char* countText, bool measure) {
        using Clock = std::chrono::steady_clock;
        char* end;
        const auto frames = std::strtoul(countText, &end, 10);
        const unsigned maximum = 22050 * (measure ? 60 : 8);
        if (!fifo_.empty() || *end || frames < 1 || frames > maximum || (measure && frames % 256)) {
            std::puts(measure ? "measure: drain FIFO first; choose whole 256-frame blocks (up to 60 sec)"
                              : "render: drain FIFO first; choose 1-176400 frames");
            inputError_ = true;
            return;
        }
        uint32_t hash = 2166136261u;
        float peak = 0;
        unsigned fullScale = 0;
        const auto append = [&](int16_t value) {
            peak = std::max(peak, std::abs(float(value) / 32767));
            fullScale += std::abs(int(value)) >= 32767;
            hash = (hash ^ static_cast<uint16_t>(value)) * 16777619u;
        };
        // Host-only timing scratch; never part of the renderer or audio ISR.
        // Measure Player preparation + PCM render; hashing/formatting and UI
        // work are intentionally outside the timed interval.
        std::vector<uint64_t> elapsed;
        if (measure) elapsed.reserve(frames / 256);
        unsigned long left = frames;
        int16_t block[256]{};
        while (left >= 256) {
            const auto start = measure ? Clock::now() : Clock::time_point{};
            player_.prepare(engine_);
            player_.render(engine_, block);
            if (measure) elapsed.push_back(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count()));
            for (auto value : block) append(value);
            left -= 256;
        }
        while (left) {
            --left;
            int16_t one[1]{};
            player_.prepare(engine_);
            player_.render(engine_, one);
            append(one[0]);
        }
        if (!measure) {
            std::printf("render: %lu frames pcm=%08x peak=%.5f\n", frames, unsigned(hash), double(peak));
            return;
        }
        uint64_t total = 0;
        unsigned overGoal = 0, late = 0, activeTracks = 0, grainTracks = 0, sliceTracks = 0;
        for (auto ns : elapsed) {
            total += ns;
            overGoal += ns >= uint64_t(seed::audioGoalMicros) * 1000;
            late += ns > uint64_t(seed::audioBlockMicros) * 1000;
        }
        std::sort(elapsed.begin(), elapsed.end());
        const auto p99 = elapsed[(elapsed.size() * 99 + 99) / 100 - 1];
        const auto mixer = engine_.mixerStatus();
        for (unsigned i = 0; i < seed::mixerChannels; ++i) {
            const auto& channel = mixer.channels[i];
            if (!channel.trackId || channel.transport != 0) continue;
            ++activeTracks;
            const auto oscillator = engine_.studio().lanes[i].patch[seed::Osc];
            grainTracks += oscillator == 6;
            sliceTracks += oscillator == 7;
        }
        const auto drone1 = engine_.droneStatus(), drone2 = engine_.droneStatus(true);
        const unsigned drones = unsigned(bool(drone1.active)) + unsigned(bool(drone2.active));
        const unsigned droneVoices = (drone1.active ? drone1.voices : 0) + (drone2.active ? drone2.voices : 0);
        std::printf("measure: frames=%lu blocks=%zu mean_us=%.3f p99_us=%.3f max_us=%.3f "
                    "over_goal=%u late=%u goal_us=%u deadline_us=%u active_tracks=%u grain_tracks=%u slice_tracks=%u drones=%u drone_voices=%u "
                    "full_scale=%u pcm=%08x peak=%.5f\n",
                    frames, elapsed.size(), double(total) / elapsed.size() / 1000,
                    double(p99) / 1000, double(elapsed.back()) / 1000,
                    overGoal, late, seed::audioGoalMicros, seed::audioBlockMicros,
                    activeTracks, grainTracks, sliceTracks, drones, droneVoices, fullScale, unsigned(hash), double(peak));
    }

    std::unique_ptr<seed::TakeSlotBank> bank_;
    std::unique_ptr<Slots::Buffer> bytes_;
    Slots slots_;
    seed::Terminal engine_{seed::Sampler::wavRate};
    seed::Player player_;
    seed::NativeQueue<4> fifo_;
    Slots::Reply last_{};
    bool inputError_ = false;
    bool ram_ = false, sessionPending_ = false;
    unsigned sessionIndex_ = 0;
    seed::Session session_{};
    seed::SessionInfoReservation slotInfoOwner_;
    seed::SessionInfoExchange slotInfoUi_;
    seed::Session::Info slotInfo_{};
    seed::Session::InfoResult slotInfoResult_=seed::Session::InfoResult::Invalid;
    bool slotInfoStop_=false;
    std::array<seed::Session, 4> mixSlots_{};
    set_rehearsal::Plan setPlan_{};
    seed::Hotkeys hotkeys_{};
};
} // namespace

int main(int argc, char** argv) {
    const bool ram = argc >= 2 && !std::strcmp(argv[1], "--ram");
    if (argc < 3 || (!ram && !take_store::directory(argv[1]))) {
        std::fputs("Usage: take-shell EXISTING_TAKE_DIRECTORY|--ram 'console command' ...\n"
                   "Host UI scheduling: tick, drain, poll, inspect, waveform [START END], cutpoints START END [RADIUS], render/measure FRAMES.\n"
                   "Take commands: sample save/load 1-4, sample status/retry/cancel.\n"
                   "In --ram: save/load 1-4 also rehearse volatile mix sessions; slot info 1-4 grants stopped reservation; slot cancel dismisses.\n"
                   "Mix files (stopped --ram): mix export N NEW.lsm; mix import N EXISTING.lsm (empty RAM slot only).\n"
                   "Set: set plan mix1:1 studyA7:2 ..., set show, set rehearse, set export NEW.wav, set export-midi NEW.mid, set export-cues NEW.json, set export-recipe NEW.lsset, set import-recipe EXISTING.lsset, set clear.\n", stderr);
        return 1;
    }
    std::unique_ptr<seed::TakeSlotBank> bank;
    if (ram) bank = std::make_unique<RamBank>();
    else bank = std::make_unique<FileBank>(argv[1]);
    Harness harness(std::move(bank), ram);
    for (int i = 2; i < argc; ++i) harness.submit(argv[i]);
    return harness.finish();
}

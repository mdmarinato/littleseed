#pragma once

#ifndef __wasm__
#include "native_fifo.h"
#include "take_storage.h"
#include "take_browser.h"

namespace seed {

// FreeRTOS-compatible buffer ownership: one caller-owned buffer lives for
// the lifetime of the UI and owner. A successful FIFO send loans it until
// the matching ACK is received. Queue send/receive provide the inter-task
// synchronization; no C++ atomic handshake, pointer or PCM in the event.
// The old lock-free mailbox remains a distinct host path.
struct QueuedTakeAck {
    uint32_t epoch=0;
    NativeEvent::Kind kind=NativeEvent::Kind::None;
    Terminal::TakeResult result=Terminal::TakeResult::Invalid;
    uint32_t serviceMicros=0; // owner copy/validation, not queue or UI wait
};
static_assert(std::is_trivially_copyable<QueuedTakeAck>::value,"ACK must be copyable");
static_assert(sizeof(QueuedTakeAck)<=16,"ACK must not carry PCM");

struct RamTakeCommand {
    enum class Kind { Pass, Usage, Save, Load, Status, Cancel, Discard, View, Crop, Loop, Normalize, Original, Select, Compare };
    Kind kind=Kind::Pass;
    Sampler::TakePlan plan{};
    static RamTakeCommand parse(const char* text) {
        if (!text) return {};
        unsigned n=0;
        while (n<lineCapacity && text[n]) ++n;
        if (n==lineCapacity) return {Kind::Usage};
        const char* end=text+n;
        auto blank=[](char c){return c==' ' || c=='\t';};
        auto next=[&] {
            while (text<end && blank(*text)) ++text;
            const char* begin=text;
            while (text<end && !blank(*text)) ++text;
            return Token{begin,unsigned(text-begin)};
        };
        if (!next().is("sample") || !next().is("ram")) return {};
        const auto verb=next();
        if (verb.is("normalize")) {
            const auto token=next();
            if (!token.size) return {Kind::Usage};
            unsigned percent=0;
            for (unsigned i=0;i<token.size;++i) {
                if (token.text[i]<'0' || token.text[i]>'9') return {Kind::Usage};
                percent=percent*10+unsigned(token.text[i]-'0');
                if (percent>100) return {Kind::Usage};
            }
            if (!percent || next().size) return {Kind::Usage};
            return {Kind::Normalize,{0,0,0,Sampler::TakePlan::Mode::Normalize,uint16_t(percent)}};
        }
        if (verb.is("crop") || verb.is("loop")) {
            uint16_t values[3]{};
            for (auto& v:values) {
                const auto token=next();
                if (!token.size) return {Kind::Usage};
                unsigned number=0;
                for (unsigned i=0;i<token.size;++i) {
                    if (token.text[i]<'0' || token.text[i]>'9') return {Kind::Usage};
                    number=number*10+unsigned(token.text[i]-'0');
                    if (number>Sampler::size) return {Kind::Usage};
                }
                v=uint16_t(number);
            }
            const bool loop=verb.is("loop");
            Sampler::TakePlan plan{values[0],values[1],values[2],loop ? Sampler::TakePlan::Mode::Loop
                                                                   : Sampler::TakePlan::Mode::Crop};
            return next().size || !plan.valid() || plan.original() ? RamTakeCommand{Kind::Usage}
                                                                  : RamTakeCommand{loop ? Kind::Loop : Kind::Crop,plan};
        }
        const auto kind=verb.is("save") ? Kind::Save : verb.is("load") ? Kind::Load :
                        verb.is("status") ? Kind::Status : verb.is("cancel") ? Kind::Cancel :
                        verb.is("discard") ? Kind::Discard : verb.is("view") ? Kind::View :
                        verb.is("original") ? Kind::Original : verb.is("select") ? Kind::Select : verb.is("compare") ? Kind::Compare : Kind::Usage;
        return next().size ? RamTakeCommand{Kind::Usage} : RamTakeCommand{kind};
    }
private:
    struct Token {
        const char* text;
        unsigned size;
        bool is(const char* expected) const {
            return size==std::strlen(expected) && !std::memcmp(text,expected,size);
        }
    };
};

class QueuedTakeUi {
public:
    enum class Code {
        Pass, Usage, Empty, Saved, Busy, Exists, Queued, QueueFull, Waiting,
        Nothing, CancelPending, CancelTooLate, Cancelled, Loaded,
        LoadedAfterCancel, StopFirst, Incomplete, WrongRate, Invalid, Fault,
        StaleAck, EpochExhausted, Discarded, ReadMissing, ReadUnavailable,
        ReadInvalid, ReadFailed, StagedQueueFull, View, CropPlanned, LoopPlanned, NormalizePlanned, NormalizeRejected, Original, Select, SelectOriginal, Compare, ComparePlan
    };
    explicit QueuedTakeUi(TakeBuffer& callerBuffer):buffer_(callerBuffer) {}
    QueuedTakeUi(const QueuedTakeUi&)=delete;
    QueuedTakeUi& operator=(const QueuedTakeUi&)=delete;

    // UI-only: the caller must not touch the loaned buffer while active().
    bool active() const noexcept { return pendingEpoch_!=0; }
    bool hasSnapshot() const noexcept { return snapshot_; }
    bool cropPlanned() const noexcept { return !plan_.original() && !plan_.loop() && !plan_.normalize(); }
    bool loopPlanned() const noexcept { return plan_.loop(); }
    // Stable while the same original snapshot is idle. Any queue attempt
    // consumes a ticket, conservatively invalidating an earlier selector.
    uint32_t originalViewToken() const noexcept {
        return !active() && snapshot_ && plan_.original() ? nextEpoch_ : 0;
    }
    bool suggestOriginalCuts(Sampler::CutPoints& cuts,unsigned start,unsigned end,unsigned radius) const {
        return originalViewToken() && Sampler::inspectWavCutPoints(buffer_.data(),buffer_.size(),cuts,start,end,radius);
    }
    bool inspectOriginalWaveform(Sampler::Waveform& waveform,unsigned start,unsigned end) const {
        return originalViewToken() && Sampler::inspectWavWaveform(buffer_.data(),buffer_.size(),waveform,start,end);
    }
    bool normalizePlanned() const noexcept { return plan_.normalize(); }
    TakeBrowser::Source previewSource() const noexcept {
        return normalizePlanned() ? TakeBrowser::Source::RamNormalize :
               loopPlanned() ? TakeBrowser::Source::RamLoop :
               cropPlanned() ? TakeBrowser::Source::RamCrop : TakeBrowser::Source::Ram;
    }
    Code status() const noexcept {
        return active() ? Code::Waiting : snapshot_ ? (normalizePlanned() ? Code::NormalizePlanned : loopPlanned() ? Code::LoopPlanned : cropPlanned() ? Code::CropPlanned : Code::Saved) : Code::Empty;
    }

    template<typename Enqueue>
    Code submit(const char* line,Enqueue&& enqueue) noexcept {
        using K=RamTakeCommand::Kind;
        const auto command=RamTakeCommand::parse(line);
        switch (command.kind) {
            case K::Pass: return Code::Pass;
            case K::Usage: return Code::Usage;
            case K::Status: return status();
            case K::View:
                if (active()) return Code::Busy;
                return snapshot_ ? Code::View : Code::Empty;
            case K::Compare:
                if (active()) return Code::Busy;
                if (!snapshot_) return Code::Empty;
                return plan_.original() ? Code::ComparePlan : Code::Compare;
            case K::Select:
                if (active()) return Code::Busy;
                if (!snapshot_) return Code::Empty;
                return plan_.original() ? Code::Select : Code::SelectOriginal;
            case K::Normalize: {
                if (active()) return Code::Busy;
                if (!snapshot_) return Code::Empty;
                if (!Sampler::canonicalTakeWav(buffer_.data(),buffer_.size())) return Code::Invalid;
                Sampler::TakePlanContext context{};
                if (!Sampler::prepareTakePlan(buffer_.data(),buffer_.size(),command.plan,context))
                    return Code::NormalizeRejected;
                plan_=command.plan;
                return Code::NormalizePlanned;
            }
            case K::Crop:
            case K::Loop:
            case K::Original:
                if (active()) return Code::Busy;
                if (!snapshot_) return Code::Empty;
                plan_=command.plan;
                return command.kind==K::Crop ? Code::CropPlanned : command.kind==K::Loop ? Code::LoopPlanned : Code::Original;
            case K::Cancel:
                if (!active()) return Code::Nothing;
                cancel_=true;
                return pendingKind_==NativeEvent::Kind::TakeExport ? Code::CancelPending : Code::CancelTooLate;
            case K::Discard:
                if (active()) return Code::Busy;
                if (!snapshot_) return Code::Nothing;
                snapshot_=false; plan_={}; return Code::Discarded;
            case K::Save:
                if (active()) return Code::Busy;
                if (snapshot_) return Code::Exists;
                return dispatch(NativeEvent::Kind::TakeExport,static_cast<Enqueue&&>(enqueue));
            case K::Load:
                if (active()) return Code::Busy;
                if (!snapshot_) return Code::Empty;
                return dispatch(NativeEvent::Kind::TakeImport,static_cast<Enqueue&&>(enqueue));
        }
        return Code::Fault;
    }

    // UI-only metadata peek of the already saved RAM snapshot. Never read
    // the caller buffer while the owner loan is outstanding.
    Code preview(TakePreview& summary) const {
        if (active()) return Code::Busy;
        if (!snapshot_) return Code::Empty;
        return summarizeTake(buffer_,summary,plan_) ? Code::View : Code::Invalid;
    }

    // Read a single current original snapshot and selected plan, no owner
    // event or load. Output is unchanged on busy/empty/invalid/no plan.
    Code compare(TakeComparison& comparison) const {
        if (active()) return Code::Busy;
        if (!snapshot_) return Code::Empty;
        if (plan_.original()) return Code::ComparePlan;
        return compareTake(buffer_,plan_,comparison) ? Code::Compare : Code::Invalid;
    }

    // UI-only app-read-only import. The reader must finish and close its
    // source before returning. Reject a busy/occupied slot BEFORE any storage
    // callback; a failed read leaves no valid snapshot or owner event.
    // A validated read creates the RAM snapshot even if the FIFO is full,
    // so an explicit sample ram load retries the same bytes without I/O.
    template<typename Read,typename Enqueue>
    Code loadReadOnly(unsigned slot,Read&& read,Enqueue&& enqueue) {
        if (!slot || slot>TakeSlotBank::count) return Code::Usage;
        if (active()) return Code::Busy;
        if (snapshot_) return Code::Exists;
        if (nextEpoch_==UINT32_MAX) return Code::EpochExhausted;
        switch (read(slot,buffer_)) {
            case TakeStorage::Result::Ok: break;
            case TakeStorage::Result::Missing: return Code::ReadMissing;
            case TakeStorage::Result::Unavailable: return Code::ReadUnavailable;
            case TakeStorage::Result::Invalid: return Code::ReadInvalid;
            default: return Code::ReadFailed;
        }
        if (!Sampler::canonicalTakeWav(buffer_.data(),buffer_.size())) return Code::ReadInvalid;
        snapshot_=true; plan_={};
        const auto result=dispatch(NativeEvent::Kind::TakeImport,static_cast<Enqueue&&>(enqueue));
        return result==Code::QueueFull ? Code::StagedQueueFull : result;
    }

    // UI-only ACK collection. Never release/reuse the buffer on a stale,
    // malformed or unrelated ACK. Import cannot be undone after admission;
    // export cancellation discards the snapshot only after owner ACK.
    Code collect(QueuedTakeAck ack) noexcept {
        if (!active() || ack.epoch!=pendingEpoch_ || ack.kind!=pendingKind_) return Code::StaleAck;
        const auto code=ownerCode(ack.result);
        if (code==Code::Fault) return code;
        const bool saving=pendingKind_==NativeEvent::Kind::TakeExport;
        pendingEpoch_=0;
        pendingKind_=NativeEvent::Kind::None;
        const bool cancelled=cancel_;
        cancel_=false;
        if (saving && cancelled) return Code::Cancelled;
        if (code!=Code::Loaded) return code;
        if (saving) { snapshot_=true; plan_={}; return Code::Saved; }
        return cancelled ? Code::LoadedAfterCancel : Code::Loaded;
    }

    static const char* message(Code code) {
        switch (code) {
            case Code::Pass: return nullptr;
            case Code::Usage: return "Use RAM select/crop/loop/normalize";
            case Code::Empty: return "RAM take empty";
            case Code::Saved: return "RAM take saved";
            case Code::Busy: return "RAM take busy";
            case Code::Exists: return "RAM slot exists. Discard first";
            case Code::Queued: return "RAM take queued";
            case Code::QueueFull: return "Queue full. Retry RAM command";
            case Code::Waiting: return "Waiting for RAM take ACK";
            case Code::Nothing: return "No RAM action pending";
            case Code::CancelPending: return "Discard after export ACK";
            case Code::CancelTooLate: return "Load queued; cannot undo";
            case Code::Cancelled: return "RAM export discarded";
            case Code::Loaded: return "RAM take loaded. Type play";
            case Code::LoadedAfterCancel: return "RAM loaded before cancel";
            case Code::StopFirst: return "Stop or finish capture first";
            case Code::Incomplete: return "No completed take";
            case Code::WrongRate: return "Wrong take sample rate";
            case Code::Invalid: return "Invalid RAM take";
            case Code::StaleAck: return "Stale RAM ACK ignored";
            case Code::EpochExhausted: return "RAM tickets exhausted";
            case Code::Discarded: return "RAM snapshot discarded";
            case Code::ReadMissing: return "SD take missing";
            case Code::ReadUnavailable: return "SD read unavailable";
            case Code::ReadInvalid: return "SD take invalid";
            case Code::ReadFailed: return "SD take read failed";
            case Code::StagedQueueFull: return "SD staged. Use sample ram load";
            case Code::View: return "RAM preview";
            case Code::CropPlanned: return "Crop planned. View or load";
            case Code::LoopPlanned: return "Loop planned. View or load";
            case Code::NormalizePlanned: return "Gain planned. View or load";
            case Code::NormalizeRejected: return "Silent or gain exceeds 16x";
            case Code::Original: return "Original selected";
            case Code::Select: return "Select original cut";
            case Code::SelectOriginal: return "Select sample ram original first";
            case Code::Compare: return "RAM A/B comparison";
            case Code::ComparePlan: return "Select crop/loop/normalize first";
            default: return "RAM take protocol fault";
        }
    }
private:
    template<typename Enqueue>
    Code dispatch(NativeEvent::Kind kind,Enqueue&& enqueue) noexcept {
        if (nextEpoch_==UINT32_MAX) return Code::EpochExhausted;
        NativeEvent event=NativeEvent::take(++nextEpoch_);
        event.kind=kind;
        // The typed import uses the existing fixed line payload as a by-value
        // plan; no pointers, no additional queue bytes, no shared plan reads.
        static_assert(sizeof plan_<=sizeof event.line,"Take plan fits event");
        if (kind==NativeEvent::Kind::TakeImport) std::memcpy(event.line,&plan_,sizeof plan_);
        pendingEpoch_=event.epoch;
        pendingKind_=kind;
        cancel_=false;
        // A false enqueue MUST mean no event was sent (as with FreeRTOS).
        if (enqueue(event)) return Code::Queued;
        pendingEpoch_=0;
        pendingKind_=NativeEvent::Kind::None;
        return Code::QueueFull;
    }
    static Code ownerCode(Terminal::TakeResult result) noexcept {
        switch (result) {
            case Terminal::TakeResult::Ok: return Code::Loaded;
            case Terminal::TakeResult::Busy: return Code::StopFirst;
            case Terminal::TakeResult::Incomplete: return Code::Incomplete;
            case Terminal::TakeResult::WrongRate: return Code::WrongRate;
            case Terminal::TakeResult::Invalid: return Code::Invalid;
        }
        return Code::Fault;
    }
    TakeBuffer& buffer_;
    uint32_t nextEpoch_=0,pendingEpoch_=0;
    NativeEvent::Kind pendingKind_=NativeEvent::Kind::None;
    bool snapshot_=false,cancel_=false;
    Sampler::TakePlan plan_{};
};

class QueuedTakeOwner {
public:
    enum class Result { Pass, Stale, Acked, AckFailed };
    explicit QueuedTakeOwner(TakeBuffer& callerBuffer):buffer_(callerBuffer) {}
    QueuedTakeOwner(const QueuedTakeOwner&)=delete;
    QueuedTakeOwner& operator=(const QueuedTakeOwner&)=delete;

    // Owner task only, between blocks at FIFO position; no storage, waiting
    // or allocation. One accepted request until matching ACK. A full/broken
    // ACK queue fails closed: UI still owns no access to the loaned buffer.
    template<typename Clock,typename SendAck>
    Result serviceTimed(Terminal& engine,const NativeEvent& event,Clock&& clock,SendAck&& sendAck) noexcept {
        if (!event.isQueuedTake()) return Result::Pass;
        if (!event.epoch || event.epoch<=lastEpoch_) return Result::Stale;
        lastEpoch_=event.epoch;
        const uint32_t start=clock();
        Sampler::TakePlan plan{};
        if (event.kind==NativeEvent::Kind::TakeImport) std::memcpy(&plan,event.line,sizeof plan);
        const auto result=event.kind==NativeEvent::Kind::TakeImport
            ? engine.importTakePlan(buffer_.data(),buffer_.size(),plan)
            : engine.exportTake(buffer_.data(),buffer_.size());
        const uint32_t elapsed=uint32_t(clock())-start; // wrap-safe microseconds
        const QueuedTakeAck ack{event.epoch,event.kind,result,elapsed};
        return sendAck(ack) ? Result::Acked : Result::AckFailed;
    }
    template<typename SendAck>
    Result service(Terminal& engine,const NativeEvent& event,SendAck&& sendAck) noexcept {
        return serviceTimed(engine,event,[]() noexcept {return uint32_t(0);},static_cast<SendAck&&>(sendAck));
    }
private:
    TakeBuffer& buffer_;
    uint32_t lastEpoch_=0;
};

static_assert(sizeof(QueuedTakeUi)<=40 && sizeof(QueuedTakeOwner)<=32,"Ownership metadata only; no PCM");
} // namespace seed
#endif

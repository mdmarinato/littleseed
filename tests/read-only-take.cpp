#include "../firmware/src/read_only_take.h"
#include "../firmware/src/take_slots.h"
#include "../firmware/src/queued_take.h"
#include "../firmware/src/terminal.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>

namespace {
using Reader=seed::ReadOnlyTakeSource;
using Bank=seed::ReadOnlyTakeBank;
using R=seed::TakeStorage::Result;
using Slots=seed::TakeSlots;
using Code=Slots::Code;
using Req=seed::SdProbeRequest;
constexpr unsigned wavSize=seed::Sampler::wavSize;

Slots::Buffer fixture() {
    seed::Sampler sampler;
    sampler.record();
    for (unsigned i=0;i<seed::Sampler::size;++i)
        sampler.capture(i%2 ? 0.5f : -0.25f);
    Slots::Buffer bytes{};
    assert(sampler.writeTakeWav(bytes.data(),bytes.size()));
    return bytes;
}
class Mock final : public Reader {
public:
    Slots::Buffer data=fixture();
    R openResult=R::Ok;
    uint64_t reported=wavSize, finalSize=wavSize;
    unsigned chunk=257, stopAfter=wavSize, opens=0, closes=0, reads=0, pos=0;
    bool opened=false, eof=true;
    char path[64]{};
    R open(const char* fixedPath) override {
        assert(!opened && fixedPath && std::strlen(fixedPath)<sizeof path);
        std::strcpy(path,fixedPath);
        ++opens; pos=0;
        opened=openResult==R::Ok;
        return openResult;
    }
    uint64_t size() const override { assert(opened); return pos==wavSize ? finalSize : reported; }
    size_t read(uint8_t* bytes,size_t count) override {
        assert(opened && pos<=wavSize && count<=wavSize-pos);
        ++reads;
        if (pos>=stopAfter) return 0;
        const auto n=std::min({count,size_t(chunk),size_t(stopAfter-pos)});
        std::memcpy(bytes,data.data()+pos,n);
        pos+=unsigned(n);
        return n;
    }
    bool atEnd() const override { assert(opened); return eof && pos==wavSize; }
    void close() override { assert(opened); opened=false; ++closes; }
};
void grammar() {
    static_assert(seed::AdvTakeSd::cs==12 && seed::AdvTakeSd::mosi==14 &&
                  seed::AdvTakeSd::clk==40 && seed::AdvTakeSd::miso==39 &&
                  !seed::AdvTakeSd::formatIfEmpty && seed::AdvTakeSd::frequency==4000000);
    for (unsigned slot=1;slot<=4;++slot) {
        char expected[32], command[32];
        std::snprintf(expected,sizeof expected,"/littleseed/take%u.wav",slot);
        std::snprintf(command,sizeof command,"  sample\t sdcheck %u ",slot);
        assert(!std::strcmp(seed::AdvTakeSd::path(slot),expected));
        const auto parsed=Req::parse(command);
        assert(parsed.kind==Req::Kind::Slot && parsed.slot==slot);
        std::snprintf(command,sizeof command,"sample sdload %u",slot);
        const auto load=Req::parse(command);
        assert(load.kind==Req::Kind::Load && load.slot==slot);
    }
    assert(!seed::AdvTakeSd::path(0) && !seed::AdvTakeSd::path(5) && !seed::AdvTakeSd::path(~0u));
    assert(Req::parse("sample sdlist").kind==Req::Kind::List);
    assert(Req::parse(" sample\t sdlist ").kind==Req::Kind::List);
    assert(Req::parse("sample sdlist 1").kind==Req::Kind::Usage);
    assert(Req::parse("sample sdlist ../").kind==Req::Kind::Usage);
    for (auto* text : {"sample sdcheck","sample sdcheck 0","sample sdcheck 5","sample sdcheck 01",
                       "sample sdcheck 1;stop","sample sdcheck 1/../","sample sdcheck 1 extra",
                       "sample sdload","sample sdload 0","sample sdload 5","sample sdload 01","sample sdload 1;stop",
                       "sample sdload ../../x","sample sdload 1 extra"})
        assert(Req::parse(text).kind==Req::Kind::Usage);
    for (auto* text : {"sample load 1","sample save 1","sample sdcheckx 1","stop"})
        assert(Req::parse(text).kind==Req::Kind::Pass);
}
void reads() {
    Mock source;
    Bank bank(source);
    Slots::Buffer bytes{};
    assert(bank.read(0,bytes)==R::Invalid && !source.opens);
    assert(bank.write(1,bytes)==R::Unavailable && !source.opens && !source.reads);
    for (unsigned slot=1;slot<=4;++slot) {
        assert(bank.read(slot,bytes)==R::Ok && bytes==source.data && !source.opened);
        assert(!std::strcmp(source.path,seed::AdvTakeSd::path(slot)));
    }
    assert(source.opens==4 && source.closes==4 && source.reads>4);
    for (const auto result : {R::Missing,R::Unavailable,R::IoError,R::Invalid}) {
        source.openResult=result;
        const unsigned closes=source.closes, reads=source.reads;
        assert(bank.read(1,bytes)==result && source.closes==closes && source.reads==reads);
    }
    source.openResult=R::Ok;
    for (uint64_t length : {uint64_t(wavSize-1),uint64_t(wavSize+1),UINT64_MAX}) {
        source.reported=length;
        const auto prior=source.reads;
        assert(bank.read(1,bytes)==R::Invalid && source.reads==prior && !source.opened);
    }
    source.reported=wavSize;
    source.stopAfter=wavSize-1;
    assert(bank.read(1,bytes)==R::IoError && !source.opened);
    source.stopAfter=wavSize;
    source.finalSize=wavSize+1;
    assert(bank.read(1,bytes)==R::Invalid && !source.opened);
    source.finalSize=wavSize;
    source.eof=false;
    assert(bank.read(1,bytes)==R::Invalid && !source.opened);
    source.eof=true;
    source.data[0]^=1;
    assert(bank.read(1,bytes)==R::Invalid && !source.opened);
    source.data[0]^=1;
    assert(bank.read(1,bytes)==R::Ok && bytes==source.data);
    assert(source.opens-source.closes==4); // only the four failed opens
    assert(!seed::Sampler::canonicalTakeWav(nullptr,wavSize));
    assert(!seed::Sampler::canonicalTakeWav(bytes.data(),wavSize-1));
    assert(seed::Sampler::canonicalTakeWav(bytes.data(),wavSize));
}
void ownerContract() {
    Mock source;
    Bank bank(source);
    Slots::Buffer bytes{}, out{};
    Slots slots(bytes,bank);
    seed::Terminal engine(seed::Sampler::wavRate);
    Slots::Ticket ticket;
    auto enqueue=[&](Slots::Ticket t) noexcept { ticket=t; return true; };
    source.stopAfter=wavSize-7;
    assert(slots.submit("sample load 1",enqueue).code==Code::StorageFailure && !ticket.epoch);
    source.stopAfter=wavSize;
    assert(slots.submit("sample load 1",enqueue).code==Code::Queued && ticket.epoch);
    assert(!source.opened); // no file or backend operation during owner service
    assert(slots.service(engine,ticket) && slots.poll().code==Code::Loaded);
    assert(engine.exportTake(out.data(),out.size())==seed::Terminal::TakeResult::Ok && out==source.data);
    const unsigned opens=source.opens, reads=source.reads;
    assert(slots.submit("sample save 2",enqueue).code==Code::Queued);
    assert(slots.service(engine,ticket));
    assert(slots.poll().code==Code::RetryStorage);
    assert(source.opens==opens && source.reads==reads);
    assert(slots.submit("sample cancel",enqueue).code==Code::Cancelled);
}
class CatalogSource final : public Reader {
public:
    Slots::Buffer first=fixture(),fourth{};
    unsigned opens=0,closes=0,pos=0,slot=0;
    CatalogSource() {
        fourth=first;
        for (unsigned i=0;i<seed::Sampler::size;++i) {
            const int value=i<512 ? (i%2 ? 32767 : -32768) : i<1024 ? 0 : int(i)-4096;
            const uint16_t raw=uint16_t(value);
            fourth[44+2*i]=uint8_t(raw); fourth[45+2*i]=uint8_t(raw>>8);
        }
    }
    R open(const char* path) override {
        assert(!slot);
        ++opens;
        unsigned selected=0;
        for (unsigned i=1;i<=4;++i) if (!std::strcmp(path,seed::AdvTakeSd::path(i))) selected=i;
        assert(selected);
        if (selected==2) return R::Missing;
        slot=selected; pos=0; return R::Ok;
    }
    uint64_t size() const override { assert(slot); return slot==3 ? wavSize-1 : wavSize; }
    size_t read(uint8_t* bytes,size_t count) override {
        assert(slot==1 || slot==4);
        const auto n=std::min(count,size_t(wavSize-pos));
        const auto& source=slot==1?first:fourth;
        std::memcpy(bytes,source.data()+pos,n); pos+=unsigned(n); return n;
    }
    bool atEnd() const override { return pos==wavSize; }
    void close() override { assert(slot); slot=0; ++closes; }
};
void browser() {
    CatalogSource source;
    Bank bank(source);
    seed::TakeBuffer scratch{};
    seed::TakeBrowser view;
    view.scan(bank,scratch);
    assert(view.source==seed::TakeBrowser::Source::Sd && view.count==4 && source.opens==4 && source.closes==3 && !source.slot);
    assert(view.rows[0].result==R::Ok && view.rows[1].result==R::Missing && view.rows[2].result==R::Invalid && view.rows[3].result==R::Ok);
    for (unsigned i : {1u,2u}) {
        assert(!view.rows[i].peak && !view.rows[i].nonzero);
        for (const auto& bin:view.rows[i].waveform) assert(!bin.minimum && !bin.maximum);
    }
    const auto& fourth=view.rows[3];
    assert(fourth.peak==32768 && fourth.nonzero==seed::Sampler::size-513);
    assert(fourth.waveform[0].minimum==-32768 && fourth.waveform[0].maximum==32767);
    assert(!fourth.waveform[1].minimum && !fourth.waveform[1].maximum);
    for (unsigned i=2;i<seed::TakePreview::bins;++i) {
        assert(fourth.waveform[i].minimum==int(i*512)-4096);
        assert(fourth.waveform[i].maximum==int((i+1)*512-1)-4096);
    }
    char command[seed::lineCapacity]="keep";
    assert(!view.loadCommand(1,true,command) && !std::strcmp(command,"keep"));
    assert(!view.loadCommand(4,true,command) && !std::strcmp(command,"keep"));
    assert(!view.loadCommand(3,false,command) && !std::strcmp(command,"keep"));
    assert(view.loadCommand(3,true,command) && !std::strcmp(command,"sample sdload 4"));
    assert(source.opens==4 && source.closes==3); // browsing/drafting never reopens
    const auto chosen=Req::parse(command);
    assert(chosen.kind==Req::Kind::Load && chosen.slot==4);
    seed::TakeBuffer loan{}, out{};
    seed::QueuedTakeUi ui(loan);
    seed::QueuedTakeOwner owner(loan);
    seed::Terminal engine(seed::Sampler::wavRate);
    seed::NativeEvent queued{};
    assert(ui.loadReadOnly(chosen.slot,[&](unsigned slot,seed::TakeBuffer& bytes){return bank.read(slot,bytes);},
        [&](const seed::NativeEvent& event) noexcept { queued=event; return true; })==seed::QueuedTakeUi::Code::Queued);
    seed::QueuedTakeAck ack{};
    assert(owner.service(engine,queued,[&](seed::QueuedTakeAck a) noexcept {ack=a;return true;})==seed::QueuedTakeOwner::Result::Acked);
    assert(ui.collect(ack)==seed::QueuedTakeUi::Code::Loaded);
    assert(engine.exportTake(out.data(),out.size())==seed::Terminal::TakeResult::Ok && out==source.fourth);
    assert(loan==source.fourth);
    seed::TakePreview ram{};
    assert(ui.preview(ram)==seed::QueuedTakeUi::Code::View && ram.peak==fourth.peak);
    assert(view.ram(ram) && view.source==seed::TakeBrowser::Source::Ram && view.count==1);
    assert(view.loadCommand(0,false,command) && !std::strcmp(command,"sample ram load"));
    assert(!view.loadCommand(1,true,command));
    assert(source.opens==5 && source.closes==4 && loan==source.fourth);
}

void queuedReadOnlyImport() {
    using UI=seed::QueuedTakeUi;
    using U=UI::Code;
    using Q=seed::QueuedTakeOwner;
    using E=seed::NativeEvent;
    Mock source;
    Bank bank(source);
    seed::TakeBuffer buffer{}, out{};
    UI ui(buffer);
    Q owner(buffer);
    seed::Terminal engine(seed::Sampler::wavRate);
    E event{};
    seed::QueuedTakeAck ack{};
    unsigned enqueues=0;
    auto read=[&](unsigned slot,seed::TakeBuffer& bytes) {
        assert(!ui.active() && !ui.hasSnapshot() && &bytes==&buffer);
        return bank.read(slot,bytes);
    };
    auto enqueue=[&](const E& request) noexcept {
        assert(!source.opened); // fd closed before lending to the FIFO
        event=request; ++enqueues; return true;
    };
    auto load=[&](unsigned slot){return ui.loadReadOnly(slot,read,enqueue);};
    auto service=[&] {
        assert(!source.opened);
        assert(owner.service(engine,event,[&](seed::QueuedTakeAck a) noexcept {ack=a;return true;})==Q::Result::Acked);
    };
    assert(load(0)==U::Usage && !source.opens && !enqueues);
    source.openResult=R::Missing;
    assert(load(1)==U::ReadMissing && !ui.active() && !ui.hasSnapshot() && !enqueues);
    source.openResult=R::Unavailable;
    assert(load(2)==U::ReadUnavailable && !enqueues);
    source.openResult=R::Ok;
    source.stopAfter=wavSize-1;
    assert(load(2)==U::ReadFailed && !source.opened && !enqueues && !ui.hasSnapshot());
    source.stopAfter=wavSize;
    source.data[0]^=1;
    assert(load(3)==U::ReadInvalid && !enqueues && !ui.hasSnapshot());
    source.data[0]^=1;
    // Defence in depth: even an erroneous backend 'Ok' cannot lend invalid
    // canonical bytes to the owner.
    assert(ui.loadReadOnly(1,[](unsigned,seed::TakeBuffer& bytes){bytes[0]=0;return R::Ok;},enqueue)==U::ReadInvalid);
    assert(!enqueues);
    const auto expected=source.data;
    auto full=[&](const E&) noexcept {assert(!source.opened);++enqueues;return false;};
    assert(ui.loadReadOnly(4,read,full)==U::StagedQueueFull && !ui.active() && ui.hasSnapshot());
    assert(buffer==expected);
    const auto readsBefore=source.reads,opensBefore=source.opens;
    source.data[44]^=1; // media contents change after read; retry still exact snapshot
    assert(load(1)==U::Exists && source.opens==opensBefore);
    assert(ui.submit("sample ram load",enqueue)==U::Queued && ui.active());
    assert(load(1)==U::Busy && source.opens==opensBefore);
    assert(ui.collect({event.epoch+1,event.kind,seed::Terminal::TakeResult::Ok})==U::StaleAck && ui.active());
    service();
    assert(ui.collect(ack)==U::Loaded && ui.hasSnapshot());
    assert(source.reads==readsBefore && source.opens==opensBefore);
    assert(engine.exportTake(out.data(),out.size())==seed::Terminal::TakeResult::Ok && out==expected);
    assert(ui.submit("sample ram discard",enqueue)==U::Discarded);

    // A genuine read occurs now, but owner is running by service time. Its
    // guard rejects mutation; validated source remains a usable RAM snapshot.
    const auto changed=source.data;
    assert(engine.submit("kick1 808 house1")==seed::Reply::Started);
    assert(load(2)==U::Queued && ui.active());
    assert(ui.submit("sample ram cancel",enqueue)==U::CancelTooLate);
    service();
    assert(ui.collect(ack)==U::StopFirst && ui.hasSnapshot());
    assert(engine.submit("stop")==seed::Reply::Stopped);
    assert(engine.exportTake(out.data(),out.size())==seed::Terminal::TakeResult::Ok && out==expected);
    const auto readsAfter=source.reads;
    assert(ui.submit("sample ram load",enqueue)==U::Queued);
    service();
    assert(ui.collect(ack)==U::Loaded);
    assert(source.reads==readsAfter && engine.exportTake(out.data(),out.size())==seed::Terminal::TakeResult::Ok && out==changed);
    assert(bank.write(1,buffer)==R::Unavailable && !source.opened);
}
}
int main() {
    grammar(); reads(); ownerContract(); browser(); queuedReadOnlyImport();
    std::puts("Read-only SD contract: fixed ADV paths/pins, exact bounded canonical reads, failure/close guards, UI-only transfer, SD browser exact metadata/draft and queued import guards passed.");
}

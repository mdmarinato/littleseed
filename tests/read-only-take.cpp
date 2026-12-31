#include "../firmware/src/read_only_take.h"
#include "../firmware/src/take_slots.h"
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
    }
    assert(!seed::AdvTakeSd::path(0) && !seed::AdvTakeSd::path(5) && !seed::AdvTakeSd::path(~0u));
    for (auto* text : {"sample sdcheck","sample sdcheck 0","sample sdcheck 5","sample sdcheck 01",
                       "sample sdcheck 1;stop","sample sdcheck 1/../","sample sdcheck 1 extra"})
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
}
int main() {
    grammar(); reads(); ownerContract();
    std::puts("Read-only SD contract: fixed ADV paths/pins, exact bounded canonical reads, failure/close guards, UI-only transfer and no writer passed.");
}

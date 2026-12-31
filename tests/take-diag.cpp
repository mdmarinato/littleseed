#include "../firmware/src/take_diag.h"
#include <cassert>
#include <cstdio>

namespace {
using E=seed::NativeEvent;
using R=seed::Terminal::TakeResult;
using S=seed::TakeStorage::Result;

void queueTiming() {
    seed::TakeQueueDiag diag;
    E first=E::take(1); first.kind=E::Kind::TakeExport;
    E second=E::take(2); second.kind=E::Kind::TakeImport;
    diag.attempt(first,false,100);
    assert(diag.full==1 && !diag.sent && !diag.pendingEpoch);
    diag.attempt(second,true,UINT32_MAX-8);
    assert(diag.sent==1 && diag.pendingEpoch==2 && diag.pendingAge(4)==13);
    assert(!diag.acknowledge({1,E::Kind::TakeImport,R::Ok,2},true,6));
    assert(!diag.acknowledge({2,E::Kind::TakeExport,R::Ok,2},true,6));
    assert(!diag.acknowledge({2,E::Kind::TakeImport,R::Ok,2},false,6));
    assert(diag.stale==3 && diag.pendingEpoch==2 && !diag.acked);
    assert(diag.acknowledge({2,E::Kind::TakeImport,R::Busy,7},true,14));
    assert(diag.acked==1 && !diag.pendingEpoch && !diag.pendingAge(1000));
    assert(diag.lastOwnerUs==7 && diag.maxOwnerUs==7 && diag.lastRoundtripUs==23 && diag.maxRoundtripUs==23);
    E third=E::take(3); third.kind=E::Kind::TakeExport;
    diag.attempt(third,true,100);
    assert(diag.acknowledge({3,E::Kind::TakeExport,R::Ok,3},true,108));
    assert(diag.lastOwnerUs==3 && diag.maxOwnerUs==7 && diag.lastRoundtripUs==8 && diag.maxRoundtripUs==23);
    assert(!diag.acknowledge({3,E::Kind::TakeExport,R::Ok,3},true,109) && diag.stale==4);
    diag.full=UINT32_MAX;
    diag.attempt(third,false,110);
    assert(diag.full==UINT32_MAX);
}
void ioTiming() {
    seed::TakeIoDiag io;
    unsigned calls=0,heapCalls=0,workCalls=0;
    auto clock=[&] { return calls++==0 ? UINT32_MAX-20 : uint32_t(15); };
    auto heap=[&] {
        return heapCalls++==0 ? seed::TakeHeapSample{100000,70000,88000} :
                              seed::TakeHeapSample{98000,68000,73000};
    };
    const auto result=io.measure(seed::TakeIoDiag::Action::Load,clock,heap,[&]{
        assert(calls==1 && heapCalls==1);++workCalls;return S::IoError;
    });
    assert(result==S::IoError && io.result==S::IoError && io.action==seed::TakeIoDiag::Action::Load);
    assert(io.operations==1 && io.lastUs==36 && io.maxUs==36 && calls==2 && heapCalls==2 && workCalls==1);
    assert(io.before.free==100000 && io.before.largest==70000 && io.before.minimum==88000);
    assert(io.after.free==98000 && io.after.largest==68000 && io.after.minimum==73000);
    uint32_t time=100;
    assert(io.measure(seed::TakeIoDiag::Action::List,[&]{return time++;},heap,[]{return S::Ok;})==S::Ok);
    assert(io.operations==2 && io.lastUs==1 && io.maxUs==36 && io.result==S::Ok);
}
void ownerTiming() {
    seed::TakeBuffer bytes{};
    seed::QueuedTakeOwner owner(bytes);
    seed::Terminal engine(seed::Sampler::wavRate);
    E event=E::take(1); event.kind=E::Kind::TakeExport;
    unsigned calls=0;
    seed::QueuedTakeAck ack{};
    assert(owner.serviceTimed(engine,event,[&]{return calls++==0 ? UINT32_MAX-5 : uint32_t(10);},
        [&](seed::QueuedTakeAck a){ack=a;return true;})==seed::QueuedTakeOwner::Result::Acked);
    assert(ack.result==R::Incomplete && ack.epoch==1 && ack.kind==event.kind && ack.serviceMicros==16 && calls==2);
    assert(owner.serviceTimed(engine,event,[&]{++calls;return uint32_t(0);},
        [](seed::QueuedTakeAck){assert(false);return false;})==seed::QueuedTakeOwner::Result::Stale);
    assert(calls==2); // stale events do not time or enter engine
}
}
int main() {
    queueTiming();ioTiming();ownerTiming();
    std::puts("Take diagnostics: wrap-safe owner/roundtrip/SD clocks, stale/pending/max/saturation and heap snapshots passed.");
}

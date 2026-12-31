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
void liveTiming() {
    using L=seed::LiveTakeUi::Code;
    using O=seed::LiveTakeOwner::Result;
    seed::LiveInspectDiag diag{};
    seed::LiveTakeUi ui;
    seed::LiveTakeOwner owner;
    seed::Terminal engine(seed::Sampler::wavRate);
    E event{};
    seed::LiveTakeAck ack{};
    unsigned clocks=0;
    uint32_t first=0,last=0,enqueueAt=0,consumeAt=0;
    auto submit=[&](const char* text,bool accepted=true) {
        return ui.submit(text,[&](const E& e) {
            event=e;diag.attempt(e,accepted,enqueueAt);return accepted;
        });
    };
    auto service=[&] {
        clocks=0;
        assert(owner.serviceTimed(engine,event,[&]{return clocks++==0?first:last;},
            [&](seed::LiveTakeAck value){ack=value;return true;})==O::Acked);
        assert(clocks==2);
    };
    auto collect=[&](const seed::LiveTakeAck& value) {
        seed::Sampler::TakeEnvelope envelope{};seed::LiveCutInfo cut{};
        const bool wasActive=ui.active();
        const auto code=ui.collect(value,envelope,cut);
        const bool released=wasActive&&!ui.active();
        diag.acknowledge(value,released,consumeAt);
        return code;
    };
    E ram=E::take(1);ram.kind=E::Kind::TakeExport;
    diag.attempt(ram,true,1);
    assert(!diag.queue.sent);
    enqueueAt=UINT32_MAX-10;
    assert(submit("sample live view",false)==L::Full && diag.queue.full==1);
    assert(submit("sample live view")==L::Queued && diag.queue.pendingAge(4)==15);
    first=UINT32_MAX-5;last=7;consumeAt=17;
    service();
    assert(ack.result==R::Incomplete && ack.serviceMicros==13);
    auto wrong=ack;wrong.epoch++;
    assert(collect(wrong)==L::Stale && diag.queue.pendingEpoch==event.epoch && !diag.view.completed);
    wrong=ack;wrong.kind=E::Kind::TakeCutInspect;
    assert(collect(wrong)==L::Stale && !diag.cut.completed);
    assert(collect(ack)==L::Incomplete && diag.view.completed==1 && diag.view.ok==0 &&
           diag.view.lastUs==13 && diag.view.maxUs==13 && diag.rejected==1);
    assert(diag.queue.lastRoundtripUs==28 && diag.queue.stale==2);
    assert(owner.serviceTimed(engine,event,[&]{++clocks;return uint32_t(0);},
            [](seed::LiveTakeAck){return false;})==O::Stale && clocks==2);
    seed::Sampler sample;sample.record();
    for (unsigned i=0;i<seed::Sampler::size;++i) sample.capture(i%2 ? -0.2f : 0.3f);
    seed::TakeBuffer bytes{};
    assert(sample.writeTakeWav(bytes.data(),bytes.size()));
    assert(engine.importTake(bytes.data(),bytes.size())==R::Ok);
    enqueueAt=100; first=102;last=111;consumeAt=120;
    assert(submit("sample live cut 100 200 8")==L::Queued);
    service();wrong=ack;wrong.cut.flags=4;
    assert(collect(wrong)==L::Fault && !diag.cut.completed && diag.queue.pendingEpoch);
    assert(collect(ack)==L::CutReady && diag.cut.completed==1 && diag.cut.ok==1 &&
           diag.cut.lastUs==9 && diag.cut.maxUs==9 && diag.queue.lastRoundtripUs==20);
    enqueueAt=200;first=202;last=205;consumeAt=210;
    assert(submit("sample live view")==L::Queued);service();
    assert(collect(ack)==L::Ready && diag.view.completed==2 && diag.view.ok==1 &&
           diag.view.lastUs==3 && diag.view.maxUs==13 && diag.queue.maxRoundtripUs==28);
    assert(diag.queue.sent==3 && diag.queue.acked==3 && diag.queue.stale==3 &&
           diag.cut.completed==1 && diag.rejected==1);
    assert(collect(ack)==L::Stale && diag.view.completed==2);
    diag.cut.completed=diag.cut.ok=UINT32_MAX;
    enqueueAt=300;first=301;last=311;consumeAt=320;
    assert(submit("sample live cut 0 8192 0")==L::Queued);service();
    assert(collect(ack)==L::CutReady && diag.cut.completed==UINT32_MAX && diag.cut.ok==UINT32_MAX && diag.cut.maxUs==10);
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
    assert(io.measure(seed::TakeIoDiag::Action::Plan,[&]{return time++;},heap,[]{return S::Conflict;})==S::Conflict);
    assert(io.operations==3 && io.action==seed::TakeIoDiag::Action::Plan && !std::strcmp(seed::TakeIoDiag::label(io.result),"occupied"));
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
    queueTiming();liveTiming();ioTiming();ownerTiming();
    std::puts("Take diagnostics: wrap-safe RAM/live owner/roundtrip/SD clocks, stale/pending/max/saturation and heap snapshots passed.");
}

#include "../firmware/src/native_fifo.h"
#include "../firmware/src/take_slots.h"
#include "../firmware/src/library.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {
using Event = seed::NativeEvent;
using Queue = seed::NativeQueue<4>;
using Slots = seed::TakeSlots;
using Code = Slots::Code;
using R = seed::TakeStorage::Result;
constexpr unsigned rate = seed::Sampler::wavRate;

template<typename F>
void until(F&& predicate) {
    const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds(15);
    while (!predicate()) {
        assert(std::chrono::steady_clock::now()<deadline);
        std::this_thread::yield();
    }
}

Event sequence(unsigned i) {
    if (i%4 == 0) {
        Event event{};
        char text[64];
        std::snprintf(text,sizeof text,"event %u",i);
        assert(Event::console(event,text));
        return event;
    }
    if (i%4 == 1) return Event::session(Event::Kind::Save);
    if (i%4 == 2) return Event::session(Event::Kind::Load);
    return Event::take(i+1);
}

void ringStress() {
    Queue queue;
    Event event{};
    assert(queue.empty() && !queue.pop(event));
    for (unsigned i=0;i<4;++i) assert(queue.push(sequence(i)));
    assert(!queue.push(sequence(4)));
    constexpr unsigned total=100000;
    std::thread consumer([&] {
        for (unsigned i=0;i<total;++i) {
            Event received{};
            until([&]{ return queue.pop(received); });
            const auto expected=sequence(i);
            assert(received.kind==expected.kind && received.epoch==expected.epoch &&
                   !std::strcmp(received.line,expected.line));
        }
        assert(queue.empty());
    });
    for (unsigned i=4;i<total;++i) until([&]{ return queue.push(sequence(i)); });
    consumer.join();
    std::printf("Native queue: %u mixed events in exact FIFO order, capacity four, %zu bytes.\n",total,sizeof queue);
}

Slots::Buffer fixture(unsigned variant) {
    seed::Sampler sampler;
    sampler.record();
    for (unsigned i=0;i<seed::Sampler::size;++i)
        sampler.capture((i+variant)%64<32 ? 0.25f : -0.5f);
    Slots::Buffer bytes{};
    assert(sampler.writeTakeWav(bytes.data(),bytes.size()));
    return bytes;
}
Slots::Buffer reversed(Slots::Buffer bytes) {
    for (unsigned i=0;i<seed::Sampler::size/2;++i) {
        const unsigned a=44+2*i,b=44+2*(seed::Sampler::size-1-i);
        std::swap(bytes[a],bytes[b]);
        std::swap(bytes[a+1],bytes[b+1]);
    }
    return bytes;
}
class Bank final : public seed::TakeSlotBank {
public:
    const std::thread::id ui=std::this_thread::get_id();
    Slots::Buffer source=fixture(0), saved{};
    bool present=false;
    unsigned reads=0,writes=0;
    R read(unsigned slot,Slots::Buffer& bytes) override {
        assert(std::this_thread::get_id()==ui && slot==1);
        ++reads; bytes=source; return R::Ok;
    }
    R write(unsigned slot,const Slots::Buffer& bytes) override {
        assert(std::this_thread::get_id()==ui && slot==2);
        ++writes;
        if (present) return R::Conflict;
        saved=bytes; present=true; return R::Ok;
    }
};

void mixedOwnerStress() {
    Queue queue;
    Bank bank;
    Slots::Buffer transfer{};
    Slots slots(transfer,bank);
    seed::Session session;
    seed::Hotkeys keys;
    std::atomic<unsigned> credits{0}, completed{0}, sessionAck{0};
    std::atomic<bool> stop{false};
    unsigned serviced=0,stale=0,sessionOps=0,consoleOps=0;
    std::thread audio([&] {
        seed::Terminal engine(rate);
        seed::Player player;
        for (;;) {
            if (credits.load(std::memory_order_acquire)) {
                Event event{};
                assert(queue.pop(event));
                if (event.kind==Event::Kind::Take) {
                    if (slots.service(engine,{event.epoch})) ++serviced;
                    else ++stale;
                } else if (event.isSession()) {
                    assert(sessionAck.load(std::memory_order_relaxed)==0);
                    const bool success=event.serviceSession(engine,session,player);
                    sessionAck.store(success?1u:2u,std::memory_order_release);
                    ++sessionOps;
                } else {
                    player.submit(engine,event.line);
                    ++consoleOps;
                }
                int16_t block[256]{};
                player.prepare(engine);
                player.render(engine,block);
                credits.fetch_sub(1,std::memory_order_release);
                completed.fetch_add(1,std::memory_order_release);
            } else if (stop.load(std::memory_order_acquire)) return;
            else std::this_thread::yield();
        }
    });
    unsigned observed=0;
    const auto grant=[&](unsigned n) {
        assert(credits.load(std::memory_order_acquire)==0);
        credits.store(n,std::memory_order_release);
        observed+=n;
        until([&]{ return completed.load(std::memory_order_acquire)==observed; });
    };
    auto enqueue=[&](Slots::Ticket ticket) noexcept { return queue.push(Event::take(ticket.epoch)); };
    auto submit=[&](const char* text) { return slots.submit(text,enqueue); };
    auto console=[&](const char* text) {
        Event event{}; assert(Event::console(event,text)); assert(queue.push(event));
    };
    auto acknowledge=[&] {
        assert(sessionAck.load(std::memory_order_acquire)==1);
        sessionAck.store(0,std::memory_order_release);
    };
    constexpr unsigned rounds=300;
    for (unsigned i=0;i<rounds;++i) {
        bank.source=fixture(i);
        bank.present=false;
        session.packKeys(keys);
        console("stop"); console("clear"); console("stop");
        assert(queue.push(Event::session(Event::Kind::Save)));
        assert(submit("sample load 1").code==Code::QueueFull);
        assert(submit("sample retry").code==Code::QueueFull);
        grant(1);
        assert(submit("sample retry").code==Code::Queued);
        grant(4);
        assert(slots.poll().code==Code::Loaded);
        acknowledge();
        assert(session.size>0 && session.size<=seed::Session::capacity);
        const auto savedSession=session;
        console("sample reverse");
        assert(submit("sample save 2").code==Code::Queued);
        assert(queue.push(Event::session(Event::Kind::Load)));
        grant(3);
        assert(slots.poll().code==Code::Saved && bank.present && bank.saved==reversed(bank.source));
        acknowledge();
        assert(session.size==savedSession.size && !std::memcmp(session.bytes,savedSession.bytes,session.size));

        // Cancel the earlier ticket before permitting owner claim, poll
        // its ACK, and queue a fresh request behind the still-pending stale event.
        assert(submit("sample load 1").code==Code::Queued);
        assert(submit("sample cancel").code==Code::CancelPending);
        assert(slots.poll().code==Code::Cancelled);
        assert(submit("sample load 1").code==Code::Queued);
        grant(2);
        assert(slots.poll().code==Code::Loaded);
    }
    stop.store(true,std::memory_order_release);
    audio.join();
    assert(serviced==rounds*3 && stale==rounds && sessionOps==rounds*2 && consoleOps==rounds*4);
    assert(bank.reads==rounds*3 && bank.writes==rounds);
    assert(observed==rounds*10 && queue.empty());
    std::printf("Mixed UI/owner: %u events, %u take services, %u stale cancellations, %u session ACKs; storage UI only.\n",
                observed,serviced,stale,sessionOps);
}
}
int main() { ringStress(); mixedOwnerStress(); }

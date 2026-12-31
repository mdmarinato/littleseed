#pragma once
#include "../firmware/src/take_mailbox.h"

// Host CLI adapter: file I/O is done before enqueue or after collection.
// The single-thread CLI drives the same ordered owner handoff synchronously;
// a device UI would enqueue the ticket and return to its loop instead.
namespace take_transfer {
inline bool execute(seed::Terminal& engine, seed::TakeMailbox::Operation operation,
                    seed::TakeMailbox::Buffer& bytes) {
    using Mail = seed::TakeMailbox;
    Mail mail;
    Mail::Ticket queued;
    const auto offer = mail.submit(operation, bytes, [&](Mail::Ticket ticket) noexcept {
        queued = ticket;
        return true;
    });
    if (offer.state != Mail::Admission::Accepted || !mail.service(engine, queued)) return false;
    const auto receipt = mail.collect(offer.ticket);
    return receipt.state == Mail::Completion::Completed && receipt.result == seed::Terminal::TakeResult::Ok;
}
} // namespace take_transfer

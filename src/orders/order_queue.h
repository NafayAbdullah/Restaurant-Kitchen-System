#pragma once

#include "common/constants.h"
#include "common/messages.h"
#include "synchronization/mutex_utils.h"
#include "synchronization/semaphore_utils.h"
#include <array>

namespace b3 {

// Bounded 10-slot circular buffer shared between input_reader_thread and sender_thread.
// Uses two counting semaphores (empty_slots, full_slots) and a POSIX mutex.
class BoundedOrderQueue {
public:
    BoundedOrderQueue();

    // Producer: waits for an empty slot, locks mutex, inserts order, signals full slot.
    // Returns false if queue was closed during shutdown.
    bool push(const OrderMessage& order);

    // Consumer: waits for a full slot, locks mutex, removes order, signals empty slot.
    // Returns false if queue was closed and empty.
    bool pop(OrderMessage& out_order);

    // Wakes any blocked producer/consumer threads cleanly during SIGINT shutdown.
    void close();

    int size() const;
    int availableSlots() const;

private:
    std::array<OrderMessage, ORDER_BUFFER_SLOTS> buffer_{};
    int head_ = 0;
    int tail_ = 0;
    int count_ = 0;
    bool closed_ = false;

    mutable PosixMutex mutex_;
    PosixSemaphore empty_slots_;
    PosixSemaphore full_slots_;
};

} // namespace b3

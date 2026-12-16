#include "orders/order_queue.h"

namespace b3 {

BoundedOrderQueue::BoundedOrderQueue()
    : empty_slots_(ORDER_BUFFER_SLOTS), full_slots_(0) {}

bool BoundedOrderQueue::push(const OrderMessage& order) {
    if (!empty_slots_.wait()) {
        return false;
    }

    {
        MutexGuard guard(mutex_);
        if (closed_) {
            empty_slots_.post();
            return false;
        }
        buffer_[tail_] = order;
        tail_ = (tail_ + 1) % ORDER_BUFFER_SLOTS;
        ++count_;
    }

    full_slots_.post();
    return true;
}

bool BoundedOrderQueue::pop(OrderMessage& out_order) {
    if (!full_slots_.wait()) {
        return false;
    }

    {
        MutexGuard guard(mutex_);
        if (closed_ && count_ == 0) {
            full_slots_.post();
            return false;
        }
        out_order = buffer_[head_];
        head_ = (head_ + 1) % ORDER_BUFFER_SLOTS;
        --count_;
    }

    empty_slots_.post();
    return true;
}

void BoundedOrderQueue::close() {
    {
        MutexGuard guard(mutex_);
        closed_ = true;
    }
    // Wake up any waiting producer or consumer threads so they can exit.
    empty_slots_.post();
    full_slots_.post();
}

int BoundedOrderQueue::size() const {
    MutexGuard guard(mutex_);
    return count_;
}

int BoundedOrderQueue::availableSlots() const {
    return empty_slots_.value();
}

} // namespace b3

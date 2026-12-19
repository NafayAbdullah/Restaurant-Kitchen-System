#include "common/common_utils.h"
#include "common/constants.h"
#include "common/messages.h"
#include "orders/order_queue.h"
#include "synchronization/mutex_utils.h"
#include "synchronization/semaphore_utils.h"

#include <cassert>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <pthread.h>
#include <unistd.h>

namespace {

struct QueueTestArgs {
    b3::BoundedOrderQueue* q;
    int count;
};

void* producerFn(void* arg) {
    auto* a = static_cast<QueueTestArgs*>(arg);
    for (int i = 1; i <= a->count; ++i) {
        b3::OrderMessage m{};
        m.order_id = i;
        m.table_no = 1;
        m.terminal_id = 1;
        m.item_count = 1;
        m.items[0] = {1, 1, 950};
        assert(a->q->push(m));
    }
    return nullptr;
}

} // namespace

int main() {
    b3::ignoreSigpipe();

    // 1. Test bounded order buffer (10 slots) across threads
    b3::BoundedOrderQueue q;
    QueueTestArgs args{&q, 20};
    pthread_t prod{};
    pthread_create(&prod, nullptr, producerFn, &args);

    for (int i = 1; i <= 20; ++i) {
        b3::OrderMessage m{};
        assert(q.pop(m));
        assert(m.order_id == i);
    }
    pthread_join(prod, nullptr);
    std::cout << "[PASS] BoundedOrderQueue (10-slot semaphore + mutex) verified\n";

    // 2. Test writeWithSigintMasked over pipe + EPIPE detection
    int fds[2];
    assert(pipe(fds) == 0);
    b3::OrderMessage sample{};
    sample.order_id = 42;
    sample.table_no = 2;
    sample.terminal_id = 1;
    sample.item_count = 1;
    sample.items[0] = {1, 1, 950};
    assert(b3::writeWithSigintMasked(fds[1], &sample, sizeof(sample)) == 1);

    b3::OrderMessage received{};
    assert(b3::readExact(fds[0], &received, sizeof(received)) == 1);
    assert(received.order_id == 42);

    // Close reader and verify write returns -1 with EPIPE instead of crashing
    close(fds[0]);
    assert(b3::writeExact(fds[1], &sample, sizeof(sample)) == -1);
    assert(errno == EPIPE);
    close(fds[1]);
    std::cout << "[PASS] writeWithSigintMasked & EPIPE safety verified\n";

    return 0;
}

#pragma once

#include <semaphore.h>

namespace b3 {

// Simple POSIX counting semaphore wrapper (sem_init, sem_wait, sem_post, sem_getvalue).
class PosixSemaphore {
public:
    explicit PosixSemaphore(unsigned int initial_value);
    ~PosixSemaphore();

    PosixSemaphore(const PosixSemaphore&) = delete;
    PosixSemaphore& operator=(const PosixSemaphore&) = delete;

    // Decrements semaphore; retries automatically if interrupted by a signal (EINTR).
    // Returns false only if a non-EINTR error occurs.
    bool wait();

    // Non-blocking trywait; returns true if acquired, false if zero.
    bool tryWait();

    // Increments semaphore and wakes a waiting thread.
    void post();

    // Reads current semaphore value for live monitoring in the GUI.
    int value() const;

private:
    mutable sem_t sem_{};
};

} // namespace b3

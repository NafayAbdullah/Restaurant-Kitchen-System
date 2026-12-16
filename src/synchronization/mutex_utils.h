#pragma once

#include <pthread.h>

namespace b3 {

// Simple POSIX pthread_mutex_t wrapper so BSCS students can clearly see
// pthread_mutex_init, pthread_mutex_lock, pthread_mutex_unlock, and destroy.
class PosixMutex {
public:
    PosixMutex();
    ~PosixMutex();

    PosixMutex(const PosixMutex&) = delete;
    PosixMutex& operator=(const PosixMutex&) = delete;

    void lock();
    void unlock();
    pthread_mutex_t* raw() { return &mutex_; }

private:
    pthread_mutex_t mutex_{};
};

// RAII lock guard for PosixMutex so locks are always released on scope exit.
class MutexGuard {
public:
    explicit MutexGuard(PosixMutex& m) : mutex_(m) { mutex_.lock(); }
    ~MutexGuard() { mutex_.unlock(); }

    MutexGuard(const MutexGuard&) = delete;
    MutexGuard& operator=(const MutexGuard&) = delete;

private:
    PosixMutex& mutex_;
};

} // namespace b3

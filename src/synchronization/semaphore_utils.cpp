#include "synchronization/semaphore_utils.h"

#include <cerrno>

namespace b3 {

PosixSemaphore::PosixSemaphore(unsigned int initial_value) {
    // pshared = 0: shared across threads of the current process
    sem_init(&sem_, 0, initial_value);
}

PosixSemaphore::~PosixSemaphore() {
    sem_destroy(&sem_);
}

bool PosixSemaphore::wait() {
    while (sem_wait(&sem_) != 0) {
        if (errno == EINTR) {
            continue;
        }
        return false;
    }
    return true;
}

bool PosixSemaphore::tryWait() {
    return sem_trywait(&sem_) == 0;
}

void PosixSemaphore::post() {
    sem_post(&sem_);
}

int PosixSemaphore::value() const {
    int val = 0;
    sem_getvalue(&sem_, &val);
    return val;
}

} // namespace b3

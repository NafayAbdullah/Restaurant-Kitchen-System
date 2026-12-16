#include "synchronization/mutex_utils.h"

namespace b3 {

PosixMutex::PosixMutex() {
    pthread_mutex_init(&mutex_, nullptr);
}

PosixMutex::~PosixMutex() {
    pthread_mutex_destroy(&mutex_);
}

void PosixMutex::lock() {
    pthread_mutex_lock(&mutex_);
}

void PosixMutex::unlock() {
    pthread_mutex_unlock(&mutex_);
}

} // namespace b3

// A piece the WASI C++ library leaves out: destructors of thread_local objects.
#include <pthread.h>

#include <cstdlib>

namespace {

struct AtExit {
    void (*destroy)(void*);
    void* object;
    AtExit* next;
};

pthread_key_t gKey;
pthread_once_t gOnce = PTHREAD_ONCE_INIT;

// Newest first. A destructor may register more: pthreads then calls again.
void runAll(void* list) {
    for (auto* e = static_cast<AtExit*>(list); e;) {
        AtExit* next = e->next;
        e->destroy(e->object);
        std::free(e);
        e = next;
    }
}

}  // namespace

extern "C" int __cxa_thread_atexit(void (*destroy)(void*), void* object, void*) {
    pthread_once(&gOnce, [] { pthread_key_create(&gKey, runAll); });
    auto* e = static_cast<AtExit*>(std::malloc(sizeof(AtExit)));
    if (!e) return -1;
    *e = {destroy, object, static_cast<AtExit*>(pthread_getspecific(gKey))};
    return pthread_setspecific(gKey, e);
}

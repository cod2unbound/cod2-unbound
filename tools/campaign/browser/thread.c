/* The VM owns startup and script ticks. Only the client touches the GL
   context. As on the native host, movement, VM and presentation take turns
   on one level, with the frozen frame published after the tick returns. */
#include "probe.h"
#include "live.h"
#include <pthread.h>

static struct {
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    pthread_t thread;
    enum { VM_IDLE, VM_START, VM_TICK, VM_STOP } request;
    const char *script;
    SpContact contact;
    SpMission *mission;
    SpHost *host;
    int result;
} vm = {.mutex = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER};

static void *Worker(void *unused)
{
    pthread_mutex_lock(&vm.mutex);
    for (;;) {
        while (vm.request == VM_IDLE)
            pthread_cond_wait(&vm.changed, &vm.mutex);
        if (vm.request == VM_STOP) break;
        if (vm.request == VM_START)
            vm.mission = SpMissionStart(vm.script, vm.contact);
        else
            vm.result = SpMissionTick(vm.host);
        vm.request = VM_IDLE;
        pthread_cond_signal(&vm.changed);
    }
    pthread_mutex_unlock(&vm.mutex);
    return NULL;
}

static void Dispatch(int request)
{
    pthread_mutex_lock(&vm.mutex);
    vm.request = request;
    pthread_cond_signal(&vm.changed);
    while (vm.request != VM_IDLE && request != VM_STOP)
        pthread_cond_wait(&vm.changed, &vm.mutex);
    pthread_mutex_unlock(&vm.mutex);
}

SpMission *SpThreadStart(const char *script, SpContact contact)
{
    vm.script = script;
    vm.contact = contact;
    if (pthread_create(&vm.thread, NULL, Worker, NULL)) return NULL;
    Dispatch(VM_START);
    return vm.mission;
}

int SpThreadTick(SpHost *host)
{
    vm.host = host;
    Dispatch(VM_TICK);
    return vm.result;
}

void SpThreadFinish(void)
{
    Dispatch(VM_STOP);
    pthread_join(vm.thread, NULL);
    SpMissionFinish();
}

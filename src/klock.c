#include <pthread.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include "klock.h"

static pthread_mutex_t g_klock = PTHREAD_MUTEX_INITIALIZER;

#define LOCKED(T, call)                       \
    do {                                      \
        pthread_mutex_lock(&g_klock);         \
        T r_ = (call);                        \
        pthread_mutex_unlock(&g_klock);       \
        return r_;                            \
    } while (0)

int kx_mdbg_copyout(pid_t pid, intptr_t addr, void *buf, size_t len) {
    LOCKED(int, mdbg_copyout(pid, addr, buf, len));
}

int kx_mdbg_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len) {
    LOCKED(int, mdbg_copyin(pid, buf, addr, len));
}

int kx_proc_copyout(pid_t pid, intptr_t addr, void *buf, size_t len) {
    LOCKED(int, kernel_proc_copyout(pid, addr, buf, len));
}

int kx_proc_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len) {
    LOCKED(int, kernel_proc_copyin(pid, buf, addr, len));
}

int kx_get_vmem_protection(pid_t pid, intptr_t addr, size_t len) {
    LOCKED(int, kernel_get_vmem_protection(pid, addr, len));
}

int kx_mprotect(pid_t pid, intptr_t addr, size_t len, int prot) {
    LOCKED(int, kernel_mprotect(pid, addr, len, prot));
}

int kx_dynlib_handle(pid_t pid, const char *basename, uint32_t *handle) {
    LOCKED(int, kernel_dynlib_handle(pid, basename, handle));
}

intptr_t kx_dynlib_dlsym(pid_t pid, uint32_t handle, const char *sym) {
    LOCKED(intptr_t, kernel_dynlib_dlsym(pid, handle, sym));
}

void klock_hold(void) {
    pthread_mutex_lock(&g_klock);
}

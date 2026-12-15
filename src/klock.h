#pragma once

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

int kx_mdbg_copyout(pid_t pid, intptr_t addr, void *buf, size_t len);
int kx_mdbg_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len);
int kx_proc_copyout(pid_t pid, intptr_t addr, void *buf, size_t len);
int kx_proc_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len);
int kx_get_vmem_protection(pid_t pid, intptr_t addr, size_t len);
int kx_mprotect(pid_t pid, intptr_t addr, size_t len, int prot);
void klock_hold(void);

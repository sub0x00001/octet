#ifndef STUB_MDBG_H
#define STUB_MDBG_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
int mdbg_copyout(pid_t pid, intptr_t from, void *to, size_t n);
#endif

/* Just enough of the console's headers to build src/haptics.c on the PC (tests/test_rings.c). */
#ifndef STUB_SYSCTL_H
#define STUB_SYSCTL_H
#include <stddef.h>
#define CTL_KERN 1
#define KERN_PROC 14
#define KERN_PROC_VMMAP 32
int sysctl(const int *mib, unsigned n, void *out, size_t *len, const void *in, size_t in_len);
#endif

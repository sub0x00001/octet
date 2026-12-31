#ifndef STUB_USER_H
#define STUB_USER_H
#include <stdint.h>
#define KVME_PROT_READ 1
struct kinfo_vmentry { int kve_structsize; int kve_protection; uint64_t kve_start, kve_end; };
#endif

// BitPrism16 — Android 10–15 SELinux W^X-Safe libco Implementation
// Upstream libco/aarch64.c puts machine code in .rodata and calls mprotect(..., PROT_EXEC),
// which triggers SEGV_ACCERR under Android SELinux W^X policies.
// Here we emit co_swap_function directly into the executable .text section on aarch64.

#if defined(__aarch64__)

#define LIBCO_C
#include "libco.h"

#include <stdint.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

static _Thread_local uintptr_t co_active_buffer[64];
static _Thread_local cothread_t co_active_handle = 0;

extern void bitprism_co_swap_aarch64(cothread_t target, cothread_t current);

__asm__(
    ".text\n"
    ".align 4\n"
    ".global bitprism_co_swap_aarch64\n"
    ".hidden bitprism_co_swap_aarch64\n"
    ".type bitprism_co_swap_aarch64, %function\n"
    "bitprism_co_swap_aarch64:\n"
    "  stp x19, x20, [x1, #0]\n"
    "  stp x21, x22, [x1, #16]\n"
    "  stp x23, x24, [x1, #32]\n"
    "  stp x25, x26, [x1, #48]\n"
    "  stp x27, x28, [x1, #64]\n"
    "  stp x29, x30, [x1, #80]\n"
    "  mov x16, sp\n"
    "  str x16, [x1, #96]\n"
    "  stp d8,  d9,  [x1, #104]\n"
    "  stp d10, d11, [x1, #120]\n"
    "  stp d12, d13, [x1, #136]\n"
    "  stp d14, d15, [x1, #152]\n"
    "  ldp x19, x20, [x0, #0]\n"
    "  ldp x21, x22, [x0, #16]\n"
    "  ldp x23, x24, [x0, #32]\n"
    "  ldp x25, x26, [x0, #48]\n"
    "  ldp x27, x28, [x0, #64]\n"
    "  ldp x29, x30, [x0, #80]\n"
    "  ldr x16, [x0, #96]\n"
    "  mov sp, x16\n"
    "  ldp d8,  d9,  [x0, #104]\n"
    "  ldp d10, d11, [x0, #120]\n"
    "  ldp d12, d13, [x0, #136]\n"
    "  ldp d14, d15, [x0, #152]\n"
    "  br x30\n"
    ".size bitprism_co_swap_aarch64, .-bitprism_co_swap_aarch64\n"
);

cothread_t co_active(void) {
    if (!co_active_handle) {
        co_active_handle = (cothread_t)co_active_buffer;
    }
    return co_active_handle;
}

cothread_t co_derive(void* memory, unsigned int size, void (*entrypoint)(void)) {
    if (!co_active_handle) {
        co_active_handle = (cothread_t)co_active_buffer;
    }
    uintptr_t* handle = (uintptr_t*)memory;
    if (handle) {
        unsigned int offset = (size & ~15u);
        uintptr_t stack_top = (uintptr_t)((unsigned char*)handle + offset);
        handle[10] = stack_top;              /* x29: frame pointer */
        handle[11] = (uintptr_t)entrypoint;  /* x30: entrypoint PC */
        handle[12] = stack_top;              /* sp:  16-byte aligned stack pointer */
    }
    return (cothread_t)handle;
}

cothread_t co_create(unsigned int size, void (*entrypoint)(void)) {
    void* memory = malloc(size);
    if (!memory) return (cothread_t)0;
    return co_derive(memory, size, entrypoint);
}

void co_delete(cothread_t handle) {
    free(handle);
}

void co_switch(cothread_t handle) {
    cothread_t previous = co_active_handle;
    co_active_handle = handle;
    bitprism_co_swap_aarch64(handle, previous);
}

int co_serializable(void) {
    return 1;
}

#ifdef __cplusplus
}
#endif

#else
// Non-ARM64 hosts (Windows x64 Fibers / Linux x86_64): delegate cleanly to upstream libco.
#include "../../third_party/bsnes-hd/libco/libco.c"
#endif

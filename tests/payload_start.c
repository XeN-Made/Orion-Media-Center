// ORION Media Center - Runs the helper programs' start-up code on a PC with a pretended console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// usage: payload_start <firmware>...   as hexadecimal digits: 1442 for 14.42
//
// Linked with the crt1.o the programs in payload/ are (tests/test_payload_start.py), whose
// check of the firmware runs here as it is. All it asks of a console are system calls, and
// those come to answer(): it says which firmware it is and refuses to read the kernel. One line
// for each firmware: "14.42 starts" when the start-up code goes on to the kernel, else
// "14.60 ends 78: " and what it wrote before it ended.

#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

typedef struct payload_args
{
    int (*sys_dynlib_dlsym)(int handle, const char *name, void *address);
    int *rwpipe;
    int *rwpair;
    long kpipe_addr;
    long kdata_base_addr;
    int *payloadout;
} payload_args_t;

int __crt_syscall_init(payload_args_t *args);
int __kernel_init(payload_args_t *args);
int payload_main(void);
long answer(long number, long first, long second, long third);

// The start-up code wants a program to start; it does not get that far here.
int payload_main(void)
{
    return 0;
}

enum
{
    CALL_EXIT = 1,
    CALL_WRITE = 4,
    CALL_OPEN = 5,
    CALL_CLOSE = 6,
    CALL_CLOCK_GETTIME = 232,
    CALL_MODULE_PARAMETERS = 649,
    A_FILE = 9,
};

static unsigned char module[64]; // a system module's parameters: the firmware is in them
static int kernel_calls;
static int ended;
static jmp_buf out;
static char written[256];
static char path[256];

long answer(long number, long first, long second, long third)
{
    switch (number)
    {
    case CALL_MODULE_PARAMETERS:
        *(void **)third = module;
        return 0;
    case CALL_CLOCK_GETTIME:
        ((long *)second)[0] = 1798381537;
        return 0;
    case CALL_OPEN:
        snprintf(path, sizeof(path), "%s", (const char *)first);
        return A_FILE;
    case CALL_WRITE:
        if (first == A_FILE)
            snprintf(written, sizeof(written), "%.*s", (int)third, (const char *)second);
        return third;
    case CALL_CLOSE:
        return 0;
    case CALL_EXIT:
        ended = (int)first;
        longjmp(out, 1);
    default:
        ++kernel_calls;
        return -1;
    }
}

// Where the start-up code's system calls arrive: the number in rax, the arguments as a kernel
// takes them.
__asm__(".text\n"
        ".globl entry\n"
        "entry:\n"
        "  mov %rdx, %rcx\n"
        "  mov %rsi, %rdx\n"
        "  mov %rdi, %rsi\n"
        "  mov %rax, %rdi\n"
        "  push %rbp\n"
        "  mov %rsp, %rbp\n"
        "  and $-16, %rsp\n"
        "  call answer\n"
        "  leave\n"
        "  ret\n");
extern char entry[];

// The console's getpid(): the start-up code makes its calls by the system call instruction in
// it, ten bytes from its beginning.
static unsigned char *getpid_there;

static int find(int handle, const char *name, void *address)
{
    (void)handle;
    if (strcmp(name, "sceKernelDlsym") == 0)
        *(void **)address = (void *)find;
    else if (strcmp(name, "getpid") == 0)
        *(void **)address = getpid_there;
    else
        return -1;
    return 0;
}

int main(int count, char **firmwares)
{
    getpid_there =
        mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (getpid_there == MAP_FAILED)
        return 2;
    const uint64_t to = (uint64_t)entry;
    memcpy(getpid_there + 10, "\x49\xbb", 2); // mov r11, entry
    memcpy(getpid_there + 12, &to, sizeof(to));
    memcpy(getpid_there + 20, "\x41\xff\xe3", 3); // jmp r11
    for (int i = 1; i < count; ++i)
    {
        static int pipe[2] = {3, 4};
        static int pair[2] = {5, 6};
        static int result;
        static payload_args_t args = {find, pipe, pair, 0x1000, 0x2000, &result};
        const uint16_t version = (uint16_t)strtoul(firmwares[i], NULL, 16);
        memcpy(module + 0x16, &version, sizeof(version));
        kernel_calls = 0;
        ended = 0;
        written[0] = path[0] = '\0';
        printf("%x.%02x ", version >> 8, version & 0xff);
        if (setjmp(out) == 0)
        {
            if (__crt_syscall_init(&args) != 0)
                return 2;
            __kernel_init(&args);
            printf(kernel_calls > 0 ? "starts\n" : "returns\n");
        }
        else
            printf("ends %d: %s: %s", ended, path, written);
    }
    return 0;
}

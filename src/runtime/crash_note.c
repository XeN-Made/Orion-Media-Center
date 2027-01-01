// ORION Media Center - Where a crash happened, written down before the app goes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The console says that an app crashed and not where, and keeps nothing that
// a player could send. This writes /data/orion/crash.txt: the signal, the
// memory in use, and the places in ORION's own code that the stack holds, as
// offsets that llvm-symbolizer knows in the build's llvm-pie.elf:
//
//   llvm-symbolizer --obj=build/llvm-pie.elf 0x12345
//
// Then the crash goes on as it would have. In a handler nothing may allocate
// or lock, so numbers and lines are put together here by hand.

#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>

extern const char hui_text_start[];
extern const char hui_text_end[];
void hui_heap_stats(size_t *live_bytes, size_t *peak_bytes, size_t *blocks, size_t *failures);
void hui_crash_note_arm(const char *version);

static char note_version[32];
static char note_stack[64 * 1024] __attribute__((aligned(16)));

static void say(int file, const char *text)
{
    (void)!write(file, text, strlen(text));
}

static void say_number(int file, const char *before, uint64_t value, unsigned base)
{
    char digits[24];
    size_t at = sizeof(digits);
    digits[--at] = '\0';
    do
    {
        digits[--at] = "0123456789abcdef"[value % base];
        value /= base;
    } while (value != 0);
    say(file, before);
    say(file, digits + at);
}

static int in_text(uintptr_t address)
{
    return address >= (uintptr_t)hui_text_start && address < (uintptr_t)hui_text_end;
}

// Where the processor was. The console puts more before it than FreeBSD's
// header says (48 bytes, as the PS4 did), so it is looked for: a code segment
// of a program's and a stack that can be one. Null when none is found.
static const mcontext_t *registers(const void *context)
{
    for (size_t at = offsetof(ucontext_t, uc_mcontext); at <= 0x80; at += 16)
    {
        const mcontext_t *seen = (const mcontext_t *)((const char *)context + at);
        const uint64_t segment = (uint64_t)seen->mc_cs;
        if ((segment & 3) == 3 && segment < 0x100 && seen->mc_rsp > 0x10000 &&
            (seen->mc_rsp & 7) == 0)
            return seen;
    }
    return NULL;
}

static void note_crash(int number, siginfo_t *info, void *context)
{
    const mcontext_t *at = registers(context);
    const int file = open("/data/orion/crash.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (file >= 0)
    {
        size_t live = 0;
        size_t peak = 0;
        size_t blocks = 0;
        size_t failures = 0;
        hui_heap_stats(&live, &peak, &blocks, &failures);
        say(file, "ORION ");
        say(file, note_version);
        say_number(file, "\nsignal ", (uint64_t)number, 10);
        say_number(file, " at 0x", (uint64_t)(uintptr_t)info->si_addr, 16);
        say_number(file, "\nheap live ", live, 10);
        say_number(file, " peak ", peak, 10);
        say_number(file, " blocks ", blocks, 10);
        say_number(file, " refused ", failures, 10);
        // On the disk before the stack is read: it may end sooner than this.
        (void)fsync(file);
        if (at != NULL)
        {
            const uintptr_t code = (uintptr_t)at->mc_rip;
            const int own = in_text(code);
            say_number(file, own ? "\ncode 0x" : "\ncode of the system 0x",
                       own ? code - (uintptr_t)hui_text_start : code, 16);
            say(file, "\nstack");
            const uintptr_t *stack = (const uintptr_t *)(uintptr_t)at->mc_rsp;
            int found = 0;
            for (size_t i = 0; i < 4096 && found < 60; ++i)
            {
                if (!in_text(stack[i]))
                    continue;
                say_number(file, " 0x", stack[i] - (uintptr_t)hui_text_start, 16);
                ++found;
            }
        }
        say(file, "\n");
        (void)fsync(file);
        close(file);
    }
    // The handler is gone (SA_RESETHAND): what failed fails again, for the
    // system to see. A signal that was sent is sent once more.
    if (number == SIGABRT)
        raise(number);
}

void hui_crash_note_arm(const char *version)
{
    // A copy: the note may be written when the caller's is gone.
    strncpy(note_version, version, sizeof(note_version) - 1);
    // A stack that ran out has no room for a handler: the main thread's own.
    stack_t other;
    memset(&other, 0, sizeof(other));
    other.ss_sp = note_stack;
    other.ss_size = sizeof(note_stack);
    (void)sigaltstack(&other, NULL);
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = note_crash;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | (int)SA_RESETHAND;
    sigemptyset(&action.sa_mask);
    static const int numbers[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};
    for (size_t i = 0; i < sizeof(numbers) / sizeof(numbers[0]); ++i)
        (void)sigaction(numbers[i], &action, NULL);
}

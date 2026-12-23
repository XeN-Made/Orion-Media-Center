// ORION Media Center - Fuzz program: the SMB share's message handler, fed whole conversations.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The server's source is taken in whole, with every file-system call it
// makes checked on the way: one that leaves the shared folder aborts, so the
// fuzzer reports an escape as it reports a crash. An input is a conversation:
// a byte of flags (1: signed in already, 2: a read-only share), then
// messages, each with its length in two bytes before it
// (tests/fuzz/smb_seeds.py writes the ones a run starts from).

#define _DEFAULT_SOURCE
#define _XOPEN_SOURCE 700
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static char g_base[200];
static char g_root[220];

static int inside(const char *path)
{
    const size_t n = strlen(g_root);
    return strncmp(path, g_root, n) == 0 && (path[n] == 0 || path[n] == '/');
}

// An ancestor of the share: what a look for a missing folder may reach when
// the share itself is gone.
static int above(const char *path)
{
    const size_t n = strlen(path);
    return n <= strlen(g_root) && strncmp(g_root, path, n) == 0 &&
           (g_root[n] == '/' || g_root[n] == 0);
}

static void escaped(const char *call, const char *path)
{
    fprintf(stderr, "ESCAPE: %s(\"%s\") leaves the share %s\n", call, path, g_root);
    abort();
}

static void must_be_inside(const char *call, const char *path)
{
    const size_t n = strlen(path);
    if (!inside(path) || strstr(path, "/../") != NULL ||
        (n >= 3 && strcmp(path + n - 3, "/..") == 0))
        escaped(call, path);
}

static void may_look(const char *call, const char *path)
{
    if (!inside(path) && !above(path))
        escaped(call, path);
}

static int fz_open(const char *path, int flags, ...)
{
    int mode = 0;
    if (flags & O_CREAT)
    {
        va_list arguments;
        va_start(arguments, flags);
        mode = va_arg(arguments, int);
        va_end(arguments);
    }
    if (strcmp(path, "/dev/urandom") == 0)
        return -1; // the server's fallback is the same on every run
    must_be_inside("open", path);
    return open(path, flags, mode);
}

static DIR *fz_opendir(const char *path)
{
    may_look("opendir", path);
    return opendir(path);
}

static int fz_mkdir(const char *path, mode_t mode)
{
    must_be_inside("mkdir", path);
    return mkdir(path, mode);
}

static int fz_rmdir(const char *path)
{
    must_be_inside("rmdir", path);
    return rmdir(path);
}

static int fz_unlink(const char *path)
{
    must_be_inside("unlink", path);
    return unlink(path);
}

static int fz_rename(const char *from, const char *to)
{
    must_be_inside("rename from", from);
    must_be_inside("rename to", to);
    return rename(from, to);
}

static int fz_stat(const char *path, struct stat *info)
{
    may_look("stat", path);
    return stat(path, info);
}

static int fz_lstat(const char *path, struct stat *info)
{
    may_look("lstat", path);
    return lstat(path, info);
}

static int fz_statvfs(const char *path, struct statvfs *info)
{
    may_look("statvfs", path);
    return statvfs(path, info);
}

static int fz_utimes(const char *path, const struct timeval *times)
{
    must_be_inside("utimes", path);
    return utimes(path, times);
}

// The same moment on every run: an input must do the same thing twice.
static int fz_gettimeofday(struct timeval *now, void *zone)
{
    (void)zone;
    now->tv_sec = 1700000000;
    now->tv_usec = 0;
    return 0;
}

#define open(...) fz_open(__VA_ARGS__)
#define opendir(path) fz_opendir(path)
#define mkdir(path, mode) fz_mkdir(path, mode)
#define rmdir(path) fz_rmdir(path)
#define unlink(path) fz_unlink(path)
#define rename(from, to) fz_rename(from, to)
#define stat(path, info) fz_stat(path, info)
#define lstat(path, info) fz_lstat(path, info)
#define statvfs(path, info) fz_statvfs(path, info)
#define utimes(path, times) fz_utimes(path, times)
#define gettimeofday(now, zone) fz_gettimeofday(now, zone)
#define clock() ((clock_t)0)
#define send(fd, data, size, flags) ((ssize_t)(size))
#define usleep(microseconds) ((void)0)

#include "payload/smbshare/smb_server.c"

#undef open
#undef opendir
#undef mkdir
#undef rmdir
#undef unlink
#undef rename
#undef stat
#undef lstat
#undef statvfs
#undef utimes
#undef gettimeofday
#undef clock
#undef send
#undef usleep

static void write_file(const char *path, size_t size)
{
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    char block[256];
    for (size_t i = 0; i < sizeof(block); ++i)
        block[i] = (char)('a' + i % 26);
    for (size_t put = 0; put < size; put += sizeof(block))
    {
        if (write(fd, block, size - put < sizeof(block) ? size - put : sizeof(block)) < 0)
            break;
    }
    close(fd);
}

static int wipe_one(const char *path, const struct stat *info, int flag, struct FTW *where)
{
    (void)info;
    (void)flag;
    (void)where;
    remove(path);
    return 0;
}

// The share as every conversation finds it: a folder with a game in it, a
// file of notes, a hidden file and an empty folder.
static void reset_share(void)
{
    nftw(g_base, wipe_one, 16, FTW_DEPTH | FTW_PHYS);
    mkdir(g_base, 0700);
    mkdir(g_root, 0700);
    char path[320];
    snprintf(path, sizeof(path), "%s/Games", g_root);
    mkdir(path, 0700);
    snprintf(path, sizeof(path), "%s/Games/Moon Garden.bin", g_root);
    write_file(path, 5000);
    snprintf(path, sizeof(path), "%s/notes.txt", g_root);
    write_file(path, 300);
    snprintf(path, sizeof(path), "%s/.hidden", g_root);
    write_file(path, 10);
    snprintf(path, sizeof(path), "%s/Empty", g_root);
    mkdir(path, 0700);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (g_base[0] == 0)
    {
        // tools/fuzz.sh names a folder in memory for the run (ORION_FUZZ_DIR).
        const char *base = getenv("ORION_FUZZ_DIR");
        snprintf(g_base, sizeof(g_base), "%.150s/smb-%d",
                 base != NULL && *base != 0 ? base : "/tmp", (int)getpid());
        snprintf(g_root, sizeof(g_root), "%s/share", g_base);
    }
    if (size < 1)
        return 0;
    reset_share();
    smb_config_t config;
    memset(&config, 0, sizeof(config));
    config.port = 445;
    snprintf(config.computer, sizeof(config.computer), "PS5");
    smb_set_password(&config, "orion", "secret");
    smb_add_share(&config, "usb0", g_root);
    config.read_only = (data[0] & 2) != 0;
    const int signed_in = (data[0] & 1) != 0;
    conn_t *c = (conn_t *)calloc(1, sizeof(conn_t));
    c->handles = (handle_t *)calloc(MAX_HANDLES, sizeof(handle_t));
    for (int i = 0; i < MAX_HANDLES; ++i)
        c->handles[i].fd = -1;
    c->fd = -1;
    c->config = &config;
    snprintf(c->peer, sizeof(c->peer), "fuzz");
    buf_reserve(&c->out, MAX_IO + 4096);
    size_t at = 1;
    for (int messages = 0; at + 2 <= size && messages < 24; ++messages)
    {
        size_t n = data[at] | (size_t)data[at + 1] << 8;
        at += 2;
        if (n > size - at)
            n = size - at;
        // A block of exactly the message's size: a read past it is caught.
        uint8_t *copy = (uint8_t *)malloc(n > 0 ? n : 1);
        memcpy(copy, data + at, n);
        if (signed_in)
        {
            c->session_state = 2;
            c->session_id = 0x0101010101010101ull;
            if (c->dialect == 0)
                c->dialect = 0x0210;
        }
        const int more = handle_message(c, copy, n);
        free(copy);
        at += n;
        if (!more)
            break; // the server hangs up here
    }
    close_all(c, -1);
    free(c->handles);
    free(c->out.data);
    free(c);
    return 0;
}

// ORION Media Center - The single compilation unit for the vendored stb_image.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reason a picture failed for is each thread's own, as stb_image keeps it
// where the compiler has thread-local storage (the console's emulates it, for
// the graphics driver too): pictures are decoded on several threads at once.
//
// Large buffers come straight from the system. Decoding a 3840 x 2160
// home-screen picture holds about 70 MB at its peak (the file's data joined
// up, the inflated rows, the image), and the app's own heap is a fixed
// 128 MiB (src/runtime/app_heap.c) that also holds the fonts, the icons and
// the library: a second picture could fail there. Small allocations (icons)
// still use the heap.

#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#define HUI_STBI_BIG ((size_t)1 << 20)

// In front of every block: its size, and how much was mapped (0: from malloc).
// 16 bytes, so what follows keeps malloc's and mmap's alignment.
typedef struct hui_stbi_block
{
    size_t size;
    size_t mapped;
} hui_stbi_block;

// What is mapped now, and the most there was since hui_image_peak was asked.
static atomic_size_t hui_stbi_held, hui_stbi_peak;

static void hui_stbi_count(size_t mapped)
{
    const size_t held = atomic_fetch_add(&hui_stbi_held, mapped) + mapped;
    size_t peak = atomic_load(&hui_stbi_peak);
    while (held > peak && !atomic_compare_exchange_weak(&hui_stbi_peak, &peak, held))
    {
    }
}

size_t hui_image_peak(void)
{
    return atomic_exchange(&hui_stbi_peak, atomic_load(&hui_stbi_held));
}

static void *hui_stbi_malloc(size_t size)
{
    const size_t total = size + sizeof(hui_stbi_block);
    hui_stbi_block *block = NULL;
    if (total >= HUI_STBI_BIG)
    {
        void *pages = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (pages == MAP_FAILED)
            return NULL;
        block = (hui_stbi_block *)pages;
        block->mapped = total;
        hui_stbi_count(total);
    }
    else
    {
        block = (hui_stbi_block *)malloc(total);
        if (block == NULL)
            return NULL;
        block->mapped = 0;
    }
    block->size = size;
    return block + 1;
}

static void hui_stbi_free(void *memory)
{
    if (memory == NULL)
        return;
    hui_stbi_block *block = (hui_stbi_block *)memory - 1;
    if (block->mapped != 0)
    {
        atomic_fetch_sub(&hui_stbi_held, block->mapped);
        munmap(block, block->mapped);
    }
    else
        free(block);
}

static void *hui_stbi_realloc(void *memory, size_t size)
{
    if (memory == NULL)
        return hui_stbi_malloc(size);
    const hui_stbi_block *old = (const hui_stbi_block *)memory - 1;
    void *grown = hui_stbi_malloc(size);
    if (grown == NULL)
        return NULL;
    memcpy(grown, memory, old->size < size ? old->size : size);
    hui_stbi_free(memory);
    return grown;
}

#define STBI_MALLOC(size) hui_stbi_malloc(size)
#define STBI_REALLOC(memory, size) hui_stbi_realloc(memory, size)
#define STBI_FREE(memory) hui_stbi_free(memory)

#define STB_IMAGE_IMPLEMENTATION 1
#include "image.h"

// A JPEG's planes, each as large as its sampling says, and the picture made
// of them; a progressive one keeps two more bytes for each of theirs until
// the last of its passes is read.
static long long hui_jpeg_cost(stbi__context *file, long long pixels)
{
    stbi__jpeg *jpeg = (stbi__jpeg *)STBI_MALLOC(sizeof(stbi__jpeg));
    if (jpeg == NULL)
        return 0;
    memset(jpeg, 0, sizeof(*jpeg));
    jpeg->s = file;
    long long cost = 0;
    if (stbi__decode_jpeg_header(jpeg, STBI__SCAN_header))
    {
        int across = 1;
        int down = 1;
        for (int i = 0; i < file->img_n; ++i)
        {
            across = jpeg->img_comp[i].h > across ? jpeg->img_comp[i].h : across;
            down = jpeg->img_comp[i].v > down ? jpeg->img_comp[i].v : down;
        }
        long long planes = 0;
        for (int i = 0; i < file->img_n; ++i)
            planes += pixels * jpeg->img_comp[i].h * jpeg->img_comp[i].v / (across * down);
        cost = pixels * 4 + planes * (jpeg->progressive ? 3 : 1);
    }
    STBI_FREE(jpeg);
    return cost;
}

long long hui_image_cost(const unsigned char *data, int length)
{
    int width = 0;
    int height = 0;
    int channels = 0;
    if (!stbi_info_from_memory(data, length, &width, &height, &channels))
        return 0;
    const long long pixels = (long long)width * height;
    stbi__context file;
    stbi__start_mem(&file, data, length);
    if (stbi__gif_test(&file))
        return pixels * 9; // its canvas, what is behind it, and a byte of history
    if (stbi__jpeg_test(&file))
        return hui_jpeg_cost(&file, pixels);
    // A PNG's inflated rows and the picture; at 16 bits both are twice that,
    // or the 16-bit picture and the 8-bit one made of it. A TGA is as an
    // 8-bit PNG.
    if (stbi_is_16_bit_from_memory(data, length))
        return pixels * (channels > 2 ? 2 * channels + 8 : 12);
    return pixels * (channels + 4);
}

// An animated GIF, one frame at a time: stbi_load_gif_from_memory keeps
// every frame at full size in one block, which a long GIF turns into
// hundreds of megabytes. This keeps the decoder's canvas and the two frames
// before it (a frame may be undone to the one before last), whatever the
// frame count.
struct hui_gif
{
    stbi__context context;
    stbi__gif gif;
    stbi_uc *last;     // the frame given out last ...
    stbi_uc *previous; // ... and the one before it
    int frames;
};

hui_gif *hui_gif_open(const unsigned char *data, int length)
{
    hui_gif *gif = (hui_gif *)STBI_MALLOC(sizeof(hui_gif));
    if (gif == NULL)
        return NULL;
    memset(gif, 0, sizeof(*gif));
    stbi__start_mem(&gif->context, data, length);
    if (!stbi__gif_test(&gif->context))
    {
        STBI_FREE(gif);
        return NULL;
    }
    return gif;
}

const unsigned char *hui_gif_next(hui_gif *gif, int *width, int *height, int *delay_ms)
{
    int channels = 0;
    stbi_uc *two_back = gif->frames >= 2 ? gif->previous : NULL;
    stbi_uc *frame = stbi__gif_load_next(&gif->context, &gif->gif, &channels, 4, two_back);
    if (frame == NULL || frame == (stbi_uc *)&gif->context)
        return NULL; // the end (the context's address), or a broken frame
    const size_t size = (size_t)gif->gif.w * (size_t)gif->gif.h * 4;
    if (gif->last == NULL)
    {
        gif->last = (stbi_uc *)STBI_MALLOC(size);
        gif->previous = (stbi_uc *)STBI_MALLOC(size);
        if (gif->last == NULL || gif->previous == NULL)
            return NULL;
    }
    stbi_uc *older = gif->previous;
    gif->previous = gif->last;
    gif->last = older;
    memcpy(gif->last, frame, size);
    ++gif->frames;
    *width = gif->gif.w;
    *height = gif->gif.h;
    *delay_ms = gif->gif.delay;
    return gif->last;
}

void hui_gif_close(hui_gif *gif)
{
    if (gif == NULL)
        return;
    STBI_FREE(gif->gif.out);
    STBI_FREE(gif->gif.history);
    STBI_FREE(gif->gif.background);
    STBI_FREE(gif->last);
    STBI_FREE(gif->previous);
    STBI_FREE(gif);
}

// ORION Media Center - Declarations for the vendored stb_vorbis (see vorbis.c).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#define STB_VORBIS_NO_STDIO 1
#define STB_VORBIS_NO_PUSHDATA_API 1
#define STB_VORBIS_HEADER_ONLY 1
#include "stb_vorbis.inc"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

// stb_vorbis_open_memory, with an end to what the decoder may be given while
// it opens the song: `most` bytes, all the blocks it asks for added up (those
// it gives back on the way too). A song that states more than that fails as
// one does without memory (*error is VORBIS_outofmem). vorbis.c says why.
stb_vorbis *hui_vorbis_open(const unsigned char *data, int length, size_t most, int *error);

#ifdef __cplusplus
}
#endif

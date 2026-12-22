#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* The game's UI renderer (RenoirCore, under cohtml) draws images in batches. After each image it reads a flag of the
   next image's texture to see whether that one joins the batch, without the null check it makes for the current image:
   an image whose texture did not resolve ends the game with an access violation reading 0x14. When that image is the
   last of the draw, the answer is the path the function itself takes after a last image: it submits the batch, and the
   next pass meets the null texture where it is checked and skips it. A null image with more after it is left alone.
   Only for the one RenoirCore build the game ships, matched by its PE header and the bytes at both places. Plain C that
   also compiles as C++, with no Windows calls, so the unit test runs on the host. */

#define SWOFTY_F1M_DRAW_STAMP 0x660de9a6u
#define SWOFTY_F1M_DRAW_IMAGE_SIZE 0x1f9000u
#define SWOFTY_F1M_DRAW_FAULT 0x122e6u
#define SWOFTY_F1M_DRAW_LAST 0x1139eu
#define SWOFTY_F1M_DRAW_FIELD 0x14u
/* The draw's image count, from rbp. */
#define SWOFTY_F1M_DRAW_COUNT 0x560u

static inline uint32_t swofty_f1m_draw_u32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

/* Where to resume a fault at `image` + `offset` reading `target` with registers `rax`, `rcx` (the next image's index)
   and `rbp`, or 0 when it is not this one. `image` is the start of the mapped module the faulting instruction is in. */
static inline uintptr_t swofty_f1m_draw_resume(const uint8_t *image, uintptr_t offset, uint64_t target, uint64_t rax,
                                               uint64_t rcx, const uint8_t *rbp)
{
    static const uint8_t fault[] = {0xf6, 0x40, 0x14, 0x40, 0x0f, 0x85};
    static const uint8_t last[] = {0xc6, 0x44, 0x24, 0x30, 0x01, 0x48, 0x8b, 0x8d, 0x68, 0x05, 0x00, 0x00, 0x0f, 0x57, 0xc0};
    if (!image || offset != SWOFTY_F1M_DRAW_FAULT || rax != 0 || target != SWOFTY_F1M_DRAW_FIELD)
        return 0;
    uint32_t nt = swofty_f1m_draw_u32(image + 0x3c);
    if (nt > 0x1000 || swofty_f1m_draw_u32(image + nt + 8) != SWOFTY_F1M_DRAW_STAMP ||
        swofty_f1m_draw_u32(image + nt + 0x50) != SWOFTY_F1M_DRAW_IMAGE_SIZE)
        return 0;
    if (memcmp(image + SWOFTY_F1M_DRAW_FAULT, fault, sizeof fault) != 0 ||
        memcmp(image + SWOFTY_F1M_DRAW_LAST, last, sizeof last) != 0)
        return 0;
    if (rcx + 1 != swofty_f1m_draw_u32(rbp + SWOFTY_F1M_DRAW_COUNT))
        return 0;
    return (uintptr_t)image + SWOFTY_F1M_DRAW_LAST;
}

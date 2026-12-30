#include "osd_ui.h"

#include <string.h>

#define SS_FB_W 480
#define SS_FB_H 272

/* Compact 5x7 uppercase bitmap font (each byte = 1 row, bits 4..0 = cols 0..4). */
typedef struct Glyph5x7 {
    char ch;
    uint8_t rows[7];
} Glyph5x7;

static const Glyph5x7 FONT_5X7[] = {
    { ' ', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
    { 'A', { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
    { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
    { 'D', { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C } },
    { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
    { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
    { 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
    { 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { 'J', { 0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C } },
    { 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
    { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
    { 'M', { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } },
    { 'N', { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 } },
    { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
    { 'Q', { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } },
    { 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
    { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
    { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'V', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } },
    { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 } },
    { 'X', { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
    { 'Y', { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } },
    { 'Z', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },
    { '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
    { '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { '2', { 0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F } },
    { '3', { 0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E } },
    { '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
    { '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
    { '6', { 0x0E, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x0E } },
    { '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
    { '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
    { '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
    { '[', { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E } },
    { ']', { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E } },
    { ':', { 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00 } },
    { '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C } },
    { '-', { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } },
    { '/', { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } }
};

static const uint8_t *find_glyph(char c)
{
    size_t i;
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - ('a' - 'A'));
    }
    for (i = 0; i < (sizeof(FONT_5X7) / sizeof(FONT_5X7[0])); i++) {
        if (FONT_5X7[i].ch == c) {
            return FONT_5X7[i].rows;
        }
    }
    return FONT_5X7[0].rows;
}

static uint32_t pack_color(uint32_t rgba8888, int fmt)
{
    uint32_t r = (rgba8888 >> 0) & 0xFFU;
    uint32_t g = (rgba8888 >> 8) & 0xFFU;
    uint32_t b = (rgba8888 >> 16) & 0xFFU;
    uint32_t a = (rgba8888 >> 24) & 0xFFU;

    switch (fmt) {
        case 0: /* RGB565 */
            return ((b >> 3) << 11) | ((g >> 2) << 5) | (r >> 3);
        case 1: /* ABGR5551 */
            return ((a ? 1U : 0U) << 15) | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3);
        case 2: /* ABGR4444 */
            return ((a >> 4) << 12) | ((b >> 4) << 8) | ((g >> 4) << 4) | (r >> 4);
        default: /* ABGR8888 */
            return rgba8888;
    }
}

static void put_px(void *vram, int bw, int fmt, int x, int y, uint32_t packed)
{
    if (x < 0 || x >= SS_FB_W || y < 0 || y >= SS_FB_H) {
        return;
    }
    if (fmt == 3) {
        ((uint32_t *)vram)[y * bw + x] = packed;
    } else {
        ((uint16_t *)vram)[y * bw + x] = (uint16_t)packed;
    }
}

static void fill_rect(void *vram, int bw, int fmt, int x, int y, int w, int h, uint32_t packed)
{
    int dy, dx;
    for (dy = 0; dy < h; dy++) {
        for (dx = 0; dx < w; dx++) {
            put_px(vram, bw, fmt, x + dx, y + dy, packed);
        }
    }
}

static void draw_glyph(void *vram, int bw, int fmt, int x, int y, char c, int scale, uint32_t fg)
{
    const uint8_t *rows = find_glyph(c);
    int r, col;
    for (r = 0; r < 7; r++) {
        uint8_t bits = rows[r];
        for (col = 0; col < 5; col++) {
            if ((bits & (1U << (4 - col))) != 0U) {
                fill_rect(vram, bw, fmt, x + col * scale, y + r * scale, scale, scale, fg);
            }
        }
    }
}

static void draw_text(void *vram, int bw, int fmt, int x, int y, const char *s, int scale, uint32_t fg)
{
    int cx = x;
    while (*s != '\0') {
        draw_glyph(vram, bw, fmt, cx, y, *s, scale, fg);
        cx += 6 * scale;
        s++;
    }
}

/* 9x9 PlayStation button icons (bit 8 = col 0 .. bit 0 = col 8). */
typedef struct Icon9x9 {
    char slot;
    uint32_t abgr;
    uint16_t rows[9];
} Icon9x9;

static const Icon9x9 SCOPE_ICON_LOCAL = {
    'L', 0xFFD8D8D8U, { 0x07C, 0x082, 0x101, 0x139, 0x129, 0x139, 0x101, 0x082, 0x07C } /* UMD / game disc */
};

static const Icon9x9 SCOPE_ICON_GLOBAL = {
    'G', 0xFFD8D8D8U, { 0x07C, 0x0AA, 0x145, 0x145, 0x1FF, 0x145, 0x145, 0x0AA, 0x07C } /* Globe */
};

static const Icon9x9 SLOT_ICONS[9] = {
    { 'U', 0xFFD0D0D0U, { 0x010, 0x038, 0x07C, 0x0FE, 0x038, 0x038, 0x038, 0x038, 0x038 } }, /* Up arrow */
    { 'D', 0xFFD0D0D0U, { 0x038, 0x038, 0x038, 0x038, 0x038, 0x0FE, 0x07C, 0x038, 0x010 } }, /* Down arrow */
    { 'L', 0xFFD0D0D0U, { 0x000, 0x020, 0x060, 0x0FF, 0x1FF, 0x0FF, 0x060, 0x020, 0x000 } }, /* Left arrow */
    { 'R', 0xFFD0D0D0U, { 0x000, 0x008, 0x00C, 0x1FE, 0x1FF, 0x1FE, 0x00C, 0x008, 0x000 } }, /* Right arrow */
    { 'Q', 0xFFD888FFU, { 0x000, 0x0FE, 0x082, 0x082, 0x082, 0x082, 0x082, 0x0FE, 0x000 } }, /* Square */
    { 'T', 0xFF7AE648U, { 0x000, 0x010, 0x028, 0x044, 0x044, 0x082, 0x082, 0x0FE, 0x000 } }, /* Triangle */
    { 'X', 0xFFFFA868U, { 0x000, 0x082, 0x044, 0x028, 0x010, 0x028, 0x044, 0x082, 0x000 } }, /* Cross */
    { 'C', 0xFF6868FFU, { 0x000, 0x038, 0x044, 0x082, 0x082, 0x082, 0x044, 0x038, 0x000 } }, /* Circle */
    { 'S', 0xFFD0D0D0U, { 0x000, 0x0EE, 0x084, 0x084, 0x0E4, 0x024, 0x024, 0x0E4, 0x000 } }  /* ST (START) */
};

static void draw_icon9x9(void *vram, int bw, int fmt, int x, int y, const uint16_t rows[9], uint32_t fg)
{
    int r, col;
    for (r = 0; r < 9; r++) {
        uint16_t bits = rows[r];
        for (col = 0; col < 9; col++) {
            if ((bits & (1U << (8 - col))) != 0U) {
                put_px(vram, bw, fmt, x + col, y + r, fg);
            }
        }
    }
}

static char to_upper(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

void ss_osd_init(SsOsdState *st)
{
    if (st != NULL) {
        memset(st, 0, sizeof(*st));
    }
}

void ss_osd_set_used_mask(SsOsdState *st, uint16_t mask)
{
    if (st != NULL) {
        st->slot_used_mask = (uint16_t)(mask & 0x01FFU);
    }
}

void ss_osd_show(
    SsOsdState *st,
    const char *text,
    SsOsdTone tone,
    char slot_char,
    int is_global,
    int sticky,
    uint32_t now_ms
)
{
    size_t len;
    if (st == NULL || text == NULL) {
        return;
    }
    len = strlen(text);
    if (len >= sizeof(st->text)) {
        len = sizeof(st->text) - 1U;
    }
    memcpy(st->text, text, len);
    st->text[len] = '\0';
    st->tone = tone;
    st->slot_char = slot_char;
    st->is_global = is_global ? 1 : 0;
    st->sticky = sticky ? 1 : 0;
    st->shown_at_ms = now_ms;
    st->visible = 1;
}

int ss_osd_is_visible(const SsOsdState *st, uint32_t now_ms)
{
    if (st == NULL || !st->visible) {
        return 0;
    }
    if (st->sticky) {
        return 1;
    }
    return ((uint32_t)(now_ms - st->shown_at_ms) < SS_OSD_TTL_MS) ? 1 : 0;
}

uint32_t ss_osd_map_uncached_addr(uint32_t addr, int buffer_width, int pixel_format)
{
    uint32_t bpp;
    uint32_t need;
    uint32_t end;

    if (addr == 0U || buffer_width < SS_FB_W || buffer_width > 1024) {
        return 0U;
    }
    if (pixel_format < 0 || pixel_format > 3) {
        return 0U;
    }

    bpp = (pixel_format == 3) ? 4U : 2U;
    if ((addr & (bpp - 1U)) != 0U) {
        return 0U;
    }
    need = (uint32_t)(SS_OSD_BOX_Y + SS_OSD_BOX_H) * (uint32_t)buffer_width * bpp;
    if (addr > 0xFFFFFFFFU - need) {
        return 0U;
    }
    end = addr + need;

    /* PSP VRAM (2 MiB): cached 0x04000000..0x041FFFFF, uncached 0x44000000..0x441FFFFF. */
    if (addr >= 0x04000000U && end <= 0x04200000U) {
        return addr | 0x40000000U;
    }
    if (addr >= 0x44000000U && end <= 0x44200000U) {
        return addr;
    }
    /* User RAM (Slim/3000 56 MiB window): cached 0x08800000..0x0BFFFFFF. */
    if (addr >= 0x08800000U && end <= 0x0C000000U) {
        return addr | 0x40000000U;
    }
    if (addr >= 0x48800000U && end <= 0x4C000000U) {
        return addr;
    }
    /* Kernel RAM (kseg0 -> kseg1; never OR 0x40000000 onto kseg0 or it faults in kseg2). */
    if (addr >= 0x88000000U && end <= 0x8C000000U) {
        return addr | 0x20000000U;
    }
    if (addr >= 0xA8000000U && end <= 0xAC000000U) {
        return addr;
    }
    return 0U;
}

void ss_osd_save_bg(
    const void *vram_uncached,
    int buffer_width,
    int pixel_format,
    uint32_t *backup_px
)
{
    int dy, dx;
    if (vram_uncached == NULL || backup_px == NULL ||
        buffer_width < SS_FB_W || buffer_width > 1024 ||
        pixel_format < 0 || pixel_format > 3) {
        return;
    }
    for (dy = 0; dy < SS_OSD_BOX_H; dy++) {
        int y = SS_OSD_BOX_Y + dy;
        int row = y * buffer_width + SS_OSD_BOX_X;
        uint32_t *dst = backup_px + dy * SS_OSD_BOX_W;
        if (pixel_format == 3) {
            const uint32_t *src = ((const uint32_t *)vram_uncached) + row;
            for (dx = 0; dx < SS_OSD_BOX_W; dx++) {
                dst[dx] = src[dx];
            }
        } else {
            const uint16_t *src = ((const uint16_t *)vram_uncached) + row;
            for (dx = 0; dx < SS_OSD_BOX_W; dx++) {
                dst[dx] = (uint32_t)src[dx];
            }
        }
    }
}

void ss_osd_restore_bg(
    void *vram_uncached,
    int buffer_width,
    int pixel_format,
    const uint32_t *backup_px
)
{
    int dy, dx;
    if (vram_uncached == NULL || backup_px == NULL ||
        buffer_width < SS_FB_W || buffer_width > 1024 ||
        pixel_format < 0 || pixel_format > 3) {
        return;
    }
    for (dy = 0; dy < SS_OSD_BOX_H; dy++) {
        int y = SS_OSD_BOX_Y + dy;
        int row = y * buffer_width + SS_OSD_BOX_X;
        const uint32_t *src = backup_px + dy * SS_OSD_BOX_W;
        if (pixel_format == 3) {
            uint32_t *dst = ((uint32_t *)vram_uncached) + row;
            for (dx = 0; dx < SS_OSD_BOX_W; dx++) {
                dst[dx] = src[dx];
            }
        } else {
            uint16_t *dst = ((uint16_t *)vram_uncached) + row;
            for (dx = 0; dx < SS_OSD_BOX_W; dx++) {
                dst[dx] = (uint16_t)src[dx];
            }
        }
    }
}

void ss_osd_render(
    const SsOsdState *st,
    void *vram_uncached,
    int buffer_width,
    int pixel_format
)
{
    uint32_t bg, border, fg, dim, hi_bg, hi_fg, badge_off_bg, used_bg, used_border;
    int box_x, box_y, box_w, box_h;
    int text_len, text_w, text_x;
    int strip_x, strip_y, i;
    char sel = to_upper(st ? st->slot_char : 0);

    if (st == NULL || vram_uncached == NULL || buffer_width < SS_FB_W || buffer_width > 1024 ||
        pixel_format < 0 || pixel_format > 3) {
        return;
    }

    bg = pack_color(0xFF181412U, pixel_format);     /* opaque dark slate */
    fg = pack_color(0xFFFFFFFFU, pixel_format);     /* white */
    dim = pack_color(0xFF999999U, pixel_format);    /* muted gray */
    hi_fg = pack_color(0xFF101010U, pixel_format);  /* near-black on active badge (non-zero RGB) */
    badge_off_bg = pack_color(0xFF2E2A28U, pixel_format);
    used_bg = pack_color(0xFF28461AU, pixel_format);    /* dark emerald (ABGR) for saved slots */
    used_border = pack_color(0xFF55E066U, pixel_format);/* bright green border for saved slots */

    switch (st->tone) {
        case SS_OSD_TONE_OK:
            border = pack_color(0xFF55E066U, pixel_format); /* green */
            hi_bg = border;
            break;
        case SS_OSD_TONE_WARN:
            border = pack_color(0xFF33B8FFU, pixel_format); /* amber (ABGR) */
            hi_bg = border;
            break;
        case SS_OSD_TONE_ERR:
            border = pack_color(0xFF4444FFU, pixel_format); /* red (ABGR) */
            hi_bg = border;
            break;
        default:
            border = pack_color(0xFFFFC033U, pixel_format); /* cyan (ABGR) */
            hi_bg = border;
            break;
    }

    /* Compact centered top banner so it never hides game bottom UI or HOME Exit prompt. */
    box_w = SS_OSD_BOX_W;
    box_h = SS_OSD_BOX_H;
    box_x = SS_OSD_BOX_X;
    box_y = SS_OSD_BOX_Y;

    fill_rect(vram_uncached, buffer_width, pixel_format, box_x, box_y, box_w, box_h, border);
    fill_rect(vram_uncached, buffer_width, pixel_format, box_x + 2, box_y + 2, box_w - 4, box_h - 4, bg);

    /* Status line (top half, scale 2 -> 12x14 px per char, max ~21 chars). */
    text_len = (int)strlen(st->text);
    if (text_len > 21) text_len = 21;
    text_w = text_len * 12 - 2;
    text_x = box_x + (box_w - text_w) / 2;
    draw_text(vram_uncached, buffer_width, pixel_format, text_x, box_y + 6, st->text, 2, fg);

    /* Scope icon badge (UMD disc = local game, Globe = global) + 9-slot symbol strip. */
    strip_y = box_y + 25;
    {
        int sbx = box_x + 12;
        int sbw = 23;
        const Icon9x9 *scope_icon = st->is_global ? &SCOPE_ICON_GLOBAL : &SCOPE_ICON_LOCAL;
        uint32_t scope_bg = st->is_global ? hi_bg : badge_off_bg;
        uint32_t scope_fg = st->is_global ? hi_fg : pack_color(scope_icon->abgr, pixel_format);
        fill_rect(vram_uncached, buffer_width, pixel_format, sbx, strip_y, sbw, 15, st->is_global ? border : dim);
        fill_rect(vram_uncached, buffer_width, pixel_format, sbx + 1, strip_y + 1, sbw - 2, 13, scope_bg);
        draw_icon9x9(vram_uncached, buffer_width, pixel_format, sbx + 7, strip_y + 3, scope_icon->rows, scope_fg);
    }

    strip_x = box_x + 46;
    for (i = 0; i < 9; i++) {
        int bx = strip_x + i * 24;
        int active = (SLOT_ICONS[i].slot == sel);
        int used = ((st->slot_used_mask & (uint16_t)(1U << i)) != 0U);
        if (active) {
            fill_rect(vram_uncached, buffer_width, pixel_format, bx, strip_y, 21, 15, hi_bg);
            if (used) {
                fill_rect(vram_uncached, buffer_width, pixel_format, bx, strip_y + 13, 21, 2, fg);
            }
            draw_icon9x9(vram_uncached, buffer_width, pixel_format, bx + 6, strip_y + 3, SLOT_ICONS[i].rows, hi_fg);
        } else if (used) {
            fill_rect(vram_uncached, buffer_width, pixel_format, bx, strip_y, 21, 15, used_border);
            fill_rect(vram_uncached, buffer_width, pixel_format, bx + 1, strip_y + 1, 19, 13, used_bg);
            draw_icon9x9(vram_uncached, buffer_width, pixel_format, bx + 6, strip_y + 3, SLOT_ICONS[i].rows, fg);
        } else {
            uint32_t icon_fg = pack_color(SLOT_ICONS[i].abgr, pixel_format);
            fill_rect(vram_uncached, buffer_width, pixel_format, bx, strip_y, 21, 15, badge_off_bg);
            draw_icon9x9(vram_uncached, buffer_width, pixel_format, bx + 6, strip_y + 3, SLOT_ICONS[i].rows, icon_fg);
        }
    }
}

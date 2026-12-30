#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "osd_ui.h"

static int g_passed = 0;
static int g_failed = 0;

static void check(int cond, const char *name)
{
    if (cond) {
        g_passed++;
    } else {
        g_failed++;
        printf("FAIL: %s\n", name);
    }
}

static void test_map_uncached_addr(void)
{
    /* Valid cached VRAM -> uncached VRAM */
    check(ss_osd_map_uncached_addr(0x04000000U, 512, 3) == 0x44000000U, "vram cached 8888");
    check(ss_osd_map_uncached_addr(0x04088000U, 512, 0) == 0x44088000U, "vram cached 565");
    /* Already uncached VRAM stays unchanged */
    check(ss_osd_map_uncached_addr(0x44000000U, 512, 3) == 0x44000000U, "vram uncached 8888");
    /* User RAM cached -> uncached */
    check(ss_osd_map_uncached_addr(0x08800000U, 512, 3) == 0x48800000U, "user ram cached");
    check(ss_osd_map_uncached_addr(0x48800000U, 512, 3) == 0x48800000U, "user ram uncached");
    /* Kernel kseg0 -> kseg1 (never kseg2 0xC8xxxxxx!) */
    check(ss_osd_map_uncached_addr(0x88200000U, 512, 3) == 0xA8200000U, "kseg0 -> kseg1");
    check(ss_osd_map_uncached_addr(0xA8200000U, 512, 3) == 0xA8200000U, "kseg1 stays kseg1");

    /* Invalid / unsafe addresses rejected */
    check(ss_osd_map_uncached_addr(0x00000000U, 512, 3) == 0U, "null rejected");
    check(ss_osd_map_uncached_addr(0xC8000000U, 512, 3) == 0U, "kseg2 rejected");
    check(ss_osd_map_uncached_addr(0x041FF000U, 512, 3) == 0U, "vram tail overflow rejected");
    check(ss_osd_map_uncached_addr(0x04000002U, 512, 3) == 0U, "misaligned 32bpp rejected");
    check(ss_osd_map_uncached_addr(0x04000001U, 512, 0) == 0U, "misaligned 16bpp rejected");
    check(ss_osd_map_uncached_addr(0x04000000U, 400, 3) == 0U, "narrow bw rejected");
    check(ss_osd_map_uncached_addr(0x04000000U, 2048, 3) == 0U, "wide bw rejected");
    check(ss_osd_map_uncached_addr(0x04000000U, 512, 4) == 0U, "bad fmt rejected");
    check(ss_osd_map_uncached_addr(0x04000000U, 512, -1) == 0U, "neg fmt rejected");
}

static void test_ttl_and_sticky(void)
{
    SsOsdState st;
    ss_osd_init(&st);
    check(!ss_osd_is_visible(&st, 1000U), "init hidden");

    ss_osd_show(&st, "ESTADO SALVO", SS_OSD_TONE_OK, 'u', 0, 0, 1000U);
    check(ss_osd_is_visible(&st, 1000U), "visible at show");
    check(ss_osd_is_visible(&st, 4499U), "visible before ttl");
    check(!ss_osd_is_visible(&st, 4500U), "hidden at ttl");

    /* Wraparound safety */
    ss_osd_show(&st, "SLOT VAZIO", SS_OSD_TONE_WARN, 'l', 1, 0, 0xFFFFFF00U);
    check(ss_osd_is_visible(&st, 0x00000100U), "visible across u32 wrap");
    check(!ss_osd_is_visible(&st, 0x00000E00U), "hidden across u32 wrap");

    /* Sticky remains visible indefinitely */
    ss_osd_show(&st, "SALVANDO...", SS_OSD_TONE_WARN, 'r', 0, 1, 100U);
    check(ss_osd_is_visible(&st, 100U + 60000U), "sticky stays visible");
}

static void test_save_render_restore_32bpp(void)
{
    const int bw = 512;
    const int h = 272;
    uint32_t *fb = (uint32_t *)malloc((size_t)bw * (size_t)h * sizeof(uint32_t));
    uint32_t *orig = (uint32_t *)malloc((size_t)bw * (size_t)h * sizeof(uint32_t));
    uint32_t backup[SS_OSD_BACKUP_PIXELS];
    SsOsdState st;
    int y, x, changed_in = 0, changed_out = 0;

    for (y = 0; y < h; y++) {
        for (x = 0; x < bw; x++) {
            uint32_t px = 0xFF000000U | ((uint32_t)(x & 255) << 8) | (uint32_t)(y & 255);
            fb[y * bw + x] = px;
            orig[y * bw + x] = px;
        }
    }

    ss_osd_init(&st);
    ss_osd_show(&st, "ESTADO CARREGADO", SS_OSD_TONE_OK, 'u', 1, 0, 0U);
    ss_osd_save_bg(fb, bw, 3, backup);
    ss_osd_render(&st, fb, bw, 3);

    for (y = 0; y < h; y++) {
        for (x = 0; x < bw; x++) {
            int inside = (x >= SS_OSD_BOX_X && x < SS_OSD_BOX_X + SS_OSD_BOX_W &&
                          y >= SS_OSD_BOX_Y && y < SS_OSD_BOX_Y + SS_OSD_BOX_H);
            if (fb[y * bw + x] != orig[y * bw + x]) {
                if (inside) changed_in++;
                else changed_out++;
            }
        }
    }
    check(changed_in > 10000, "32bpp banner painted");
    check(changed_out == 0, "32bpp zero writes outside banner");

    /* Check alpha is opaque on painted banner pixels */
    check((fb[SS_OSD_BOX_Y * bw + SS_OSD_BOX_X] & 0xFF000000U) == 0xFF000000U, "32bpp border opaque");
    check((fb[(SS_OSD_BOX_Y + 4) * bw + (SS_OSD_BOX_X + 4)] & 0xFF000000U) == 0xFF000000U, "32bpp bg opaque");

    ss_osd_restore_bg(fb, bw, 3, backup);
    check(memcmp(fb, orig, (size_t)bw * (size_t)h * sizeof(uint32_t)) == 0, "32bpp restore bit-exact");

    free(fb);
    free(orig);
}

static void test_save_render_restore_16bpp(void)
{
    const int bw = 512;
    const int h = 272;
    uint16_t *fb = (uint16_t *)malloc((size_t)bw * (size_t)h * sizeof(uint16_t));
    uint16_t *orig = (uint16_t *)malloc((size_t)bw * (size_t)h * sizeof(uint16_t));
    uint32_t backup[SS_OSD_BACKUP_PIXELS];
    SsOsdState st;
    int fmt;

    for (fmt = 0; fmt <= 2; fmt++) {
        int y, x, changed_out = 0, changed_in = 0;
        for (y = 0; y < h; y++) {
            for (x = 0; x < bw; x++) {
                uint16_t px = (uint16_t)(((x * 3) ^ (y * 7)) & 0xFFFFU);
                fb[y * bw + x] = px;
                orig[y * bw + x] = px;
            }
        }
        ss_osd_init(&st);
        ss_osd_show(&st, "SAVE: ESCOLHA SLOT", SS_OSD_TONE_WARN, 'c', 0, 0, 0U);
        ss_osd_save_bg(fb, bw, fmt, backup);
        ss_osd_render(&st, fb, bw, fmt);

        for (y = 0; y < h; y++) {
            for (x = 0; x < bw; x++) {
                int inside = (x >= SS_OSD_BOX_X && x < SS_OSD_BOX_X + SS_OSD_BOX_W &&
                              y >= SS_OSD_BOX_Y && y < SS_OSD_BOX_Y + SS_OSD_BOX_H);
                if (fb[y * bw + x] != orig[y * bw + x]) {
                    if (inside) changed_in++;
                    else changed_out++;
                }
            }
        }
        check(changed_in > 10000, "16bpp banner painted");
        check(changed_out == 0, "16bpp zero writes outside banner");

        ss_osd_restore_bg(fb, bw, fmt, backup);
        check(memcmp(fb, orig, (size_t)bw * (size_t)h * sizeof(uint16_t)) == 0, "16bpp restore bit-exact");
    }

    free(fb);
    free(orig);
}

static void test_slot_icons_distinct(void)
{
    static const char slots[9] = { 'u', 'd', 'l', 'r', 'q', 't', 'x', 'c', 's' };
    const int bw = 512;
    const int h = 272;
    uint32_t *fb_a = (uint32_t *)calloc((size_t)bw * (size_t)h, sizeof(uint32_t));
    uint32_t *fb_b = (uint32_t *)calloc((size_t)bw * (size_t)h, sizeof(uint32_t));
    SsOsdState st;
    int i, diffs = 0;

    ss_osd_init(&st);
    ss_osd_show(&st, "SAVE: ESCOLHA SLOT", SS_OSD_TONE_WARN, 'u', 0, 0, 0U);
    ss_osd_render(&st, fb_a, bw, 3);

    for (i = 0; i < 9; i++) {
        int bx = SS_OSD_BOX_X + 12 + 34 + i * 24;
        int by = SS_OSD_BOX_Y + 25;
        int y, x, icon_px = 0;
        uint32_t bg_px = fb_a[by * bw + bx];

        for (y = by + 3; y < by + 12; y++) {
            for (x = bx + 6; x < bx + 15; x++) {
                if (fb_a[y * bw + x] != bg_px) icon_px++;
            }
        }
        check(icon_px >= 10, "slot icon has visible symbol pixels");

        if (i > 0) {
            memset(fb_b, 0, (size_t)bw * (size_t)h * sizeof(uint32_t));
            ss_osd_show(&st, "SAVE: ESCOLHA SLOT", SS_OSD_TONE_WARN, slots[i], 0, 0, 0U);
            ss_osd_render(&st, fb_b, bw, 3);
            if (fb_b[by * bw + bx] != fb_a[by * bw + bx]) diffs++;
        }
    }
    check(diffs == 8, "each slot badge highlights independently");
    free(fb_a);
    free(fb_b);
}

static void test_scope_icon_toggle(void)
{
    const int bw = 512;
    const int h = 272;
    uint32_t *fb_loc = (uint32_t *)calloc((size_t)bw * (size_t)h, sizeof(uint32_t));
    uint32_t *fb_glb = (uint32_t *)calloc((size_t)bw * (size_t)h, sizeof(uint32_t));
    SsOsdState st;
    int sbx = SS_OSD_BOX_X + 12;
    int sby = SS_OSD_BOX_Y + 25;
    int y, x, diff_px = 0;

    ss_osd_init(&st);
    ss_osd_show(&st, "SAVE: ESCOLHA SLOT", SS_OSD_TONE_WARN, 'u', 0, 0, 0U);
    ss_osd_render(&st, fb_loc, bw, 3);

    ss_osd_show(&st, "SAVE GLOBAL: SLOT", SS_OSD_TONE_WARN, 'u', 1, 0, 0U);
    ss_osd_render(&st, fb_glb, bw, 3);

    for (y = sby; y < sby + 15; y++) {
        for (x = sbx; x < sbx + 23; x++) {
            if (fb_loc[y * bw + x] != fb_glb[y * bw + x]) diff_px++;
        }
    }
    check(diff_px > 200, "scope badge toggles visually between local disc and global globe");
    free(fb_loc);
    free(fb_glb);
}

static void test_used_slot_coloring(void)
{
    const int bw = 512;
    const int h = 272;
    uint32_t *fb_empty = (uint32_t *)calloc((size_t)bw * (size_t)h, sizeof(uint32_t));
    uint32_t *fb_used = (uint32_t *)calloc((size_t)bw * (size_t)h, sizeof(uint32_t));
    SsOsdState st;
    int bx_d = SS_OSD_BOX_X + 46 + 1 * 24; /* slot 'd' (bit 1), inactive */
    int bx_u = SS_OSD_BOX_X + 46 + 0 * 24; /* slot 'u' (bit 0), active */
    int by = SS_OSD_BOX_Y + 25;

    ss_osd_init(&st);
    ss_osd_set_used_mask(&st, 0U);
    ss_osd_show(&st, "SAVE: ESCOLHA SLOT", SS_OSD_TONE_WARN, 'u', 0, 0, 0U);
    ss_osd_render(&st, fb_empty, bw, 3);

    ss_osd_set_used_mask(&st, (uint16_t)((1U << 0) | (1U << 1)));
    ss_osd_show(&st, "SAVE: ESCOLHA SLOT", SS_OSD_TONE_WARN, 'u', 0, 0, 0U);
    ss_osd_render(&st, fb_used, bw, 3);

    /* Inactive occupied slot 'd' switches to emerald green border + dark emerald fill */
    check(fb_used[by * bw + bx_d] != fb_empty[by * bw + bx_d], "used inactive border differs");
    check(fb_used[(by + 2) * bw + (bx_d + 2)] != fb_empty[(by + 2) * bw + (bx_d + 2)], "used inactive fill differs");
    /* Active occupied slot 'u' adds bottom marker bar */
    check(fb_used[(by + 14) * bw + (bx_u + 10)] != fb_empty[(by + 14) * bw + (bx_u + 10)], "used active marker differs");
    /* Unsaved slot 'l' (bit 2) stays identical */
    check(fb_used[by * bw + (SS_OSD_BOX_X + 46 + 2 * 24)] == fb_empty[by * bw + (SS_OSD_BOX_X + 46 + 2 * 24)], "empty slot unchanged");

    free(fb_empty);
    free(fb_used);
}

int main(void)
{
    test_map_uncached_addr();
    test_ttl_and_sticky();
    test_save_render_restore_32bpp();
    test_save_render_restore_16bpp();
    test_slot_icons_distinct();
    test_scope_icon_toggle();
    test_used_slot_coloring();
    printf("test_osd: %d passed, %d failed\n", g_passed, g_failed);
    return (g_failed == 0) ? 0 : 1;
}

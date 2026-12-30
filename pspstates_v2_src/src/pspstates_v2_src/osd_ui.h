#ifndef SHADOWSTATES_OSD_UI_H
#define SHADOWSTATES_OSD_UI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Display feedback duration after an operation finishes (ms). */
#define SS_OSD_TTL_MS 3500U

/* Fixed banner geometry inside 480x272 screen space. */
#define SS_OSD_BOX_W 276
#define SS_OSD_BOX_H 46
#define SS_OSD_BOX_X ((480 - SS_OSD_BOX_W) / 2)
#define SS_OSD_BOX_Y 10
#define SS_OSD_BACKUP_PIXELS (SS_OSD_BOX_W * SS_OSD_BOX_H)

typedef enum SsOsdTone {
    SS_OSD_TONE_INFO = 0,
    SS_OSD_TONE_OK = 1,
    SS_OSD_TONE_WARN = 2,
    SS_OSD_TONE_ERR = 3
} SsOsdTone;

typedef struct SsOsdState {
    int visible;
    int sticky;             /* 1 while operation is actively running */
    SsOsdTone tone;
    char slot_char;         /* 'u','d','l','r','q','t','x','c','s' or 0 */
    int is_global;
    uint16_t slot_used_mask;/* bit i=1 if slot i (U,D,L,R,Q,T,X,C,S) already has a save */
    uint32_t shown_at_ms;
    char text[40];
} SsOsdState;

void ss_osd_init(SsOsdState *st);

/* Update occupied-slot bitmask (bit 0..8 = U,D,L,R,Q,T,X,C,S). */
void ss_osd_set_used_mask(SsOsdState *st, uint16_t mask);

/* Show status text with active slot indicator (sticky=1 keeps visible until replaced). */
void ss_osd_show(
    SsOsdState *st,
    const char *text,
    SsOsdTone tone,
    char slot_char,
    int is_global,
    int sticky,
    uint32_t now_ms
);

/* Return 1 if OSD should be drawn at now_ms. */
int ss_osd_is_visible(const SsOsdState *st, uint32_t now_ms);

/* Map a PSP framebuffer address (VRAM or RAM, cached or uncached) to a safe
 * uncached MIPS address covering at least the banner band. Returns 0 if invalid. */
uint32_t ss_osd_map_uncached_addr(uint32_t addr, int buffer_width, int pixel_format);

/* Save/restore the banner rectangle pixels for static overlay planes (HOME). */
void ss_osd_save_bg(
    const void *vram_uncached,
    int buffer_width,
    int pixel_format,
    uint32_t *backup_px
);

void ss_osd_restore_bg(
    void *vram_uncached,
    int buffer_width,
    int pixel_format,
    const uint32_t *backup_px
);

/* Draw the pill banner + 9-slot strip into a PSP framebuffer (480x272).
 * pixel_format matches PSP_DISPLAY_PIXEL_FORMAT_* (0=565, 1=5551, 2=4444, 3=8888). */
void ss_osd_render(
    const SsOsdState *st,
    void *vram_uncached,
    int buffer_width,
    int pixel_format
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_OSD_UI_H */

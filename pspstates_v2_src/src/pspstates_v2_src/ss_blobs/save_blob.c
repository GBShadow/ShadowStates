#include <stdint.h>

/* Shared kernel RAM parameter/result mailbox in top of part.9 (disjoint from stack & code). */
#define SS_MAILBOX_ADDR 0x8B7DFF00U

typedef struct SsSaveMailbox {
    uint32_t out_buf;      /* +0x00: e.g. 0x8A000160 */
    uint32_t out_cap;      /* +0x04: e.g. 0x01800000 - 0x160 */
    uint32_t seg0_src;     /* +0x08: 0x88000000 */
    uint32_t seg0_len;     /* +0x0C: 0x02000000 */
    uint32_t seg1_src;     /* +0x10: 0x8BC00000 */
    uint32_t seg1_len;     /* +0x14: 0x00400000 */
    uint32_t status;       /* +0x18: 1=OK, 2=OVERFLOW_SEG0, 3=OVERFLOW_SEG1 */
    uint32_t seg0_comp;    /* +0x1C */
    uint32_t seg1_comp;    /* +0x20 */
} SsSaveMailbox;

int fastlz_compress_bounded(int level, const void *input, int length, void *output, int out_cap);

void ss_save_main(void)
{
    volatile SsSaveMailbox *mb = (volatile SsSaveMailbox *)SS_MAILBOX_ADDR;
    uint8_t *out = (uint8_t *)mb->out_buf;
    int cap = (int)mb->out_cap;
    int c0, c1;

    mb->status = 0U;
    mb->seg0_comp = 0U;
    mb->seg1_comp = 0U;

    c0 = fastlz_compress_bounded(1, (const void *)mb->seg0_src, (int)mb->seg0_len, out, cap);
    if (c0 <= 0 || c0 >= cap) {
        mb->status = 2U; /* OVERFLOW_SEG0 */
        return;
    }

    c1 = fastlz_compress_bounded(1, (const void *)mb->seg1_src, (int)mb->seg1_len, out + c0, cap - c0);
    if (c1 <= 0 || c1 > (cap - c0)) {
        mb->status = 3U; /* OVERFLOW_SEG1 */
        return;
    }

    mb->seg0_comp = (uint32_t)c0;
    mb->seg1_comp = (uint32_t)c1;
    mb->status = 1U; /* OK */
}

#include <stdint.h>

#define SS_LOAD_MAILBOX_ADDR 0x8B7DFF00U

typedef struct SsLoadMailbox {
    uint32_t in_buf;          /* +0x00: 0x8A000160 */
    uint32_t seg0_comp;       /* +0x04 */
    uint32_t seg1_comp;       /* +0x08 */
    uint32_t orig_suspend_fn; /* +0x0C */
    uint32_t saved_a0;        /* +0x10 */
    uint32_t saved_a1;        /* +0x14 */
    uint32_t saved_ra;        /* +0x18 */
    uint32_t resume_marker;   /* +0x1C: 0xCAFEBABE when resuming from LOAD */
    uint32_t seg0_dst;        /* +0x20: 0x88000000 */
    uint32_t seg0_raw;        /* +0x24: 0x02000000 */
    uint32_t seg1_dst;        /* +0x28: 0x8BC00000 */
    uint32_t seg1_raw;        /* +0x2C: 0x00400000 */
} SsLoadMailbox;

int fastlz_decompress(const void *input, int length, void *output, int maxout);
void ss_blob_dcache_wbinv_all(void);
void ss_blob_icache_inv_all(void);

void ss_load_restore(void)
{
    volatile SsLoadMailbox *mb = (volatile SsLoadMailbox *)SS_LOAD_MAILBOX_ADDR;
    const uint8_t *in = (const uint8_t *)mb->in_buf;
    int r0, r1;

    mb->resume_marker = 0xCAFEBABEU;
    /* Also mirror LOAD marker into part.9 RAM (guaranteed preserved across standby). */
    *(volatile uint32_t *)0x8A000008U = 0xFFFFFFFFU;

    r0 = fastlz_decompress(in, (int)mb->seg0_comp, (void *)mb->seg0_dst, (int)mb->seg0_raw);
    if (r0 != (int)mb->seg0_raw) {
        mb->resume_marker = 0xDEAD0001U;
        return;
    }

    r1 = fastlz_decompress(in + mb->seg0_comp, (int)mb->seg1_comp, (void *)mb->seg1_dst, (int)mb->seg1_raw);
    if (r1 != (int)mb->seg1_raw) {
        mb->resume_marker = 0xDEAD0002U;
        return;
    }

    /* Re-write marker after 32 MiB / 4 MiB restore (part.9 is disjoint, extra safety). */
    *(volatile uint32_t *)0x8A000008U = 0xFFFFFFFFU;
    ss_blob_dcache_wbinv_all();
    ss_blob_icache_inv_all();
}

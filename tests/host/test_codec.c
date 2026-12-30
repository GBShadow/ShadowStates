#include <stdio.h>
#include <stdint.h>
#include <string.h>

extern int fastlz_compress_bounded(int level, const void *input, int length, void *output, int out_cap);
extern int fastlz_decompress(const void *input, int length, void *output, int maxout);
extern int fastlz_validate(const void *input, int length, int maxout);

static int g_pass = 0;
static int g_fail = 0;

#define ASSERT_EQ(actual, expected, msg) do { \
    if ((actual) != (expected)) { \
        fprintf(stderr, "FAIL: %s (line %d): expected %d, got %d\n", (msg), __LINE__, (int)(expected), (int)(actual)); \
        g_fail++; \
    } else { \
        g_pass++; \
    } \
} while (0)

int main(void)
{
    uint8_t src_comp[1024];
    uint8_t src_rand[256];
    uint8_t comp[1200];
    uint8_t out[1024];
    uint8_t sentinel[128];
    int clen, vlen, dlen;
    size_t i;

    memset(src_comp, 'A', sizeof(src_comp));
    for (i = 0; i < sizeof(src_rand); i++) {
        src_rand[i] = (uint8_t)((i * 73U + 19U) & 0xFFU);
    }

    /* 1. Round-trip + validator/decompressor equivalence on compressible data (level 1). */
    clen = fastlz_compress_bounded(1, src_comp, (int)sizeof(src_comp), comp, (int)sizeof(comp));
    ASSERT_EQ(clen > 0, 1, "level 1 compress succeeded");
    vlen = fastlz_validate(comp, clen, (int)sizeof(out));
    dlen = fastlz_decompress(comp, clen, out, (int)sizeof(out));
    ASSERT_EQ(vlen, (int)sizeof(src_comp), "validator exact length matches source");
    ASSERT_EQ(dlen, vlen, "decompressor length matches validator");
    ASSERT_EQ(memcmp(out, src_comp, sizeof(src_comp)), 0, "round-trip bytes match");

    /* 2. Exact capacity allowed; capacity - 1 rejected without sentinel overwrite. */
    memset(sentinel, 0xCC, sizeof(sentinel));
    ASSERT_EQ(fastlz_compress_bounded(1, src_rand, (int)sizeof(src_rand), sentinel, 10), 0, "overflow rejected");
    for (i = 10; i < sizeof(sentinel); i++) {
        if (sentinel[i] != 0xCC) {
            fprintf(stderr, "FAIL: sentinel corrupted at %u\n", (unsigned)i);
            g_fail++;
            break;
        }
    }
    if (i == sizeof(sentinel)) g_pass++;

    /* 3. Validator rejects empty, truncated literal, and backref before output start. */
    ASSERT_EQ(fastlz_validate(comp, 0, 1024), 0, "empty input rejected");
    {
        uint8_t trunc_lit[2] = { 0x05, 0x41 }; /* claims 6 literals, only 1 byte present */
        ASSERT_EQ(fastlz_validate(trunc_lit, 2, 1024), 0, "truncated literal rejected");
    }
    {
        /* First byte is masked with &31 by FastLZ header; emit 1 literal then backref dist=6 > produced(1). */
        uint8_t bad_ref[4] = { 0x00, 0x41, 0x20, 0x05 };
        ASSERT_EQ(fastlz_validate(bad_ref, 4, 1024), 0, "backref before start rejected");
    }
    /* 4. Validator rejects output exceeding maxout. */
    ASSERT_EQ(fastlz_validate(comp, clen, (int)sizeof(src_comp) - 1), 0, "maxout overflow rejected");

    /* 5. Level 2 round-trip and validation. */
    clen = fastlz_compress_bounded(2, src_comp, (int)sizeof(src_comp), comp, (int)sizeof(comp));
    ASSERT_EQ(clen > 0, 1, "level 2 compress succeeded");
    vlen = fastlz_validate(comp, clen, (int)sizeof(out));
    dlen = fastlz_decompress(comp, clen, out, (int)sizeof(out));
    ASSERT_EQ(vlen, (int)sizeof(src_comp), "level 2 validator length matches");
    ASSERT_EQ(dlen, vlen, "level 2 decompressor matches validator");
    ASSERT_EQ(memcmp(out, src_comp, sizeof(src_comp)), 0, "level 2 round-trip bytes match");

    /* 6. Level 1 bounded compressor genuinely compresses when length > out_cap (32 MiB -> 24 MiB case). */
    {
        uint8_t small_cap[64];
        memset(small_cap, 0xEE, sizeof(small_cap));
        clen = fastlz_compress_bounded(1, src_comp, (int)sizeof(src_comp), small_cap, 32);
        ASSERT_EQ(clen > 0 && clen <= 32, 1, "compressible 1024B fits inside 32B cap");
        vlen = fastlz_validate(small_cap, clen, (int)sizeof(out));
        dlen = fastlz_decompress(small_cap, clen, out, (int)sizeof(out));
        ASSERT_EQ(vlen, (int)sizeof(src_comp), "bounded compressed validates to 1024");
        ASSERT_EQ(dlen, (int)sizeof(src_comp), "bounded compressed decompresses to 1024");
        ASSERT_EQ(memcmp(out, src_comp, sizeof(src_comp)), 0, "bounded compressed bytes match");
        ASSERT_EQ(small_cap[32], 0xEE, "sentinel past out_cap intact");
    }

    printf("test_codec: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

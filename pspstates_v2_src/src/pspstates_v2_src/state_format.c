#include "state_format.h"

#include <string.h>

static const uint8_t SS_MAGIC_V1[SS_ENV_MAGIC_LEN] = {
    'S', 'H', 'S', 'T', 'V', '1', 0, 0
};

/* --- Minimal portable FIPS 180-4 SHA-256 (integrity check, not attestation) --- */

static const uint32_t K256[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

static uint32_t rotr32(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32U - n));
}

typedef struct Sha256Ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t buf[64];
    size_t buflen;
} Sha256Ctx;

static void sha256_init(Sha256Ctx *ctx)
{
    ctx->state[0] = 0x6a09e667U;
    ctx->state[1] = 0xbb67ae85U;
    ctx->state[2] = 0x3c6ef372U;
    ctx->state[3] = 0xa54ff53aU;
    ctx->state[4] = 0x510e527fU;
    ctx->state[5] = 0x9b05688cU;
    ctx->state[6] = 0x1f83d9abU;
    ctx->state[7] = 0x5be0cd19U;
    ctx->bitlen = 0;
    ctx->buflen = 0;
}

static uint32_t load_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

static void sha256_transform(Sha256Ctx *ctx, const uint8_t block[64])
{
    uint32_t w[16];
    uint32_t a, b, c, d, e, f, g, h;

#if defined(__GNUC__)
    if (((uintptr_t)block & 3U) == 0U) {
        const uint32_t *bw = (const uint32_t *)block;
        w[0]  = __builtin_bswap32(bw[0]);  w[1]  = __builtin_bswap32(bw[1]);
        w[2]  = __builtin_bswap32(bw[2]);  w[3]  = __builtin_bswap32(bw[3]);
        w[4]  = __builtin_bswap32(bw[4]);  w[5]  = __builtin_bswap32(bw[5]);
        w[6]  = __builtin_bswap32(bw[6]);  w[7]  = __builtin_bswap32(bw[7]);
        w[8]  = __builtin_bswap32(bw[8]);  w[9]  = __builtin_bswap32(bw[9]);
        w[10] = __builtin_bswap32(bw[10]); w[11] = __builtin_bswap32(bw[11]);
        w[12] = __builtin_bswap32(bw[12]); w[13] = __builtin_bswap32(bw[13]);
        w[14] = __builtin_bswap32(bw[14]); w[15] = __builtin_bswap32(bw[15]);
    } else
#endif
    {
        w[0]  = load_be32(block + 0);  w[1]  = load_be32(block + 4);
        w[2]  = load_be32(block + 8);  w[3]  = load_be32(block + 12);
        w[4]  = load_be32(block + 16); w[5]  = load_be32(block + 20);
        w[6]  = load_be32(block + 24); w[7]  = load_be32(block + 28);
        w[8]  = load_be32(block + 32); w[9]  = load_be32(block + 36);
        w[10] = load_be32(block + 40); w[11] = load_be32(block + 44);
        w[12] = load_be32(block + 48); w[13] = load_be32(block + 52);
        w[14] = load_be32(block + 56); w[15] = load_be32(block + 60);
    }

    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];

#define SS_SHA_STEP(WI, KI, A, B, C, D, E, F, G, H) do { \
    uint32_t S1_ = rotr32((E), 6) ^ rotr32((E), 11) ^ rotr32((E), 25); \
    uint32_t ch_ = ((E) & (F)) ^ ((~(E)) & (G)); \
    uint32_t t1_ = (H) + S1_ + ch_ + (KI) + (WI); \
    uint32_t S0_ = rotr32((A), 2) ^ rotr32((A), 13) ^ rotr32((A), 22); \
    uint32_t maj_ = ((A) & (B)) ^ ((A) & (C)) ^ ((B) & (C)); \
    (D) += t1_; \
    (H) = t1_ + S0_ + maj_; \
} while (0)

#define SS_SHA_EXP(I) ( \
    w[(I) & 15U] += \
        (rotr32(w[((I) + 1U) & 15U], 7) ^ rotr32(w[((I) + 1U) & 15U], 18) ^ (w[((I) + 1U) & 15U] >> 3)) + \
        w[((I) + 9U) & 15U] + \
        (rotr32(w[((I) + 14U) & 15U], 17) ^ rotr32(w[((I) + 14U) & 15U], 19) ^ (w[((I) + 14U) & 15U] >> 10)) \
)

#define SS_R0(I, A,B,C,D,E,F,G,H) SS_SHA_STEP(w[(I)], K256[(I)], A,B,C,D,E,F,G,H)
#define SS_R1(I, A,B,C,D,E,F,G,H) SS_SHA_STEP(SS_SHA_EXP((I)), K256[(I)], A,B,C,D,E,F,G,H)

    SS_R0(0,  a,b,c,d,e,f,g,h); SS_R0(1,  h,a,b,c,d,e,f,g);
    SS_R0(2,  g,h,a,b,c,d,e,f); SS_R0(3,  f,g,h,a,b,c,d,e);
    SS_R0(4,  e,f,g,h,a,b,c,d); SS_R0(5,  d,e,f,g,h,a,b,c);
    SS_R0(6,  c,d,e,f,g,h,a,b); SS_R0(7,  b,c,d,e,f,g,h,a);
    SS_R0(8,  a,b,c,d,e,f,g,h); SS_R0(9,  h,a,b,c,d,e,f,g);
    SS_R0(10, g,h,a,b,c,d,e,f); SS_R0(11, f,g,h,a,b,c,d,e);
    SS_R0(12, e,f,g,h,a,b,c,d); SS_R0(13, d,e,f,g,h,a,b,c);
    SS_R0(14, c,d,e,f,g,h,a,b); SS_R0(15, b,c,d,e,f,g,h,a);

    SS_R1(16, a,b,c,d,e,f,g,h); SS_R1(17, h,a,b,c,d,e,f,g);
    SS_R1(18, g,h,a,b,c,d,e,f); SS_R1(19, f,g,h,a,b,c,d,e);
    SS_R1(20, e,f,g,h,a,b,c,d); SS_R1(21, d,e,f,g,h,a,b,c);
    SS_R1(22, c,d,e,f,g,h,a,b); SS_R1(23, b,c,d,e,f,g,h,a);
    SS_R1(24, a,b,c,d,e,f,g,h); SS_R1(25, h,a,b,c,d,e,f,g);
    SS_R1(26, g,h,a,b,c,d,e,f); SS_R1(27, f,g,h,a,b,c,d,e);
    SS_R1(28, e,f,g,h,a,b,c,d); SS_R1(29, d,e,f,g,h,a,b,c);
    SS_R1(30, c,d,e,f,g,h,a,b); SS_R1(31, b,c,d,e,f,g,h,a);
    SS_R1(32, a,b,c,d,e,f,g,h); SS_R1(33, h,a,b,c,d,e,f,g);
    SS_R1(34, g,h,a,b,c,d,e,f); SS_R1(35, f,g,h,a,b,c,d,e);
    SS_R1(36, e,f,g,h,a,b,c,d); SS_R1(37, d,e,f,g,h,a,b,c);
    SS_R1(38, c,d,e,f,g,h,a,b); SS_R1(39, b,c,d,e,f,g,h,a);
    SS_R1(40, a,b,c,d,e,f,g,h); SS_R1(41, h,a,b,c,d,e,f,g);
    SS_R1(42, g,h,a,b,c,d,e,f); SS_R1(43, f,g,h,a,b,c,d,e);
    SS_R1(44, e,f,g,h,a,b,c,d); SS_R1(45, d,e,f,g,h,a,b,c);
    SS_R1(46, c,d,e,f,g,h,a,b); SS_R1(47, b,c,d,e,f,g,h,a);
    SS_R1(48, a,b,c,d,e,f,g,h); SS_R1(49, h,a,b,c,d,e,f,g);
    SS_R1(50, g,h,a,b,c,d,e,f); SS_R1(51, f,g,h,a,b,c,d,e);
    SS_R1(52, e,f,g,h,a,b,c,d); SS_R1(53, d,e,f,g,h,a,b,c);
    SS_R1(54, c,d,e,f,g,h,a,b); SS_R1(55, b,c,d,e,f,g,h,a);
    SS_R1(56, a,b,c,d,e,f,g,h); SS_R1(57, h,a,b,c,d,e,f,g);
    SS_R1(58, g,h,a,b,c,d,e,f); SS_R1(59, f,g,h,a,b,c,d,e);
    SS_R1(60, e,f,g,h,a,b,c,d); SS_R1(61, d,e,f,g,h,a,b,c);
    SS_R1(62, c,d,e,f,g,h,a,b); SS_R1(63, b,c,d,e,f,g,h,a);

#undef SS_R1
#undef SS_R0
#undef SS_SHA_EXP
#undef SS_SHA_STEP

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_update(Sha256Ctx *ctx, const uint8_t *data, size_t len)
{
    if (len == 0U) return;
    if (ctx->buflen > 0U) {
        size_t need = 64U - ctx->buflen;
        if (len < need) {
            memcpy(ctx->buf + ctx->buflen, data, len);
            ctx->buflen += len;
            return;
        }
        memcpy(ctx->buf + ctx->buflen, data, need);
        sha256_transform(ctx, ctx->buf);
        ctx->bitlen += 512U;
        ctx->buflen = 0U;
        data += need;
        len -= need;
    }
    while (len >= 64U) {
        sha256_transform(ctx, data);
        ctx->bitlen += 512U;
        data += 64U;
        len -= 64U;
    }
    if (len > 0U) {
        memcpy(ctx->buf, data, len);
        ctx->buflen = len;
    }
}

static void sha256_final(Sha256Ctx *ctx, uint8_t out[32])
{
    size_t i = ctx->buflen;
    ctx->buf[i++] = 0x80U;
    if (i > 56U) {
        while (i < 64U) ctx->buf[i++] = 0;
        sha256_transform(ctx, ctx->buf);
        i = 0;
    }
    while (i < 56U) ctx->buf[i++] = 0;

    ctx->bitlen += (uint64_t)ctx->buflen * 8U;
    ctx->buf[56] = (uint8_t)(ctx->bitlen >> 56);
    ctx->buf[57] = (uint8_t)(ctx->bitlen >> 48);
    ctx->buf[58] = (uint8_t)(ctx->bitlen >> 40);
    ctx->buf[59] = (uint8_t)(ctx->bitlen >> 32);
    ctx->buf[60] = (uint8_t)(ctx->bitlen >> 24);
    ctx->buf[61] = (uint8_t)(ctx->bitlen >> 16);
    ctx->buf[62] = (uint8_t)(ctx->bitlen >> 8);
    ctx->buf[63] = (uint8_t)(ctx->bitlen);
    sha256_transform(ctx, ctx->buf);

    for (i = 0; i < 8; i++) {
        out[i * 4 + 0] = (uint8_t)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }
}

void ss_sha256_two(
    const uint8_t *a, size_t a_len,
    const uint8_t *b, size_t b_len,
    uint8_t out_digest[SS_ENV_DIGEST_SIZE]
)
{
    Sha256Ctx ctx;
    sha256_init(&ctx);
    if (a != NULL && a_len > 0U) sha256_update(&ctx, a, a_len);
    if (b != NULL && b_len > 0U) sha256_update(&ctx, b, b_len);
    sha256_final(&ctx, out_digest);
}

/* --- Little-endian serialization helpers --- */

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static uint32_t get_le32(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

/* Fixed layout (total = 352 bytes; digest occupies final 32 bytes [320..351]). */
static void encode_header_body(const SsSnapshotHeader *hdr, uint8_t out[SS_ENV_HEADER_SIZE])
{
    size_t o = 0;
    memset(out, 0, SS_ENV_HEADER_SIZE);

    memcpy(out + o, SS_MAGIC_V1, SS_ENV_MAGIC_LEN); o += 8;         /* 0..7 */
    put_le32(out + o, SS_ENV_VERSION); o += 4;                       /* 8..11 */
    put_le32(out + o, SS_ENV_HEADER_SIZE); o += 4;                   /* 12..15 */
    put_le32(out + o, hdr->scope_global); o += 4;                    /* 16..19 */
    put_le32(out + o, hdr->slot_char); o += 4;                       /* 20..23 */
    put_le32(out + o, hdr->persistent_gen); o += 4;                  /* 24..27 */
    put_le32(out + o, hdr->env.devkit_version); o += 4;              /* 28..31 */
    put_le32(out + o, hdr->env.cfw_id); o += 4;                      /* 32..35 */
    put_le32(out + o, hdr->env.hw_model); o += 4;                    /* 36..39 */
    put_le32(out + o, hdr->env.layout_id); o += 4;                   /* 40..43 */
    put_le32(out + o, hdr->seg0.offset); o += 4;                     /* 44..47 */
    put_le32(out + o, hdr->seg0.comp_size); o += 4;                  /* 48..51 */
    put_le32(out + o, hdr->seg0.raw_size); o += 4;                   /* 52..55 */
    put_le32(out + o, hdr->seg1.offset); o += 4;                     /* 56..59 */
    put_le32(out + o, hdr->seg1.comp_size); o += 4;                  /* 60..63 */
    put_le32(out + o, hdr->seg1.raw_size); o += 4;                   /* 64..67 */

    /* Fixed-width string/digest fields (total 248 bytes -> ends at 316, 4 bytes pad -> 320). */
    memcpy(out + o, hdr->content_id, SS_ENV_FIELD_CONTENT_ID); o += SS_ENV_FIELD_CONTENT_ID; /* 68..131 */
    memcpy(out + o, hdr->env.install_token, SS_ENV_FIELD_TOKEN); o += SS_ENV_FIELD_TOKEN;    /* 132..163 */
    memcpy(out + o, hdr->env.profile_id, SS_ENV_FIELD_PROFILE); o += SS_ENV_FIELD_PROFILE;   /* 164..195 */
    memcpy(out + o, hdr->env.build_id, SS_ENV_FIELD_BUILD); o += SS_ENV_FIELD_BUILD;         /* 196..227 */
    memcpy(out + o, hdr->env.plugins_digest, SS_ENV_DIGEST_SIZE); o += SS_ENV_DIGEST_SIZE;   /* 228..259 */
    memcpy(out + o, hdr->env.driver_id, SS_ENV_FIELD_DRIVER); o += SS_ENV_FIELD_DRIVER;      /* 260..283 */
    memcpy(out + o, hdr->env.media_desc, SS_ENV_FIELD_MEDIA); o += SS_ENV_FIELD_MEDIA;       /* 284..315 */
    /* bytes 316..319 reserved zero; 320..351 sha256 */
    (void)o;
}

static void decode_header_body(const uint8_t in[SS_ENV_HEADER_SIZE], SsSnapshotHeader *hdr)
{
    size_t o = 8;
    memset(hdr, 0, sizeof(*hdr));

    hdr->version = get_le32(in + o); o += 4;
    hdr->header_size = get_le32(in + o); o += 4;
    hdr->scope_global = get_le32(in + o); o += 4;
    hdr->slot_char = get_le32(in + o); o += 4;
    hdr->persistent_gen = get_le32(in + o); o += 4;
    hdr->env.devkit_version = get_le32(in + o); o += 4;
    hdr->env.cfw_id = get_le32(in + o); o += 4;
    hdr->env.hw_model = get_le32(in + o); o += 4;
    hdr->env.layout_id = get_le32(in + o); o += 4;
    hdr->seg0.offset = get_le32(in + o); o += 4;
    hdr->seg0.comp_size = get_le32(in + o); o += 4;
    hdr->seg0.raw_size = get_le32(in + o); o += 4;
    hdr->seg1.offset = get_le32(in + o); o += 4;
    hdr->seg1.comp_size = get_le32(in + o); o += 4;
    hdr->seg1.raw_size = get_le32(in + o); o += 4;

    memcpy(hdr->content_id, in + o, SS_ENV_FIELD_CONTENT_ID); o += SS_ENV_FIELD_CONTENT_ID;
    hdr->content_id[SS_ENV_FIELD_CONTENT_ID - 1] = '\0';
    memcpy(hdr->env.install_token, in + o, SS_ENV_FIELD_TOKEN); o += SS_ENV_FIELD_TOKEN;
    hdr->env.install_token[SS_ENV_FIELD_TOKEN - 1] = '\0';
    memcpy(hdr->env.profile_id, in + o, SS_ENV_FIELD_PROFILE); o += SS_ENV_FIELD_PROFILE;
    hdr->env.profile_id[SS_ENV_FIELD_PROFILE - 1] = '\0';
    memcpy(hdr->env.build_id, in + o, SS_ENV_FIELD_BUILD); o += SS_ENV_FIELD_BUILD;
    hdr->env.build_id[SS_ENV_FIELD_BUILD - 1] = '\0';
    memcpy(hdr->env.plugins_digest, in + o, SS_ENV_DIGEST_SIZE); o += SS_ENV_DIGEST_SIZE;
    memcpy(hdr->env.driver_id, in + o, SS_ENV_FIELD_DRIVER); o += SS_ENV_FIELD_DRIVER;
    hdr->env.driver_id[SS_ENV_FIELD_DRIVER - 1] = '\0';
    memcpy(hdr->env.media_desc, in + o, SS_ENV_FIELD_MEDIA); o += SS_ENV_FIELD_MEDIA;
    hdr->env.media_desc[SS_ENV_FIELD_MEDIA - 1] = '\0';

    memcpy(hdr->sha256, in + (SS_ENV_HEADER_SIZE - SS_ENV_DIGEST_SIZE), SS_ENV_DIGEST_SIZE);
}

SsFormatStatus ss_env_seal(
    SsSnapshotHeader *hdr,
    const uint8_t *payload,
    size_t payload_len,
    uint8_t out_header[SS_ENV_HEADER_SIZE]
)
{
    uint32_t expected_total;

    if (hdr == NULL || payload == NULL || out_header == NULL) {
        return SS_FMT_ERR_INVALID_ARG;
    }
    if (hdr->seg0.comp_size == 0U || hdr->seg1.comp_size == 0U) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (hdr->seg0.comp_size > UINT32_MAX - hdr->seg1.comp_size) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    expected_total = hdr->seg0.comp_size + hdr->seg1.comp_size;
    if ((size_t)expected_total != payload_len) {
        return SS_FMT_ERR_STATE_INVALID;
    }

    hdr->version = SS_ENV_VERSION;
    hdr->header_size = SS_ENV_HEADER_SIZE;
    hdr->seg0.offset = SS_ENV_HEADER_SIZE;
    hdr->seg1.offset = SS_ENV_HEADER_SIZE + hdr->seg0.comp_size;

    encode_header_body(hdr, out_header);
    ss_sha256_two(out_header, SS_ENV_HEADER_SIZE - SS_ENV_DIGEST_SIZE,
                  payload, payload_len,
                  hdr->sha256);
    memcpy(out_header + (SS_ENV_HEADER_SIZE - SS_ENV_DIGEST_SIZE), hdr->sha256, SS_ENV_DIGEST_SIZE);
    return SS_FMT_OK;
}

SsFormatStatus ss_env_parse_and_validate(
    const uint8_t *data,
    size_t total_len,
    size_t max_allowed_len,
    uint32_t expected_seg0_raw,
    uint32_t expected_seg1_raw,
    SsSnapshotHeader *out_hdr
)
{
    SsSnapshotHeader hdr;
    uint8_t digest[SS_ENV_DIGEST_SIZE];
    uint32_t seg0_end;
    uint32_t seg1_end;

    if (out_hdr != NULL) {
        memset(out_hdr, 0, sizeof(*out_hdr));
    }
    if (data == NULL || out_hdr == NULL) {
        return SS_FMT_ERR_INVALID_ARG;
    }
    if (total_len > max_allowed_len) {
        return SS_FMT_ERR_STATE_TOO_LARGE;
    }
    if (total_len < SS_ENV_HEADER_SIZE) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (memcmp(data, SS_MAGIC_V1, SS_ENV_MAGIC_LEN) != 0) {
        return SS_FMT_ERR_STATE_INVALID;
    }

    decode_header_body(data, &hdr);

    if (hdr.version != SS_ENV_VERSION || hdr.header_size != SS_ENV_HEADER_SIZE) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (hdr.scope_global != 0U && hdr.scope_global != 1U) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (hdr.seg0.raw_size != expected_seg0_raw || hdr.seg1.raw_size != expected_seg1_raw) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (hdr.seg0.comp_size == 0U || hdr.seg1.comp_size == 0U) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (hdr.seg0.offset != SS_ENV_HEADER_SIZE) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (hdr.seg0.offset > UINT32_MAX - hdr.seg0.comp_size) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    seg0_end = hdr.seg0.offset + hdr.seg0.comp_size;
    if (hdr.seg1.offset != seg0_end) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    if (hdr.seg1.offset > UINT32_MAX - hdr.seg1.comp_size) {
        return SS_FMT_ERR_STATE_INVALID;
    }
    seg1_end = hdr.seg1.offset + hdr.seg1.comp_size;
    if ((size_t)seg1_end != total_len) {
        return SS_FMT_ERR_STATE_INVALID;
    }

    /* Verify SHA-256 over canonical header without digest + payload bytes. */
    ss_sha256_two(data, SS_ENV_HEADER_SIZE - SS_ENV_DIGEST_SIZE,
                  data + SS_ENV_HEADER_SIZE, total_len - SS_ENV_HEADER_SIZE,
                  digest);
    if (memcmp(digest, hdr.sha256, SS_ENV_DIGEST_SIZE) != 0) {
        return SS_FMT_ERR_STATE_INVALID;
    }

    *out_hdr = hdr;
    return SS_FMT_OK;
}

static int fixed_str_eq(const char *a, const char *b, size_t max_len)
{
    return strncmp(a, b, max_len) == 0;
}

SsFormatStatus ss_env_check_compatible(
    const SsSnapshotHeader *hdr,
    const SsEnvIdentity *current_env,
    int expect_global,
    char expected_slot_char,
    const char *expected_content_id
)
{
    if (hdr == NULL || current_env == NULL) {
        return SS_FMT_ERR_INVALID_ARG;
    }
    if ((int)hdr->scope_global != (expect_global ? 1 : 0)) {
        return SS_FMT_ERR_STATE_INCOMPATIBLE;
    }
    if ((char)hdr->slot_char != expected_slot_char) {
        return SS_FMT_ERR_STATE_INCOMPATIBLE;
    }
    if (!expect_global) {
        if (expected_content_id == NULL ||
            !fixed_str_eq(hdr->content_id, expected_content_id, SS_ENV_FIELD_CONTENT_ID)) {
            return SS_FMT_ERR_STATE_INCOMPATIBLE;
        }
    }

    /* Every environment/media/plugin identity field must match, including global slots. */
    if (hdr->env.devkit_version != current_env->devkit_version ||
        hdr->env.cfw_id != current_env->cfw_id ||
        hdr->env.hw_model != current_env->hw_model ||
        hdr->env.layout_id != current_env->layout_id ||
        !fixed_str_eq(hdr->env.install_token, current_env->install_token, SS_ENV_FIELD_TOKEN) ||
        !fixed_str_eq(hdr->env.profile_id, current_env->profile_id, SS_ENV_FIELD_PROFILE) ||
        !fixed_str_eq(hdr->env.build_id, current_env->build_id, SS_ENV_FIELD_BUILD) ||
        memcmp(hdr->env.plugins_digest, current_env->plugins_digest, SS_ENV_DIGEST_SIZE) != 0 ||
        !fixed_str_eq(hdr->env.driver_id, current_env->driver_id, SS_ENV_FIELD_DRIVER) ||
        !fixed_str_eq(hdr->env.media_desc, current_env->media_desc, SS_ENV_FIELD_MEDIA)) {
        return SS_FMT_ERR_STATE_INCOMPATIBLE;
    }

    return SS_FMT_OK;
}

#ifndef SHADOWSTATES_STATE_FORMAT_H
#define SHADOWSTATES_STATE_FORMAT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Envelope v1 magic: "SHSTV1\0\0" (legacy v2 0xDADADADA/0x33333333 is strictly rejected). */
#define SS_ENV_MAGIC_LEN 8
#define SS_ENV_VERSION 1U
#define SS_ENV_HEADER_SIZE 352U
#define SS_ENV_DIGEST_SIZE 32U

/* Expected expanded segment sizes for the initial 64 MiB PSP profile. */
#define SS_SEG0_RAW_BYTES (32U * 1024U * 1024U)
#define SS_SEG1_RAW_BYTES (4U * 1024U * 1024U)

/* Maximum staging buffer size allowed for header + both compressed streams. */
#define SS_MAX_ENVELOPE_BYTES (28U * 1024U * 1024U)

#define SS_ENV_FIELD_CONTENT_ID 64
#define SS_ENV_FIELD_TOKEN 32
#define SS_ENV_FIELD_PROFILE 32
#define SS_ENV_FIELD_BUILD 32
#define SS_ENV_FIELD_DRIVER 24
#define SS_ENV_FIELD_MEDIA 32

typedef enum SsFormatStatus {
    SS_FMT_OK = 0,
    SS_FMT_ERR_INVALID_ARG = 1,
    SS_FMT_ERR_STATE_INVALID = 2,
    SS_FMT_ERR_STATE_INCOMPATIBLE = 3,
    SS_FMT_ERR_STATE_TOO_LARGE = 4
} SsFormatStatus;

typedef struct SsEnvSegment {
    uint32_t offset;
    uint32_t comp_size;
    uint32_t raw_size;
} SsEnvSegment;

/* Identity of the running environment compared strictly on load (even for global slots). */
typedef struct SsEnvIdentity {
    uint32_t devkit_version;
    uint32_t cfw_id;
    uint32_t hw_model;
    uint32_t layout_id;
    char install_token[SS_ENV_FIELD_TOKEN];
    char profile_id[SS_ENV_FIELD_PROFILE];
    char build_id[SS_ENV_FIELD_BUILD];
    uint8_t plugins_digest[SS_ENV_DIGEST_SIZE];
    char driver_id[SS_ENV_FIELD_DRIVER];
    char media_desc[SS_ENV_FIELD_MEDIA];
} SsEnvIdentity;

/* Parsed/serializable SnapshotEnvelope v1 header. */
typedef struct SsSnapshotHeader {
    uint32_t version;
    uint32_t header_size;
    uint32_t scope_global;          /* 0 = local slot, 1 = global slot */
    uint32_t slot_char;
    uint32_t persistent_gen;
    char content_id[SS_ENV_FIELD_CONTENT_ID];
    SsEnvIdentity env;
    SsEnvSegment seg0;
    SsEnvSegment seg1;
    uint8_t sha256[SS_ENV_DIGEST_SIZE];
} SsSnapshotHeader;

/* Compute SHA-256 digest (FIPS 180-4) for accidental-corruption integrity checking. */
void ss_sha256_two(
    const uint8_t *a, size_t a_len,
    const uint8_t *b, size_t b_len,
    uint8_t out_digest[SS_ENV_DIGEST_SIZE]
);

/* Serialize header (including computed SHA-256 over canonical header + payload) into out_buf[SS_ENV_HEADER_SIZE]. */
SsFormatStatus ss_env_seal(
    SsSnapshotHeader *hdr,
    const uint8_t *payload,
    size_t payload_len,
    uint8_t out_header[SS_ENV_HEADER_SIZE]
);

/* Parse and validate complete envelope bytes (header + segments + SHA-256 + bounds). */
SsFormatStatus ss_env_parse_and_validate(
    const uint8_t *data,
    size_t total_len,
    size_t max_allowed_len,
    uint32_t expected_seg0_raw,
    uint32_t expected_seg1_raw,
    SsSnapshotHeader *out_hdr
);

/* Verify strict compatibility between a parsed header and the current environment.
 * Global slots ignore content_id only; every environment/media/plugin field must match. */
SsFormatStatus ss_env_check_compatible(
    const SsSnapshotHeader *hdr,
    const SsEnvIdentity *current_env,
    int expect_global,
    char expected_slot_char,
    const char *expected_content_id
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_FORMAT_H */

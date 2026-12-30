#ifndef SHADOWSTATES_STATE_FEEDBACK_H
#define SHADOWSTATES_STATE_FEEDBACK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SS-17: retain feedback visible for at least 3000 ms (and until combo release). */
#define SS_FEEDBACK_MIN_TTL_MS 3000U

typedef enum SsFeedbackCode {
    SS_FB_SAVED = 0,
    SS_FB_LOADED = 1,
    SS_FB_UNSUPPORTED_ENV = 2,
    SS_FB_HOOK_MISMATCH = 3,
    SS_FB_RAM_UNAVAILABLE = 4,
    SS_FB_CACHE_CONFLICT = 5,
    SS_FB_BUSY = 6,
    SS_FB_INVALID_REQUEST = 7,
    SS_FB_STORAGE_UNAVAILABLE = 8,
    SS_FB_NO_SPACE = 9,
    SS_FB_SPACE_UNKNOWN = 10,
    SS_FB_SLOT_NOT_FOUND = 11,
    SS_FB_STATE_INVALID = 12,
    SS_FB_STATE_INCOMPATIBLE = 13,
    SS_FB_STATE_TOO_LARGE = 14,
    SS_FB_IO_ERROR = 15,
    SS_FB_IO_TIMEOUT = 16,
    SS_FB_SUSPEND_FAILED = 17
} SsFeedbackCode;

typedef struct SsFeedbackState {
    int visible;
    SsFeedbackCode code;
    uint32_t generation;
    uint64_t shown_at_ms;
    int combo_held;
} SsFeedbackState;

/* Return exact PT-BR user-facing message for a feedback code. */
const char *ss_feedback_message(SsFeedbackCode code);

void ss_feedback_init(SsFeedbackState *st);
void ss_feedback_show(SsFeedbackState *st, SsFeedbackCode code, uint32_t generation, uint64_t now_ms, int combo_held);
void ss_feedback_set_combo_held(SsFeedbackState *st, int combo_held);

/* Return 1 if message should still be displayed at now_ms. */
int ss_feedback_is_visible(const SsFeedbackState *st, uint64_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_STATE_FEEDBACK_H */

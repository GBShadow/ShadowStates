#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "state_operation.h"
#include "controls_home.h"
#include "state_diagnostics.h"
#include "state_feedback.h"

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
    /* --- T15: Operation coordinator --- */
    {
        SsOpCoordinator c;
        uint32_t gen = 0, gen2 = 0;
        int i;

        ss_op_init(&c);
        ASSERT_EQ(ss_op_submit(&c, SS_OP_KIND_SAVE, 0, 'x', "ms0:/a.bin", &gen), SS_OP_ERR_DISABLED, "submit while disabled rejected");

        ss_op_enable(&c);
        ASSERT_EQ(ss_op_submit(&c, SS_OP_KIND_SAVE, 0, 'x', "ms0:/a.bin", &gen), SS_OP_OK, "first save accepted");
        ASSERT_EQ(ss_op_submit(&c, SS_OP_KIND_LOAD, 0, 'u', "ms0:/b.bin", &gen2), SS_OP_ERR_BUSY, "concurrent op rejected with BUSY");
        ASSERT_EQ(c.active.generation, gen, "BUSY preserves active generation");
        ASSERT_EQ(ss_op_advance(&c, gen, SS_OP_RESTORE), SS_OP_ERR_INVALID_TRANSITION, "save cannot jump to restore");
        ASSERT_EQ(ss_op_advance(&c, gen, SS_OP_CAPTURE), SS_OP_OK, "save preflight->capture");
        ASSERT_EQ(ss_op_advance(&c, gen, SS_OP_PERSIST), SS_OP_OK, "save capture->persist");
        ASSERT_EQ(ss_op_finish(&c, gen, 0), SS_OP_OK, "save finishes cleanly");

        /* 10 sequential load cycles without losing worker state (SS-14). */
        for (i = 0; i < 10; i++) {
            ASSERT_EQ(ss_op_submit(&c, SS_OP_KIND_LOAD, 0, 'u', "ms0:/s.bin", &gen), SS_OP_OK, "seq load accepted");
            ASSERT_EQ(ss_op_advance(&c, gen, SS_OP_RESTORE), SS_OP_OK, "seq load preflight->restore");
            ASSERT_EQ(ss_op_finish(&c, gen, 0), SS_OP_OK, "seq load finishes");
        }
        ASSERT_EQ(c.completed_count, 11U, "total 11 completed ops");

        /* Cancel blocks next transition and cleanly returns to IDLE. */
        ASSERT_EQ(ss_op_submit(&c, SS_OP_KIND_SAVE, 1, 's', "ms0:/g.bin", &gen), SS_OP_OK, "cancel test save");
        ASSERT_EQ(ss_op_request_cancel(&c, gen), SS_OP_OK, "cancel requested");
        ASSERT_EQ(ss_op_advance(&c, gen, SS_OP_CAPTURE), SS_OP_ERR_CANCELLED, "cancelled op cannot advance");
        ASSERT_EQ(ss_op_finish(&c, gen, -1), SS_OP_OK, "cancelled op finishes");
        ss_op_disable(&c);
        ASSERT_EQ(c.phase, SS_OP_DISABLED, "disable returns to DISABLED");
    }

    /* --- T16: HOME controls (36 valid combos + ambiguities + edge latch) --- */
    {
        static const uint32_t slot_btns[9] = {
            SS_BTN_UP, SS_BTN_DOWN, SS_BTN_LEFT, SS_BTN_RIGHT,
            SS_BTN_SQUARE, SS_BTN_TRIANGLE, SS_BTN_CROSS, SS_BTN_CIRCLE, SS_BTN_START
        };
        static const char slot_chars[9] = { 'u','d','l','r','q','t','x','c','s' };
        SsCtrlState st;
        SsCtrlEvent ev;
        size_t i;
        int valid_count = 0;

        ss_ctrl_init(&st);
        for (i = 0; i < 9U; i++) {
            uint32_t trig;
            int g;
            for (g = 0; g < 2; g++) {
                for (trig = 0; trig < 2; trig++) {
                    uint32_t mask = SS_BTN_HOME | slot_btns[i] |
                                    (trig ? SS_BTN_RTRIGGER : SS_BTN_LTRIGGER) |
                                    (g ? SS_BTN_SELECT : 0U);
                    ss_ctrl_init(&st);
                    if (ss_ctrl_poll(&st, mask, 0, &ev)) {
                        if (ev.slot_char == slot_chars[i] &&
                            ev.is_global == g &&
                            ev.kind == (trig ? SS_CTRL_SAVE : SS_CTRL_LOAD)) {
                            valid_count++;
                        }
                    }
                }
            }
        }
        ASSERT_EQ(valid_count, 36, "all 36 HOME combinations map accurately");

        /* HOME closed, L+R simultaneous, multiple slot buttons rejected. */
        ss_ctrl_init(&st);
        ASSERT_EQ(ss_ctrl_poll(&st, SS_BTN_RTRIGGER | SS_BTN_CROSS, 0, &ev), 0, "HOME closed ignored");
        ASSERT_EQ(ss_ctrl_poll(&st, SS_BTN_HOME | SS_BTN_LTRIGGER | SS_BTN_RTRIGGER | SS_BTN_CROSS, 0, &ev), 0, "L+R rejected");
        ASSERT_EQ(ss_ctrl_poll(&st, SS_BTN_HOME | SS_BTN_RTRIGGER | SS_BTN_CROSS | SS_BTN_CIRCLE, 0, &ev), 0, "multi-slot rejected");

        /* Edge trigger: held combo emits once until released. */
        ASSERT_EQ(ss_ctrl_poll(&st, SS_BTN_HOME | SS_BTN_RTRIGGER | SS_BTN_CROSS, 0, &ev), 1, "first edge triggers");
        ASSERT_EQ(ss_ctrl_poll(&st, SS_BTN_HOME | SS_BTN_RTRIGGER | SS_BTN_CROSS, 0, &ev), 0, "held combo suppressed");
        ASSERT_EQ(ss_ctrl_poll(&st, SS_BTN_HOME, 0, &ev), 0, "release clears latch");
        ASSERT_EQ(ss_ctrl_poll(&st, SS_BTN_HOME | SS_BTN_RTRIGGER | SS_BTN_CROSS, 0, &ev), 1, "second press triggers");
    }

    /* --- T19: Bounded opt-in diagnostics (4 KiB/op, 256 KiB/file) --- */
    {
        SsDiagState ds;
        SsDiagRecord rec = { 1U, 0, 2, "661-ark4-2000", 'x', 12345U, 42U };
        char line[128];
        size_t n;

        ss_diag_init(&ds, 0);
        ASSERT_EQ(ss_diag_format_record(&ds, &rec, line, sizeof(line)), 0U, "disabled diag emits zero");

        ss_diag_init(&ds, 1);
        n = ss_diag_format_record(&ds, &rec, line, sizeof(line));
        ASSERT_EQ(n > 0U, 1, "enabled diag emits line");
        ASSERT_EQ(strstr(line, "install_token") == NULL, 1, "diag omits install token");

        ds.op_bytes_used = SS_DIAG_MAX_OP_BYTES;
        ASSERT_EQ(ss_diag_format_record(&ds, &rec, line, sizeof(line)), 0U, "4 KiB/op cap enforced");

        ss_diag_begin_op(&ds);
        ds.file_bytes_used = SS_DIAG_MAX_FILE_BYTES;
        ASSERT_EQ(ss_diag_format_record(&ds, &rec, line, sizeof(line)), 0U, "256 KiB/file cap enforced");
    }

    /* --- T21: PT-BR feedback messages and retention TTL --- */
    {
        SsFeedbackState fb;
        ss_feedback_init(&fb);
        ASSERT_EQ(strcmp(ss_feedback_message(SS_FB_SAVED), "Estado salvo"), 0, "saved message PT-BR");
        ASSERT_EQ(strcmp(ss_feedback_message(SS_FB_SLOT_NOT_FOUND), "Slot vazio"), 0, "slot empty message PT-BR");
        ASSERT_EQ(strcmp(ss_feedback_message(SS_FB_STATE_INCOMPATIBLE), "Estado incompatível"), 0, "incompatible message PT-BR");
        ASSERT_EQ(strcmp(ss_feedback_message(SS_FB_CACHE_CONFLICT), "Configuração de cache não compatível"), 0, "cache message PT-BR");

        ss_feedback_show(&fb, SS_FB_SAVED, 1U, 1000U, 1);
        ASSERT_EQ(ss_feedback_is_visible(&fb, 5000U), 1, "visible while combo held past TTL");
        ss_feedback_set_combo_held(&fb, 0);
        ASSERT_EQ(ss_feedback_is_visible(&fb, 3999U), 1, "visible inside 3s TTL");
        ASSERT_EQ(ss_feedback_is_visible(&fb, 4000U), 0, "hidden at 3s TTL expiry after release");
    }

    printf("test_runtime: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

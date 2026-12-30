#include "controls_home.h"

#include <string.h>

typedef struct SlotMapEntry {
    uint32_t mask;
    char code;
} SlotMapEntry;

static const SlotMapEntry SLOT_MAP[9] = {
    { SS_BTN_UP,       'u' },
    { SS_BTN_DOWN,     'd' },
    { SS_BTN_LEFT,     'l' },
    { SS_BTN_RIGHT,    'r' },
    { SS_BTN_SQUARE,   'q' },
    { SS_BTN_TRIANGLE, 't' },
    { SS_BTN_CROSS,    'x' },
    { SS_BTN_CIRCLE,   'c' },
    { SS_BTN_START,    's' }
};

void ss_ctrl_init(SsCtrlState *st)
{
    if (st != NULL) {
        st->combo_latched = 0;
    }
}

int ss_ctrl_poll(
    SsCtrlState *st,
    uint32_t buttons,
    int operation_busy,
    SsCtrlEvent *out_event
)
{
    int has_l;
    int has_r;
    int slot_matches = 0;
    char slot_char = '\0';
    uint32_t slot_mask = 0;
    size_t i;

    if (out_event != NULL) {
        memset(out_event, 0, sizeof(*out_event));
    }
    if (st == NULL || out_event == NULL) {
        return 0;
    }

    /* Reset latch once triggers/HOME are released. */
    if ((buttons & SS_BTN_HOME) == 0U ||
        ((buttons & SS_BTN_LTRIGGER) == 0U && (buttons & SS_BTN_RTRIGGER) == 0U)) {
        st->combo_latched = 0;
        return 0;
    }

    has_l = (buttons & SS_BTN_LTRIGGER) != 0U;
    has_r = (buttons & SS_BTN_RTRIGGER) != 0U;

    /* Reject ambiguous L+R simultaneous press. */
    if (has_l && has_r) {
        return 0;
    }

    for (i = 0; i < 9U; i++) {
        if ((buttons & SLOT_MAP[i].mask) != 0U) {
            slot_matches++;
            slot_char = SLOT_MAP[i].code;
            slot_mask = SLOT_MAP[i].mask;
        }
    }

    /* Require exactly one slot button pressed. */
    if (slot_matches != 1) {
        return 0;
    }

    /* Edge-trigger: ignore combo held down from previous poll. */
    if (st->combo_latched) {
        return 0;
    }

    st->combo_latched = 1;

    if (operation_busy) {
        return 0;
    }

    out_event->kind = has_r ? SS_CTRL_SAVE : SS_CTRL_LOAD;
    out_event->is_global = (buttons & SS_BTN_SELECT) != 0U;
    out_event->slot_char = slot_char;
    out_event->consume_mask = (has_r ? SS_BTN_RTRIGGER : SS_BTN_LTRIGGER) |
                              slot_mask |
                              (out_event->is_global ? SS_BTN_SELECT : 0U);
    return 1;
}

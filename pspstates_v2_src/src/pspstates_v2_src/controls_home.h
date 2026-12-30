#ifndef SHADOWSTATES_CONTROLS_HOME_H
#define SHADOWSTATES_CONTROLS_HOME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PSP controller button masks (matching pspctrl.h). */
#define SS_BTN_SELECT   0x000001U
#define SS_BTN_START    0x000008U
#define SS_BTN_UP       0x000010U
#define SS_BTN_RIGHT    0x000020U
#define SS_BTN_DOWN     0x000040U
#define SS_BTN_LEFT     0x000080U
#define SS_BTN_LTRIGGER 0x000100U
#define SS_BTN_RTRIGGER 0x000200U
#define SS_BTN_TRIANGLE 0x001000U
#define SS_BTN_CIRCLE   0x002000U
#define SS_BTN_CROSS    0x004000U
#define SS_BTN_SQUARE   0x008000U
#define SS_BTN_HOME     0x010000U

typedef enum SsCtrlActionKind {
    SS_CTRL_NONE = 0,
    SS_CTRL_SAVE = 1,
    SS_CTRL_LOAD = 2
} SsCtrlActionKind;

typedef struct SsCtrlEvent {
    SsCtrlActionKind kind;
    int is_global;
    char slot_char;
    uint32_t consume_mask;
} SsCtrlEvent;

typedef struct SsCtrlState {
    int combo_latched;
} SsCtrlState;

void ss_ctrl_init(SsCtrlState *st);

/* Decode one controller poll edge without performing any I/O.
 * Rejects HOME closed, L+R simultaneous, multiple slot buttons, and held combos. */
int ss_ctrl_poll(
    SsCtrlState *st,
    uint32_t buttons,
    int operation_busy,
    SsCtrlEvent *out_event
);

#ifdef __cplusplus
}
#endif

#endif /* SHADOWSTATES_CONTROLS_HOME_H */

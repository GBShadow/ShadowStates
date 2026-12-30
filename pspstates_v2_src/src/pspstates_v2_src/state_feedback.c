#include "state_feedback.h"

#include <stddef.h>

const char *ss_feedback_message(SsFeedbackCode code)
{
    switch (code) {
        case SS_FB_SAVED:               return "Estado salvo";
        case SS_FB_LOADED:              return "Estado carregado";
        case SS_FB_UNSUPPORTED_ENV:     return "Ambiente não compatível";
        case SS_FB_HOOK_MISMATCH:       return "Não foi possível ativar os controles";
        case SS_FB_RAM_UNAVAILABLE:     return "Memória estendida indisponível";
        case SS_FB_CACHE_CONFLICT:      return "Configuração de cache não compatível";
        case SS_FB_BUSY:                return "Operação em andamento";
        case SS_FB_INVALID_REQUEST:     return "Comando ou título inválido";
        case SS_FB_STORAGE_UNAVAILABLE: return "Armazenamento indisponível";
        case SS_FB_NO_SPACE:            return "Espaço insuficiente";
        case SS_FB_SPACE_UNKNOWN:       return "Não foi possível verificar o espaço";
        case SS_FB_SLOT_NOT_FOUND:      return "Slot vazio";
        case SS_FB_STATE_INVALID:       return "Estado inválido";
        case SS_FB_STATE_INCOMPATIBLE:  return "Estado incompatível";
        case SS_FB_STATE_TOO_LARGE:     return "Estado excede a memória disponível";
        case SS_FB_IO_ERROR:            return "Não foi possível salvar/carregar o estado";
        case SS_FB_IO_TIMEOUT:          return "Tempo de gravação excedido";
        case SS_FB_SUSPEND_FAILED:      return "Suspensão não concluída";
        default:                        return "Não foi possível salvar/carregar o estado";
    }
}

void ss_feedback_init(SsFeedbackState *st)
{
    if (st != NULL) {
        st->visible = 0;
        st->code = SS_FB_INVALID_REQUEST;
        st->generation = 0U;
        st->shown_at_ms = 0U;
        st->combo_held = 0;
    }
}

void ss_feedback_show(SsFeedbackState *st, SsFeedbackCode code, uint32_t generation, uint64_t now_ms, int combo_held)
{
    if (st != NULL) {
        st->visible = 1;
        st->code = code;
        st->generation = generation;
        st->shown_at_ms = now_ms;
        st->combo_held = combo_held ? 1 : 0;
    }
}

void ss_feedback_set_combo_held(SsFeedbackState *st, int combo_held)
{
    if (st != NULL) {
        st->combo_held = combo_held ? 1 : 0;
    }
}

int ss_feedback_is_visible(const SsFeedbackState *st, uint64_t now_ms)
{
    if (st == NULL || !st->visible) {
        return 0;
    }
    if (st->combo_held) {
        return 1;
    }
    if (now_ms >= st->shown_at_ms && (now_ms - st->shown_at_ms) < (uint64_t)SS_FEEDBACK_MIN_TTL_MS) {
        return 1;
    }
    return 0;
}

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "runtime_hooks.h"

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

#define ASSERT_U32(actual, expected, msg) do { \
    if ((uint32_t)(actual) != (uint32_t)(expected)) { \
        fprintf(stderr, "FAIL: %s (line %d): expected 0x%08X, got 0x%08X\n", (msg), __LINE__, (unsigned)(expected), (unsigned)(actual)); \
        g_fail++; \
    } else { \
        g_pass++; \
    } \
} while (0)

#define IMPOSE_BASE 0x08800000U
#define POWER_BASE  0x08810000U
#define MEM_WORDS   8

typedef struct FakeMem {
    uint32_t impose[MEM_WORDS];
    uint32_t power[MEM_WORDS];
    int write_count;
    int fail_on_write;
    int cache_clears;
    int fail_set_handler;
    int fail_restore_handler;
    void *current_handler;
} FakeMem;

static uint32_t *resolve_word(FakeMem *m, uint32_t addr)
{
    if (addr >= IMPOSE_BASE && addr < IMPOSE_BASE + MEM_WORDS * 4U && (addr & 3U) == 0U) {
        return &m->impose[(addr - IMPOSE_BASE) / 4U];
    }
    if (addr >= POWER_BASE && addr < POWER_BASE + MEM_WORDS * 4U && (addr & 3U) == 0U) {
        return &m->power[(addr - POWER_BASE) / 4U];
    }
    return NULL;
}

static int fake_read(void *ctx, uint32_t addr, uint32_t *out_word)
{
    uint32_t *p = resolve_word((FakeMem *)ctx, addr);
    if (p == NULL) return -1;
    *out_word = *p;
    return 0;
}

static int fake_write(void *ctx, uint32_t addr, uint32_t word)
{
    FakeMem *m = (FakeMem *)ctx;
    uint32_t *p = resolve_word(m, addr);
    if (p == NULL) return -1;
    m->write_count++;
    if (m->fail_on_write > 0 && m->write_count == m->fail_on_write) {
        return -1;
    }
    *p = word;
    return 0;
}

static void fake_clear_caches(void *ctx)
{
    ((FakeMem *)ctx)->cache_clears++;
}

static int fake_set_handler(void *ctx, void *handler, void **out_prev)
{
    FakeMem *m = (FakeMem *)ctx;
    if (m->fail_set_handler) return -1;
    *out_prev = m->current_handler;
    m->current_handler = handler;
    return 0;
}

static int fake_restore_handler(void *ctx, void *expected_current, void *prev)
{
    FakeMem *m = (FakeMem *)ctx;
    if (m->fail_restore_handler || m->current_handler != expected_current) {
        return -1;
    }
    m->current_handler = prev;
    return 0;
}

static int dummy_prev_handler(void) { return 1; }
static int dummy_our_handler(void) { return 2; }
static int dummy_foreign_handler(void) { return 3; }

static void init_fixture(FakeMem *m, SsHookBackend *b, SsProfilePlan *plan)
{
    memset(m, 0, sizeof(*m));
    m->impose[2] = 0xAFB00010U;
    m->impose[3] = 0x00808021U;
    m->power[1] = 0x27BDFFD0U;
    m->power[2] = 0xAFBF0024U;
    m->current_handler = (void *)dummy_prev_handler;

    memset(b, 0, sizeof(*b));
    b->ctx = m;
    b->read_word = fake_read;
    b->write_word = fake_write;
    b->clear_caches = fake_clear_caches;
    b->set_start_handler = fake_set_handler;
    b->restore_start_handler = fake_restore_handler;

    memset(plan, 0, sizeof(*plan));
    plan->applicable = 1;
    plan->impose.valid = 1;
    plan->impose.module_name = "sceImpose_Driver";
    plan->impose.target_addr = IMPOSE_BASE + 8U;
    plan->impose.orig_words[0] = 0xAFB00010U;
    plan->impose.orig_words[1] = 0x00808021U;

    plan->power.valid = 1;
    plan->power.module_name = "scePower_Service";
    plan->power.target_addr = POWER_BASE + 4U;
    plan->power.orig_words[0] = 0x27BDFFD0U;
    plan->power.orig_words[1] = 0xAFBF0024U;
}

int main(void)
{
    FakeMem m;
    SsHookBackend b;
    SsProfilePlan plan;
    SsHookTxn txn;
    uint32_t exp_impose[2];
    uint32_t exp_power[2];

    ss_encode_mips_jump_stub(0x08901234U, exp_impose);
    ss_encode_mips_jump_stub(0x08905678U, exp_power);

    /* 1. Rejected plan performs zero writes. */
    init_fixture(&m, &b, &plan);
    ss_hook_txn_init(&txn);
    plan.applicable = 0;
    ASSERT_EQ(ss_hook_install_plan(&txn, &b, &plan, 0x08901234U, 0x08905678U, (void *)dummy_our_handler),
              SS_HOOK_ERR_PLAN_REJECTED, "rejected plan refused");
    ASSERT_EQ(m.write_count, 0, "zero writes on rejected plan");
    ASSERT_EQ(m.current_handler == (void *)dummy_prev_handler, 1, "handler untouched on rejected plan");

    /* 2. Pre-write conflict detected without touching memory. */
    init_fixture(&m, &b, &plan);
    ss_hook_txn_init(&txn);
    m.power[1] = 0xDEADBEEFU;
    ASSERT_EQ(ss_hook_install_plan(&txn, &b, &plan, 0x08901234U, 0x08905678U, (void *)dummy_our_handler),
              SS_HOOK_ERR_CONFLICT, "conflict detected before write");
    ASSERT_EQ(m.write_count, 0, "zero writes on conflict");
    ASSERT_U32(m.impose[2], 0xAFB00010U, "impose untouched on power conflict");

    /* 3. Failure on step 2 (power patch write) rolls back step 1 (impose patch). */
    init_fixture(&m, &b, &plan);
    ss_hook_txn_init(&txn);
    m.fail_on_write = 3; /* 1=impose0, 2=impose1, 3=power0 fails */
    ASSERT_EQ(ss_hook_install_plan(&txn, &b, &plan, 0x08901234U, 0x08905678U, (void *)dummy_our_handler),
              SS_HOOK_ERR_WRITE_FAILED, "step 2 write failure reported");
    ASSERT_U32(m.impose[2], 0xAFB00010U, "impose word 0 rolled back");
    ASSERT_U32(m.impose[3], 0x00808021U, "impose word 1 rolled back");
    ASSERT_U32(m.power[1], 0x27BDFFD0U, "power word 0 unchanged");
    ASSERT_EQ(m.current_handler == (void *)dummy_prev_handler, 1, "handler unchanged on step 2 fail");
    ASSERT_EQ(txn.active, 0, "txn inactive after rollback");

    /* 4. Failure on step 3 (set_start_handler) rolls back both patches. */
    init_fixture(&m, &b, &plan);
    ss_hook_txn_init(&txn);
    m.fail_set_handler = 1;
    ASSERT_EQ(ss_hook_install_plan(&txn, &b, &plan, 0x08901234U, 0x08905678U, (void *)dummy_our_handler),
              SS_HOOK_ERR_HANDLER_FAILED, "handler failure reported");
    ASSERT_U32(m.impose[2], 0xAFB00010U, "impose word 0 rolled back after handler fail");
    ASSERT_U32(m.power[1], 0x27BDFFD0U, "power word 0 rolled back after handler fail");
    ASSERT_EQ(txn.active, 0, "txn inactive after handler fail");

    /* 5. Full install, double-install refusal, clean uninstall, idempotent second uninstall. */
    init_fixture(&m, &b, &plan);
    ss_hook_txn_init(&txn);
    ASSERT_EQ(ss_hook_install_plan(&txn, &b, &plan, 0x08901234U, 0x08905678U, (void *)dummy_our_handler),
              SS_HOOK_OK, "full install succeeds");
    ASSERT_U32(m.impose[2], exp_impose[0], "impose jump written");
    ASSERT_U32(m.impose[3], exp_impose[1], "impose delay slot nop written");
    ASSERT_U32(m.power[1], exp_power[0], "power jump written");
    ASSERT_EQ(m.current_handler == (void *)dummy_our_handler, 1, "our handler installed");
    ASSERT_EQ(txn.previous_handler == (void *)dummy_prev_handler, 1, "previous handler chained");
    ASSERT_EQ(ss_hook_install_plan(&txn, &b, &plan, 0x08901234U, 0x08905678U, (void *)dummy_our_handler),
              SS_HOOK_ERR_ALREADY_ACTIVE, "double install refused");

    ASSERT_EQ(ss_hook_uninstall(&txn, &b), SS_HOOK_OK, "uninstall succeeds");
    ASSERT_U32(m.impose[2], 0xAFB00010U, "impose word 0 restored");
    ASSERT_U32(m.impose[3], 0x00808021U, "impose word 1 restored");
    ASSERT_U32(m.power[1], 0x27BDFFD0U, "power word 0 restored");
    ASSERT_U32(m.power[2], 0xAFBF0024U, "power word 1 restored");
    ASSERT_EQ(m.current_handler == (void *)dummy_prev_handler, 1, "previous handler restored");
    ASSERT_EQ(ss_hook_uninstall(&txn, &b), SS_HOOK_OK, "repeated uninstall idempotent");

    /* 6. Uninstall never overwrites foreign patch or foreign handler. */
    init_fixture(&m, &b, &plan);
    ss_hook_txn_init(&txn);
    ASSERT_EQ(ss_hook_install_plan(&txn, &b, &plan, 0x08901234U, 0x08905678U, (void *)dummy_our_handler),
              SS_HOOK_OK, "install before foreign conflict");
    m.power[1] = 0xCAFEBABEU;
    m.current_handler = (void *)dummy_foreign_handler;
    ASSERT_EQ(ss_hook_uninstall(&txn, &b), SS_HOOK_ERR_ROLLBACK_CONFLICT, "foreign patch/handler conflict reported");
    ASSERT_U32(m.power[1], 0xCAFEBABEU, "foreign patch preserved");
    ASSERT_EQ(m.current_handler == (void *)dummy_foreign_handler, 1, "foreign handler preserved");
    ASSERT_U32(m.impose[2], 0xAFB00010U, "still-owned impose patch restored");

    printf("test_hooks: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

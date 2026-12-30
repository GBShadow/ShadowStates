#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "state_write.h"
#include "state_publish.h"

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

typedef struct FakeSlotFs {
    int tmp_exists;
    int can_exists;
    int bak_exists;
    int tmp_valid;
    int can_valid;
    int bak_valid;
    int fail_write_at;
    int write_return_mode; /* 0=ok, 1=short, 2=zero, 3=enospc, 4=neg */
    int fail_sync;
    int fail_close;
    int fail_rename_to_bak;
    int fail_rename_to_can;
    int fail_remove_bak;
    int yield_count;
    int write_calls;
    uint64_t clock_ms;
    uint64_t clock_step_ms;
    int cancel_after_writes;
    size_t max_chunk_seen;
} FakeSlotFs;

static int slot_id(const char *path)
{
    if (strstr(path, ".tmp") != NULL) return 1;
    if (strstr(path, ".bak") != NULL) return 2;
    return 0;
}

static int fw_open(void *ctx, const char *path) { (void)path; ((FakeSlotFs *)ctx)->tmp_exists = 1; return 7; }
static int fw_write(void *ctx, int fd, const uint8_t *buf, size_t len)
{
    FakeSlotFs *f = (FakeSlotFs *)ctx;
    (void)fd; (void)buf;
    f->write_calls++;
    if (len > f->max_chunk_seen) f->max_chunk_seen = len;
    f->clock_ms += f->clock_step_ms;
    if (f->fail_write_at > 0 && f->write_calls == f->fail_write_at) {
        if (f->write_return_mode == 1) return (int)(len > 1 ? len - 1 : 0);
        if (f->write_return_mode == 2) return 0;
        if (f->write_return_mode == 3) return -28;
        return -1;
    }
    return (int)len;
}
static int fw_sync(void *ctx, int fd) { (void)fd; return ((FakeSlotFs *)ctx)->fail_sync ? -1 : 0; }
static int fw_close(void *ctx, int fd) { (void)fd; return ((FakeSlotFs *)ctx)->fail_close ? -1 : 0; }
static int fw_remove(void *ctx, const char *path)
{
    FakeSlotFs *f = (FakeSlotFs *)ctx;
    int id = slot_id(path);
    if (id == 1) f->tmp_exists = 0;
    else if (id == 2) { if (f->fail_remove_bak) return -1; f->bak_exists = 0; }
    else f->can_exists = 0;
    return 0;
}
static uint64_t fw_now(void *ctx) { return ((FakeSlotFs *)ctx)->clock_ms; }
static void fw_yield(void *ctx) { ((FakeSlotFs *)ctx)->yield_count++; }
static int fw_cancel(void *ctx)
{
    FakeSlotFs *f = (FakeSlotFs *)ctx;
    return (f->cancel_after_writes > 0 && f->write_calls >= f->cancel_after_writes);
}
static int fp_exists(void *ctx, const char *path)
{
    FakeSlotFs *f = (FakeSlotFs *)ctx;
    int id = slot_id(path);
    if (id == 1) return f->tmp_exists;
    if (id == 2) return f->bak_exists;
    return f->can_exists;
}
static int fp_verify(void *ctx, const char *path)
{
    FakeSlotFs *f = (FakeSlotFs *)ctx;
    int id = slot_id(path);
    if (id == 1) return f->tmp_valid;
    if (id == 2) return f->bak_valid;
    return f->can_valid;
}
static int fp_rename(void *ctx, const char *src, const char *dst)
{
    FakeSlotFs *f = (FakeSlotFs *)ctx;
    int s = slot_id(src);
    int d = slot_id(dst);
    if (s == 0 && d == 2) {
        if (f->fail_rename_to_bak) return -1;
        f->bak_exists = f->can_exists; f->bak_valid = f->can_valid; f->can_exists = 0;
        return 0;
    }
    if (s == 1 && d == 0) {
        if (f->fail_rename_to_can) return -1;
        f->can_exists = f->tmp_exists; f->can_valid = f->tmp_valid; f->tmp_exists = 0;
        return 0;
    }
    if (s == 2 && d == 0) {
        f->can_exists = f->bak_exists; f->can_valid = f->bak_valid; f->bak_exists = 0;
        return 0;
    }
    return -1;
}

static SsPublishOps make_ops(FakeSlotFs *f)
{
    SsPublishOps ops;
    memset(&ops, 0, sizeof(ops));
    ops.ctx = f;
    ops.write.ctx = f;
    ops.write.open_temp = fw_open;
    ops.write.write_chunk = fw_write;
    ops.write.sync_file = fw_sync;
    ops.write.close_file = fw_close;
    ops.write.remove_file = fw_remove;
    ops.write.now_ms = fw_now;
    ops.write.yield_cpu = fw_yield;
    ops.write.is_cancelled = fw_cancel;
    ops.exists = fp_exists;
    ops.rename_file = fp_rename;
    ops.remove_file = fw_remove;
    ops.verify_file = fp_verify;
    return ops;
}

int main(void)
{
    static uint8_t big_buf[SS_WRITE_CHUNK_BYTES + 123];
    FakeSlotFs f;
    SsPublishOps ops;
    size_t written = 0;

    memset(big_buf, 0x55, sizeof(big_buf));

    /* 1. Chunk limit <= 64 KiB and yield between chunks (T10). */
    memset(&f, 0, sizeof(f));
    ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, sizeof(big_buf), &written), SS_WRITE_OK, "chunked write ok");
    ASSERT_EQ(f.max_chunk_seen, SS_WRITE_CHUNK_BYTES, "chunk capped at 64 KiB");
    ASSERT_EQ(f.yield_count, 1, "yield called between chunks");
    ASSERT_EQ(written, sizeof(big_buf), "exact byte count written");

    /* 2. Short, zero, ENOSPC, sync, close failures remove temp file. */
    memset(&f, 0, sizeof(f)); f.fail_write_at = 1; f.write_return_mode = 1; ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, 1024, &written), SS_WRITE_ERR_IO, "short write fails");
    ASSERT_EQ(f.tmp_exists, 0, "tmp removed on short write");

    memset(&f, 0, sizeof(f)); f.fail_write_at = 1; f.write_return_mode = 2; ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, 1024, &written), SS_WRITE_ERR_IO, "zero write fails");

    memset(&f, 0, sizeof(f)); f.fail_write_at = 1; f.write_return_mode = 3; ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, 1024, &written), SS_WRITE_ERR_NO_SPACE, "ENOSPC mapped");

    memset(&f, 0, sizeof(f)); f.fail_sync = 1; ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, 1024, &written), SS_WRITE_ERR_IO, "sync error fails");

    memset(&f, 0, sizeof(f)); f.fail_close = 1; ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, 1024, &written), SS_WRITE_ERR_IO, "close error fails");

    /* 3. Timeout after 120s budget and cancellation at safe boundary. */
    memset(&f, 0, sizeof(f)); f.clock_step_ms = SS_WRITE_BUDGET_MS; ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, sizeof(big_buf), &written), SS_WRITE_ERR_TIMEOUT, "120s budget timeout");
    ASSERT_EQ(f.tmp_exists, 0, "tmp removed on timeout");

    memset(&f, 0, sizeof(f)); f.cancel_after_writes = 1; ops = make_ops(&f);
    ASSERT_EQ(ss_write_temp_file(&ops.write, "slot.tmp", big_buf, sizeof(big_buf), &written), SS_WRITE_ERR_CANCELLED, "cancel stops at chunk boundary");

    /* 4. Publish overwrite preserves previous canonical on rename failure (T11). */
    memset(&f, 0, sizeof(f));
    f.can_exists = 1; f.can_valid = 1; f.tmp_valid = 1; f.fail_rename_to_can = 1;
    ops = make_ops(&f);
    ASSERT_EQ(ss_publish_slot(&ops, "slot.bin", "slot.tmp", "slot.bak", big_buf, 1024), SS_PUB_ERR_IO, "promote failure reported");
    ASSERT_EQ(f.can_exists, 1, "previous canonical restored");
    ASSERT_EQ(f.can_valid, 1, "previous canonical still valid");
    ASSERT_EQ(f.tmp_exists, 0, "tmp cleaned up");

    /* 5. Publish succeeds and handles cleanup-pending without losing committed slot. */
    memset(&f, 0, sizeof(f));
    f.can_exists = 1; f.can_valid = 1; f.tmp_valid = 1; f.fail_remove_bak = 1;
    ops = make_ops(&f);
    ASSERT_EQ(ss_publish_slot(&ops, "slot.bin", "slot.tmp", "slot.bak", big_buf, 1024), SS_PUB_ERR_CLEANUP_PENDING, "cleanup pending reported");
    ASSERT_EQ(f.can_exists, 1, "new canonical committed");
    ASSERT_EQ(f.can_valid, 1, "new canonical valid");

    /* 6. Recovery discards orphan tmp and restores valid backup when canonical missing. */
    memset(&f, 0, sizeof(f));
    f.tmp_exists = 1; f.can_exists = 0; f.bak_exists = 1; f.bak_valid = 1;
    ops = make_ops(&f);
    ASSERT_EQ(ss_publish_recover_slot(&ops, "slot.bin", "slot.tmp", "slot.bak"), SS_PUB_OK, "recovery succeeds");
    ASSERT_EQ(f.tmp_exists, 0, "orphan tmp discarded");
    ASSERT_EQ(f.can_exists, 1, "backup promoted to canonical");
    ASSERT_EQ(f.can_valid, 1, "restored canonical valid");

    printf("test_storage_io: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

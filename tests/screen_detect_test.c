#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "screen_detect.h"

static void wr_u32(unsigned char *b, size_t off, uint32_t v) { memcpy(b + off, &v, 4); }
static void wr_u64(unsigned char *b, size_t off, uint64_t v) { memcpy(b + off, &v, 8); }

int main(void) {
    const uint64_t cls_atm_ctrl = BC_MOD_DEFAULT_BASE + CLS_OFF_ATM_CTRL;
    const uint64_t cls_atm_step = BC_MOD_DEFAULT_BASE + CLS_OFF_ATM_STEP;
    const uint64_t cls_bm_ctrl  = BC_MOD_DEFAULT_BASE + CLS_OFF_BM_CTRL;
    const uint64_t cls_bm_step  = BC_MOD_DEFAULT_BASE + CLS_OFF_BM_STEP;

    /* Exact live ATM snapshot captured on PS5 (Withdraw $436, bank max $92,713) */
    unsigned char atm_ctrl[ATM_CTRL_READ_LEN];
    unsigned char atm_step[ATM_STEP_READ_LEN];
    memset(atm_ctrl, 0, sizeof atm_ctrl);
    memset(atm_step, 0, sizeof atm_step);

    const uint64_t atm_ctrl_addr = 0x00F0003A8770ULL;
    const uint64_t atm_step_addr = 0x00F0003A7CF0ULL;

    wr_u64(atm_ctrl, 0x00, cls_atm_ctrl);
    wr_u64(atm_ctrl, 0x48, atm_step_addr);
    wr_u32(atm_ctrl, 0x50, 1000u);
    wr_u32(atm_ctrl, 0x58, 92713u);
    wr_u32(atm_ctrl, 0x64, 1u);
    wr_u32(atm_ctrl, 0x68, 436u);
    wr_u32(atm_ctrl, 0x70, 92713u);
    wr_u32(atm_ctrl, 0x80, 0x0101u);

    wr_u64(atm_step, 0x00, cls_atm_step);
    wr_u32(atm_step, 0x20, 0x00010101u);
    wr_u32(atm_step, 0x30, 436u);
    wr_u32(atm_step, 0x34, 100000u);

    struct cash_screen scr;
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 1);
    assert(scr.kind == SCREEN_ATM && scr.atm_mode == 1);
    assert(scr.amount == 436);
    assert(scr.min_val == 10 && scr.max_val == 92713 && scr.base_unit == 1 && scr.accel_addr == 0);
    assert(scr.amt_addr1 == atm_ctrl_addr + 0x68ULL);
    assert(scr.amt_addr2 == atm_step_addr + 0x30ULL);

    /* Skew tolerance on ATM Withdraw */
    wr_u32(atm_step, 0x30, 435u);
    assert(cash_parse_atm_ex(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                             cls_atm_ctrl, cls_atm_step, 0, &scr) == 0);
    assert(cash_parse_atm_ex(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                             cls_atm_ctrl, cls_atm_step, 1, &scr) == 1);

    /* Exact live ATM Deposit snapshot at max (mode=2, amount=1000, step+0x38=1000, step+0x20=0x00000101) */
    wr_u32(atm_ctrl, 0x64, 2u);
    wr_u32(atm_ctrl, 0x68, 1000u);
    wr_u32(atm_ctrl, 0x70, 1000u);
    wr_u32(atm_step, 0x20, 0x00000101u);
    wr_u32(atm_step, 0x30, 0u);
    wr_u32(atm_step, 0x38, 1000u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 1);
    assert(scr.kind == SCREEN_ATM && scr.atm_mode == 2);
    assert(scr.amount == 1000 && scr.can_dec == 1 && scr.can_inc == 0);
    assert(scr.min_val == 10 && scr.max_val == 1000 && scr.base_unit == 1 && scr.accel_addr == 0);
    assert(scr.amt_addr1 == atm_ctrl_addr + 0x68ULL);
    assert(scr.amt_addr2 == atm_step_addr + 0x38ULL);

    /* ATM small balance below $10 allows $0 minimum */
    wr_u32(atm_ctrl, 0x64, 1u);
    wr_u32(atm_ctrl, 0x68, 5u);
    wr_u32(atm_ctrl, 0x70, 7u);
    wr_u32(atm_step, 0x20, 0x00010101u);
    wr_u32(atm_step, 0x30, 5u);
    wr_u32(atm_step, 0x38, 0u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 1);
    assert(scr.min_val == 0 && scr.max_val == 7);

    /* ATM Withdraw at minimum (mode=1, amount=10, step+0x30=10, step+0x20=0x00010001) */
    wr_u32(atm_ctrl, 0x64, 1u);
    wr_u32(atm_ctrl, 0x68, 10u);
    wr_u32(atm_ctrl, 0x70, 92713u);
    wr_u32(atm_step, 0x20, 0x00010001u);
    wr_u32(atm_step, 0x30, 10u);
    wr_u32(atm_step, 0x38, 0u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 1);
    assert(scr.kind == SCREEN_ATM && scr.atm_mode == 1);
    assert(scr.amount == 10 && scr.can_dec == 0 && scr.can_inc == 1);
    assert(scr.min_val == 10 && scr.max_val == 92713);

    /* Stale can_inc=0 or can_dec=0 during pre-write transition must NOT corrupt min/max bounds */
    wr_u32(atm_ctrl, 0x64, 2u);
    wr_u32(atm_ctrl, 0x68, 11u);
    wr_u32(atm_ctrl, 0x70, 1000u);
    wr_u32(atm_step, 0x20, 0x00000101u);
    wr_u32(atm_step, 0x30, 0u);
    wr_u32(atm_step, 0x38, 11u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 1);
    assert(scr.min_val == 10 && scr.max_val == 1000);

    wr_u32(atm_ctrl, 0x68, 999u);
    wr_u32(atm_step, 0x20, 0x00010001u);
    wr_u32(atm_step, 0x38, 999u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 1);
    assert(scr.min_val == 10 && scr.max_val == 1000);

    /* Inactive step+0x20 flags reject match */
    wr_u32(atm_step, 0x20, 0x00000001u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 0);
    wr_u32(atm_step, 0x20, 0x00000000u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 0);
    wr_u32(atm_step, 0x20, 0x00010101u);

    /* Inactive ATM flag rejects match */
    wr_u32(atm_ctrl, 0x80, 0x0000u);
    assert(cash_parse_atm(atm_ctrl_addr, atm_ctrl, atm_step_addr, atm_step,
                          cls_atm_ctrl, cls_atm_step, &scr) == 0);

    /* Exact live BuckMe snapshot ($3,000 transfer, Checking=92,713, Savings=33,600, Room=66,400) */
    unsigned char bm_ctrl[BM_CTRL_READ_LEN];
    unsigned char bm_step[BM_STEP_READ_LEN];
    memset(bm_ctrl, 0, sizeof bm_ctrl);
    memset(bm_step, 0, sizeof bm_step);

    const uint64_t bm_ctrl_addr = 0x00F000614130ULL;
    const uint64_t bm_step_addr = 0x00F00062CA60ULL;

    wr_u64(bm_ctrl, 0x000, cls_bm_ctrl);
    wr_u32(bm_ctrl, 0x0E0, 1u);
    wr_u32(bm_ctrl, 0x11C, 92713u);
    wr_u32(bm_ctrl, 0x120, 33600u);
    wr_u32(bm_ctrl, 0x1CC, 3000u);
    wr_u32(bm_ctrl, 0x1E8, 1u);
    wr_u32(bm_ctrl, 0x1FC, 0x100u);
    wr_u32(bm_ctrl, 0x208, 100000u);
    wr_u32(bm_ctrl, 0x20C, 66400u);

    wr_u64(bm_step, 0x000, cls_bm_step);
    wr_u32(bm_step, 0x008, 3000u);
    wr_u32(bm_step, 0x01C, 0x0101u);

    assert(cash_parse_buckme(bm_ctrl_addr, bm_ctrl, bm_step_addr, bm_step,
                             cls_bm_ctrl, cls_bm_step, &scr) == 1);
    assert(scr.kind == SCREEN_BUCKME);
    assert(scr.amount == 3000);
    assert(scr.min_val == 100 && scr.max_val == 66400 && scr.base_unit == 100);
    assert(scr.amt_addr1 == bm_ctrl_addr + 0x1CCULL);
    assert(scr.amt_addr2 == bm_step_addr + 0x008ULL);
    assert(scr.accel_addr == bm_ctrl_addr + 0x1C8ULL);

    /* 1-step skew tolerance on BuckMe ($100) */
    wr_u32(bm_step, 0x008, 2900u);
    assert(cash_parse_buckme_ex(bm_ctrl_addr, bm_ctrl, bm_step_addr, bm_step,
                                cls_bm_ctrl, cls_bm_step, 0, &scr) == 0);
    assert(cash_parse_buckme_ex(bm_ctrl_addr, bm_ctrl, bm_step_addr, bm_step,
                                cls_bm_ctrl, cls_bm_step, 1, &scr) == 1);
    wr_u32(bm_step, 0x008, 3000u);

    /* Exiting BuckMe transfer picker with Circle zeroes +0xE0, +0x1E8, +0x1FC */
    wr_u32(bm_ctrl, 0x0E0, 0u);
    wr_u32(bm_ctrl, 0x1E8, 0u);
    wr_u32(bm_ctrl, 0x1FC, 0u);
    assert(cash_parse_buckme(bm_ctrl_addr, bm_ctrl, bm_step_addr, bm_step,
                             cls_bm_ctrl, cls_bm_step, &scr) == 0);

    /* Bytecode fallback signature scan */
    unsigned char blob[0x100];
    memset(blob, 0, sizeof blob);
    wr_u64(blob, 0x40u + 0x10u, HASH1_BM_STEP);
    wr_u64(blob, 0x40u + 0x18u, HASH2_BM_STEP);
    assert(cash_find_class_in_blob(blob, sizeof blob, 0x080500000000ULL,
                                   HASH1_BM_STEP, HASH2_BM_STEP) == 0x080500000040ULL);

    /* Exact live Jason's Stash snapshots (mid 299 -> L1 min 1 -> R1 max 386 -> Circle close) */
    unsigned char stash_tail[STASH_TAIL_LEN];
    memset(stash_tail, 0, sizeof stash_tail);
    const uint64_t cls_stash  = 0x0800EEA9F0E8ULL;
    const uint64_t stash_addr = 0x00F0006A1318ULL;

    wr_u32(stash_tail, 0x08u, 6u);          /* +0x838 open (deposit) */
    wr_u32(stash_tail, 0x20u, 0x00010001u); /* +0x850 active */
    wr_u32(stash_tail, 0x78u, 1u);          /* +0x8a8 active */
    wr_u32(stash_tail, 0x60u, 2u);          /* +0x890 mid */
    wr_u32(stash_tail, 0x64u, 299u);        /* +0x894 amt */
    assert(cash_parse_stash(stash_addr, cls_stash, stash_tail, cls_stash, &scr) == 1);
    assert(scr.kind == SCREEN_STASH && scr.atm_mode == 2 && scr.amount == 299);
    assert(scr.can_dec == 1 && scr.can_inc == 1);
    assert(scr.min_val == 1 && scr.amt_addr1 == stash_addr + 0x894ULL && scr.amt_addr2 == 0);

    wr_u32(stash_tail, 0x60u, 0u);
    wr_u32(stash_tail, 0x64u, 1u);
    assert(cash_parse_stash(stash_addr, cls_stash, stash_tail, cls_stash, &scr) == 1);
    assert(scr.can_dec == 0 && scr.can_inc == 1 && scr.min_val == 1);

    wr_u32(stash_tail, 0x60u, 1u);
    wr_u32(stash_tail, 0x64u, 386u);
    assert(cash_parse_stash(stash_addr, cls_stash, stash_tail, cls_stash, &scr) == 1);
    assert(scr.can_dec == 1 && scr.can_inc == 0 && scr.amount == 386);

    /* Exact live Jason's Stash Withdraw snapshot (+0x838 = 5, amt = 134) */
    const uint64_t stash_w_addr = 0x00F0006A2DE8ULL;
    wr_u32(stash_tail, 0x08u, 5u);
    wr_u32(stash_tail, 0x20u, 0x00010001u);
    wr_u32(stash_tail, 0x78u, 1u);
    wr_u32(stash_tail, 0x60u, 2u);
    wr_u32(stash_tail, 0x64u, 134u);
    assert(cash_parse_stash(stash_w_addr, cls_stash, stash_tail, cls_stash, &scr) == 1);
    assert(scr.kind == SCREEN_STASH && scr.atm_mode == 1 && scr.amount == 134);
    assert(scr.can_dec == 1 && scr.can_inc == 1 && scr.min_val == 1);
    assert(scr.amt_addr1 == stash_w_addr + 0x894ULL && scr.amt_addr2 == 0);

    wr_u32(stash_tail, 0x08u, 3u);
    wr_u32(stash_tail, 0x78u, 0u);
    assert(cash_parse_stash(stash_addr, cls_stash, stash_tail, cls_stash, &scr) == 0);
    wr_u32(stash_tail, 0x08u, 0u);
    assert(cash_parse_stash(stash_addr, cls_stash, stash_tail, cls_stash, &scr) == 0);

    printf("screen_detect ok\n");
    return 0;
}

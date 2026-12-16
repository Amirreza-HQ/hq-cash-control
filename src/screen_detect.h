#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define VM_HEAP_PTR_RVA       0xE7C5210ULL
#define VM_HEAP_SIZE_RVA      0xE7C5248ULL
#define VM_HEAP_DEFAULT_SIZE  0x0D00000ULL

#define BC_MOD_DEFAULT_BASE   0x080414000000ULL
#define BC_MOD_SIZE           0x460000ULL
#define BC_MOD_VTABLE_RVA     0xA2ACDF0ULL   /* 0x0A6ACDF0 - 0x400000 */
#define BC_MOD_META_OFF       0x45B270ULL

#define CLS_OFF_ATM_CTRL      0x334EF8ULL
#define CLS_OFF_ATM_STEP      0x316968ULL
#define CLS_OFF_BM_CTRL       0x35AB00ULL
#define CLS_OFF_BM_STEP       0x3604C8ULL

#define HASH1_ATM_CTRL        0x5595AE7A62A51C7BULL
#define HASH2_ATM_CTRL        0x000008595B70DEA0ULL

#define HASH1_ATM_STEP        0x32841824BD58CAB9ULL
#define HASH2_ATM_STEP        0x000004C77C66D4A4ULL

#define HASH1_BM_CTRL         0x8773A166A2C2B15DULL
#define HASH2_BM_CTRL         0x00000CCA5B5F74D8ULL

#define HASH1_BM_STEP         0x8E8AB88E6AF73A5DULL
#define HASH2_BM_STEP         0x00000D73244E43D5ULL

#define ATM_CTRL_READ_LEN     0x90u
#define ATM_STEP_READ_LEN     0x50u
#define BM_CTRL_READ_LEN      0x240u
#define BM_STEP_READ_LEN      0x40u
#define WORLD_MOD_SIZE        0x1050000ULL
#define WORLD_MOD_META_OFF    0x103E610ULL
#define CLS_OFF_STASH         0xA9F0E8ULL
#define HASH1_STASH           0x367BE565DA30BBEFULL
#define HASH2_STASH           0x000018138DA0BFC8ULL
#define STASH_TAIL_OFF        0x830u
#define STASH_TAIL_LEN        0x90u
#define CASH_MAX_VALID_AMT    100000000

enum cash_screen_kind {
    SCREEN_NONE   = 0,
    SCREEN_ATM    = 1,
    SCREEN_BUCKME = 2,
    SCREEN_STASH  = 3
};

struct cash_screen {
    enum cash_screen_kind kind;
    int      atm_mode;      /* 1 = Withdraw, 2 = Deposit */
    int      can_dec;       /* non-zero if decrement arrow is active */
    int      can_inc;       /* non-zero if increment arrow is active */
    uint64_t ctrl_addr;
    uint64_t step_addr;
    uint64_t amt_addr1;
    uint64_t amt_addr2;
    uint64_t accel_addr;
    int32_t  amount;
    int32_t  min_val;
    int32_t  max_val;
    int32_t  base_unit;
};

static inline uint32_t cash_rd_u32(const unsigned char *b, size_t off) {
    uint32_t v = 0;
    memcpy(&v, b + off, sizeof v);
    return v;
}

static inline int32_t cash_rd_i32(const unsigned char *b, size_t off) {
    int32_t v = 0;
    memcpy(&v, b + off, sizeof v);
    return v;
}

static inline uint64_t cash_rd_u64(const unsigned char *b, size_t off) {
    uint64_t v = 0;
    memcpy(&v, b + off, sizeof v);
    return v;
}

/* Scans an 8-byte aligned bytecode module blob for a class whose 16-byte hash sits at `off + 0x10`. */
static inline uint64_t cash_find_class_in_blob(const unsigned char *blob, size_t blob_len,
                                               uint64_t blob_base, uint64_t hash1, uint64_t hash2) {
    if (!blob || blob_len < 0x20u) return 0;
    for (size_t off = 0; off + 0x20u <= blob_len; off += 8) {
        if (cash_rd_u64(blob, off + 0x10u) == hash1 &&
            cash_rd_u64(blob, off + 0x18u) == hash2) {
            return blob_base + (uint64_t)off;
        }
    }
    return 0;
}

static inline int cash_parse_atm_ex(uint64_t ctrl_addr, const unsigned char *ctrl_buf,
                                    uint64_t step_addr, const unsigned char *step_buf,
                                    uint64_t cls_atm_ctrl, uint64_t cls_atm_step,
                                    int allow_skew, struct cash_screen *out) {
    if (!ctrl_addr || !ctrl_buf || !step_addr || !step_buf || !cls_atm_ctrl || !cls_atm_step || !out)
        return 0;

    if (cash_rd_u64(ctrl_buf, 0x00) != cls_atm_ctrl) return 0;
    if (cash_rd_u64(step_buf, 0x00) != cls_atm_step) return 0;
    if (cash_rd_u64(ctrl_buf, 0x48) != step_addr)    return 0;
    if ((cash_rd_u32(ctrl_buf, 0x80) & 0x0101u) != 0x0101u) return 0;

    uint32_t s20 = cash_rd_u32(step_buf, 0x20);
    if ((s20 & 0x01u) != 0x01u) return 0;
    if ((s20 & 0x00010100u) == 0u) return 0;
    int can_dec = (s20 & 0x00000100u) != 0u;
    int can_inc = (s20 & 0x00010000u) != 0u;

    uint32_t mode = cash_rd_u32(ctrl_buf, 0x64);
    int32_t amt1  = cash_rd_i32(ctrl_buf, 0x68);
    int32_t s30   = cash_rd_i32(step_buf, 0x30);
    int32_t s38   = cash_rd_i32(step_buf, 0x38);
    if (amt1 < 0 || amt1 > CASH_MAX_VALID_AMT) return 0;

    size_t step_off = 0x30u;
    if (mode == 2u) {
        step_off = 0x38u;
    } else if (mode == 1u) {
        step_off = 0x30u;
    } else if (s38 == amt1 && s30 != amt1) {
        step_off = 0x38u;
    }

    int32_t amt2 = (step_off == 0x38u) ? s38 : s30;
    int32_t diff = amt1 > amt2 ? (amt1 - amt2) : (amt2 - amt1);
    if (diff > (allow_skew ? 1 : 0)) return 0;

    int32_t max_v = cash_rd_i32(ctrl_buf, 0x70);
    if (max_v < amt1 || max_v > CASH_MAX_VALID_AMT)
        max_v = amt1 > 0 ? amt1 : CASH_MAX_VALID_AMT;

    memset(out, 0, sizeof *out);
    out->kind      = SCREEN_ATM;
    out->atm_mode  = (int)mode;
    out->can_dec   = can_dec;
    out->can_inc   = can_inc;
    out->ctrl_addr = ctrl_addr;
    out->step_addr = step_addr;
    out->amt_addr1 = ctrl_addr + 0x68ULL;
    out->amt_addr2 = step_addr + (uint64_t)step_off;
    out->amount    = amt1;
    int32_t min_v  = (max_v >= 10) ? 10 : 0;
    if (amt1 < min_v) min_v = amt1;
    out->min_val   = min_v;
    out->max_val   = max_v;
    out->base_unit = 1;
    out->accel_addr = 0;
    return 1;
}

static inline int cash_parse_atm(uint64_t ctrl_addr, const unsigned char *ctrl_buf,
                                 uint64_t step_addr, const unsigned char *step_buf,
                                 uint64_t cls_atm_ctrl, uint64_t cls_atm_step,
                                 struct cash_screen *out) {
    return cash_parse_atm_ex(ctrl_addr, ctrl_buf, step_addr, step_buf,
                             cls_atm_ctrl, cls_atm_step, 0, out);
}

static inline int cash_parse_buckme_ex(uint64_t ctrl_addr, const unsigned char *ctrl_buf,
                                       uint64_t step_addr, const unsigned char *step_buf,
                                       uint64_t cls_bm_ctrl, uint64_t cls_bm_step,
                                       int allow_skew, struct cash_screen *out) {
    if (!ctrl_addr || !ctrl_buf || !step_addr || !step_buf || !cls_bm_ctrl || !cls_bm_step || !out)
        return 0;

    if (cash_rd_u64(ctrl_buf, 0x000) != cls_bm_ctrl) return 0;
    if (cash_rd_u64(step_buf, 0x000) != cls_bm_step) return 0;

    /* Active transfer-amount picker guard verified live after backing out with Circle. */
    if (cash_rd_u32(ctrl_buf, 0x0E0) != 1u)     return 0;
    if (cash_rd_u32(ctrl_buf, 0x1E8) != 1u)     return 0;
    if (cash_rd_u32(ctrl_buf, 0x1FC) != 0x100u) return 0;
    if (cash_rd_u32(ctrl_buf, 0x0DC) != 0u)     return 0;

    int32_t amt1 = cash_rd_i32(ctrl_buf, 0x1CC);
    int32_t amt2 = cash_rd_i32(step_buf, 0x008);
    if (amt1 < 0 || amt1 > CASH_MAX_VALID_AMT) return 0;
    int32_t diff = amt1 > amt2 ? (amt1 - amt2) : (amt2 - amt1);
    if (diff > (allow_skew ? 100 : 0)) return 0;

    int32_t checking  = cash_rd_i32(ctrl_buf, 0x11C);
    int32_t savings   = cash_rd_i32(ctrl_buf, 0x120);
    int32_t dest_room = cash_rd_i32(ctrl_buf, 0x20C);

    int32_t src_hi = checking > savings ? checking : savings;
    int32_t cap    = (dest_room > 0 && dest_room <= CASH_MAX_VALID_AMT) ? dest_room : CASH_MAX_VALID_AMT;
    int32_t upper  = (src_hi > 0 && src_hi < cap) ? src_hi : cap;
    int32_t max_v  = (upper / 100) * 100;

    if (max_v < amt1) {
        int32_t base = amt1 > 100 ? amt1 : 100;
        max_v = ((base + 99) / 100) * 100;
    }
    if (max_v < 100) max_v = 100;

    memset(out, 0, sizeof *out);
    out->kind      = SCREEN_BUCKME;
    out->atm_mode  = 0;
    out->can_dec   = 1;
    out->can_inc   = 1;
    out->ctrl_addr = ctrl_addr;
    out->step_addr = step_addr;
    out->amt_addr1 = ctrl_addr + 0x1CCULL;
    out->amt_addr2 = step_addr + 0x008ULL;
    out->accel_addr = ctrl_addr + 0x1C8ULL;
    out->amount    = amt1;
    out->min_val   = 100;
    out->max_val   = max_v;
    out->base_unit = 100;
    return 1;
}

static inline int cash_parse_buckme(uint64_t ctrl_addr, const unsigned char *ctrl_buf,
                                    uint64_t step_addr, const unsigned char *step_buf,
                                    uint64_t cls_bm_ctrl, uint64_t cls_bm_step,
                                    struct cash_screen *out) {
    return cash_parse_buckme_ex(ctrl_addr, ctrl_buf, step_addr, step_buf,
                                cls_bm_ctrl, cls_bm_step, 0, out);
}

static inline int cash_parse_stash(uint64_t stash_addr, uint64_t cls_word,
                                   const unsigned char *tail_buf, uint64_t cls_stash,
                                   struct cash_screen *out) {
    if (!stash_addr || !tail_buf || !cls_stash || !out)
        return 0;

    if (cls_word != cls_stash)                     return 0;
    uint32_t s838 = cash_rd_u32(tail_buf, 0x08u);
    if (s838 != 5u && s838 != 6u)                  return 0; /* +0x838: 5=withdraw, 6=deposit (3/0 on close) */
    if (cash_rd_u32(tail_buf, 0x20u) != 0x00010001u) return 0; /* +0x850 active instance guard */
    if (cash_rd_u32(tail_buf, 0x78u) != 1u)        return 0; /* +0x8A8 == 1 while picker active */

    uint32_t bstate = cash_rd_u32(tail_buf, 0x60u); /* +0x890: 0=min, 1=max, 2=mid */
    int32_t  amt    = cash_rd_i32(tail_buf, 0x64u); /* +0x894: current picker amount */
    if (bstate > 2u || amt < 0 || amt > CASH_MAX_VALID_AMT)
        return 0;

    memset(out, 0, sizeof *out);
    out->kind       = SCREEN_STASH;
    out->atm_mode   = (s838 == 5u) ? 1 : 2;
    out->can_dec    = (bstate != 0u);
    out->can_inc    = (bstate != 1u);
    out->ctrl_addr  = stash_addr;
    out->step_addr  = 0;
    out->amt_addr1  = stash_addr + 0x894ULL;
    out->amt_addr2  = 0;
    out->accel_addr = 0;
    out->amount     = amt;
    out->min_val    = (amt < 1) ? amt : 1;
    out->max_val    = CASH_MAX_VALID_AMT;
    out->base_unit  = 1;
    return 1;
}

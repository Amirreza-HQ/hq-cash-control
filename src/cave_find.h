#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define CASH_CA_LO         0x8F69300ULL
#define CASH_CA_HI         0x8F6C000ULL
#define CASH_CA_SPAN       ((size_t)(CASH_CA_HI - CASH_CA_LO))  /* 0x2D00 = 11520 bytes */
#define CASH_CA_PREF_RVA   0x8F69C00ULL

#define MVFG_FMB_RVA       0xE7C5800ULL
#define MVFG_FMB_MAGIC     0x4742444D46365347ULL   /* "GS6FMDBG" */
#define MVFG_AS_RVA        0xE7C7000ULL
#define MVFG_AS_MAGIC      0x6132334D46355350ULL   /* "PS5FM32a" */
#define MVFG_AS_RUN_OFF    0x38u
#define MVFG_AS_CALLED_OFF 0x120u

#define CASH_OWN_RANGE_LO  0xE800000ULL
#define CASH_OWN_RANGE_HI  0x10000000ULL

/* Returns 1 when `got` holds a resolved scePadReadState target (system .sprx, fgng core,
   a .text cave, or a sibling own-block). Rejects 0 and unresolved PLT stubs like 0x9367396. */
static inline int cash_is_pad_got_resolved(uint64_t got) {
    if (got == 0) return 0;
    if (got >= 0x100000000ULL) return 1;
    if (got >= 0x400000ULL + CASH_CA_LO && got < 0x400000ULL + CASH_CA_HI) return 1;
    if (got >= 0x400000ULL + CASH_OWN_RANGE_LO && got < 0x400000ULL + CASH_OWN_RANGE_HI) return 1;
    return 0;
}

static inline int cash_is_sysui_cave_addr(uint64_t val, size_t cave_len,
                                          uint64_t game_base, uint64_t own_sysui_addr) {
    const uint64_t cave_lo = game_base + CASH_CA_LO;
    const uint64_t cave_hi = game_base + CASH_CA_HI;
    if (val >= cave_lo && val + (uint64_t)cave_len <= cave_hi)
        return 1;
    if (own_sysui_addr != 0 && val == own_sysui_addr)
        return 1;
    return 0;
}

/* Finds a 16-byte-aligned run of `len` zero bytes inside `area[0..CASH_CA_SPAN)` with at least
   `margin` zero bytes around any non-zero bytes. Tries `pref_rva` first, then chooses the tightest
   fitting gap. Returns 0 if no free slot exists. */
static inline uint64_t cash_find_free_cave(const unsigned char area[CASH_CA_SPAN], size_t len,
                                           uint64_t pref_rva, size_t margin) {
    unsigned char blocked[CASH_CA_SPAN];
    if (!area || !len || len > CASH_CA_SPAN) return 0;
    memset(blocked, 0, sizeof blocked);

    for (size_t i = 0; i < CASH_CA_SPAN; i++) {
        if (!area[i]) continue;
        size_t lo = i > margin ? i - margin : 0;
        size_t hi = i + margin + 1 < CASH_CA_SPAN ? i + margin + 1 : CASH_CA_SPAN;
        for (size_t j = lo; j < hi; j++) blocked[j] = 1;
    }

    if (pref_rva >= CASH_CA_LO && pref_rva + len <= CASH_CA_HI && (pref_rva & 0xFULL) == 0) {
        size_t p = (size_t)(pref_rva - CASH_CA_LO);
        int ok = 1;
        for (size_t k = 0; k < len; k++) {
            if (blocked[p + k]) { ok = 0; break; }
        }
        if (ok) return pref_rva;
    }

    size_t best_a = CASH_CA_SPAN;
    size_t best_fit = CASH_CA_SPAN + 1;
    for (size_t i = 0; i < CASH_CA_SPAN;) {
        if (blocked[i]) { i++; continue; }
        size_t s = i;
        while (i < CASH_CA_SPAN && !blocked[i]) i++;
        size_t a = (s + 15u) & ~(size_t)15u;
        if (i >= a && i - a >= len) {
            size_t gap = i - a;
            if (gap < best_fit) {
                best_fit = gap;
                best_a = a;
            }
        }
    }
    return best_a < CASH_CA_SPAN ? CASH_CA_LO + (uint64_t)best_a : 0;
}

/* Copies `tmpl[0..len)` into `dst` and writes the exact 32-bit RIP-relative displacement
   `(int32_t)((int64_t)ctrl_addr - (int64_t)(cave_addr + rel_off) + rel_addend)` at `dst + rel_off`. */
static inline int cash_patch_cave(unsigned char *dst, const unsigned char *tmpl, size_t len,
                                  size_t rel_off, int64_t rel_addend,
                                  uint64_t cave_addr, uint64_t ctrl_addr) {
    if (!dst || !tmpl || !len || rel_off + 4u > len) return 0;
    memcpy(dst, tmpl, len);
    int64_t disp = (int64_t)ctrl_addr - (int64_t)(cave_addr + rel_off) + rel_addend;
    if (disp < -2147483648LL || disp > 2147483647LL) return 0;
    int32_t d32 = (int32_t)disp;
    memcpy(dst + rel_off, &d32, sizeof d32);
    return 1;
}

/* Returns 1 when `cur[0..len)` matches `tmpl` relocated for `(cave_addr, ctrl_addr)`. */
static inline int cash_cave_matches(const unsigned char *cur, const unsigned char *tmpl, size_t len,
                                    size_t rel_off, int64_t rel_addend,
                                    uint64_t cave_addr, uint64_t ctrl_addr) {
    unsigned char expected[512];
    if (!cur || len > sizeof expected) return 0;
    if (!cash_patch_cave(expected, tmpl, len, rel_off, rel_addend, cave_addr, ctrl_addr)) return 0;
    return memcmp(cur, expected, len) == 0;
}

enum cash_sysui_got_action {
    CASH_SYSUI_NOT_FOUND = 0,
    CASH_SYSUI_INSTALL   = 1,
    CASH_SYSUI_REATTACH  = 2,
    CASH_SYSUI_RESTORE   = 3
};

/* Locates the GOT slot for sceSystemServiceGetStatus without ever overwriting unrelated mods' caves.
   Only `saved_got_rva` (exact previously recorded slot) may return CASH_SYSUI_RESTORE for stale caves;
   full GOT scans strictly require either `orig_fn` or an exact `cave_matches_fn` signature match.
   When `own_sysui_addr != 0`, our own-block sysui cave is recognized alongside legacy .text caves. */
static inline enum cash_sysui_got_action cash_sysui_find_got_ex(
        const uint64_t *got_buf, size_t got_count,
        uint64_t game_base, uint64_t got_scan_rva, uint64_t pad_got_rva,
        uint64_t own_sysui_addr,
        uint64_t orig_fn, uint64_t saved_orig_fn, uint32_t saved_got_rva,
        size_t cave_len, int (*cave_matches_fn)(uint64_t cave_addr, void *ctx), void *ctx,
        uint64_t *out_slot_rva, uint64_t *out_cave_addr) {
    if (!got_buf || !got_count || !orig_fn || !cave_len || cave_len > CASH_CA_SPAN)
        return CASH_SYSUI_NOT_FOUND;

    const uint64_t scan_end = got_scan_rva + (uint64_t)got_count * 8ULL;

    if (saved_got_rva != 0u) {
        uint64_t rva = (uint64_t)saved_got_rva;
        if (rva >= got_scan_rva && rva + 8ULL <= scan_end &&
            ((rva - got_scan_rva) & 7ULL) == 0ULL && rva != pad_got_rva) {
            uint64_t val = got_buf[(rva - got_scan_rva) / 8ULL];
            if (val == orig_fn) {
                if (out_slot_rva) *out_slot_rva = rva;
                return CASH_SYSUI_INSTALL;
            }
            if (cash_is_sysui_cave_addr(val, cave_len, game_base, own_sysui_addr)) {
                if (cave_matches_fn && cave_matches_fn(val, ctx)) {
                    if (out_slot_rva) *out_slot_rva = rva;
                    if (out_cave_addr) *out_cave_addr = val;
                    return CASH_SYSUI_REATTACH;
                }
                if (saved_orig_fn == orig_fn) {
                    if (out_slot_rva) *out_slot_rva = rva;
                    if (out_cave_addr) *out_cave_addr = val;
                    return CASH_SYSUI_RESTORE;
                }
            }
        }
    }

    for (size_t i = 0; i < got_count; i++) {
        uint64_t rva = got_scan_rva + (uint64_t)i * 8ULL;
        if (rva == pad_got_rva) continue;
        if (got_buf[i] == orig_fn) {
            if (out_slot_rva) *out_slot_rva = rva;
            return CASH_SYSUI_INSTALL;
        }
    }

    if (cave_matches_fn) {
        for (size_t i = 0; i < got_count; i++) {
            uint64_t rva = got_scan_rva + (uint64_t)i * 8ULL;
            if (rva == pad_got_rva) continue;
            uint64_t val = got_buf[i];
            if (cash_is_sysui_cave_addr(val, cave_len, game_base, own_sysui_addr) &&
                cave_matches_fn(val, ctx)) {
                if (out_slot_rva) *out_slot_rva = rva;
                if (out_cave_addr) *out_cave_addr = val;
                return CASH_SYSUI_REATTACH;
            }
        }
    }

    return CASH_SYSUI_NOT_FOUND;
}

static inline enum cash_sysui_got_action cash_sysui_find_got(
        const uint64_t *got_buf, size_t got_count,
        uint64_t game_base, uint64_t got_scan_rva, uint64_t pad_got_rva,
        uint64_t orig_fn, uint64_t saved_orig_fn, uint32_t saved_got_rva,
        size_t cave_len, int (*cave_matches_fn)(uint64_t cave_addr, void *ctx), void *ctx,
        uint64_t *out_slot_rva, uint64_t *out_cave_addr) {
    return cash_sysui_find_got_ex(got_buf, got_count, game_base, got_scan_rva, pad_got_rva,
                                  0ULL, orig_fn, saved_orig_fn, saved_got_rva,
                                  cave_len, cave_matches_fn, ctx, out_slot_rva, out_cave_addr);
}

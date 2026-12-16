#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "repeater.h"
#include "screen_detect.h"

/* Always-resident GXT2 text bank & object addresses verified on GTA VI PPSA38500 01.002.001. */
#define GXT_BANK_BASE         0x80616400000ULL
#define GXT_BANK_VTABLE       0xA64E430ULL
#define GXT_TXT_CLASS         0xA7B7D20ULL

#define GXT_OBJ_ATM_WITHDRAW  0x80616767180ULL  /* "Choose how much you would like to withdraw" */
#define GXT_OBJ_ATM_DEPOSIT   0x806167144a0ULL  /* "Choose how much you would like to deposit" */
#define GXT_OBJ_STASH_WITHDRAW 0x80616769f00ULL /* "Withdraw (~1$~)" */
#define GXT_OBJ_STASH_DEPOSIT  0x8061679de90ULL /* "Deposit (~1$~)" */
#define GXT_OBJ_ADJUST_1      0x8061671d660ULL  /* "Adjust" */
#define GXT_OBJ_ADJUST_2      0x80616736970ULL  /* "Adjust" */

/* Native GTA VI DualSense button tokens verified in the GXT2 bank. */
#define TOK_DPAD_LR  "~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~"
#define TOK_DPAD_UD  "~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~"
#define TOK_L1_R1    "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~"
#define TOK_L2_R2    "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~"

/* Formats an integer dollar amount with thousands separators (e.g. 1000 -> "$1,000"). */
static inline int cash_fmt_usd(char *out, size_t cap, int32_t v) {
    if (!out || cap == 0) return 0;
    uint32_t u = (v < 0) ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
    char raw[16];
    int rlen = snprintf(raw, sizeof raw, "%u", (unsigned)u);
    if (rlen <= 0) {
        out[0] = 0;
        return 0;
    }

    char tmp[32];
    int pos = 0;
    if (v < 0) tmp[pos++] = '-';
    tmp[pos++] = '$';
    for (int i = 0; i < rlen; i++) {
        if (i > 0 && ((rlen - i) % 3) == 0) tmp[pos++] = ',';
        tmp[pos++] = raw[i];
    }
    tmp[pos] = 0;

    int n = snprintf(out, cap, "%s", tmp);
    return (n > 0 && (size_t)n < cap) ? n : (int)(cap - 1);
}

static inline int cash_prompt_atm_subtitle(char *out, size_t cap, int is_deposit, const struct cash_cfg *cfg) {
    if (!out || cap == 0 || !cfg) return 0;
    char f[24], m[24], l[24];
    cash_fmt_usd(f, sizeof f, cfg->atm_fine);
    cash_fmt_usd(m, sizeof m, cfg->atm_med);
    cash_fmt_usd(l, sizeof l, cfg->atm_large);
    return snprintf(out, cap,
        "Choose how much you would like to %s~n~"
        TOK_DPAD_LR " +/-%s   " TOK_L1_R1 " +/-%s   " TOK_L2_R2 " +/-%s",
        is_deposit ? "deposit" : "withdraw", f, m, l);
}

static inline int cash_prompt_stash_action(char *out, size_t cap, int is_deposit, const struct cash_cfg *cfg) {
    if (!out || cap == 0 || !cfg) return 0;
    char m[24], l[24];
    cash_fmt_usd(m, sizeof m, cfg->atm_med);
    cash_fmt_usd(l, sizeof l, cfg->atm_large);
    return snprintf(out, cap,
        "%s (~1$~)   " TOK_DPAD_UD " +/-%s   " TOK_L2_R2 " +/-%s",
        is_deposit ? "Deposit" : "Withdraw", m, l);
}

static inline int cash_prompt_adjust(char *out, size_t cap, enum cash_screen_kind kind, const struct cash_cfg *cfg) {
    if (!out || cap == 0) return 0;
    if (!cfg || kind == SCREEN_NONE) {
        out[0] = 0;
        return 0;
    }

    char f[24], m[24], l[24];
    if (kind == SCREEN_BUCKME) {
        cash_fmt_usd(f, sizeof f, cfg->buckme_fine);
        cash_fmt_usd(m, sizeof m, cfg->buckme_med);
        cash_fmt_usd(l, sizeof l, cfg->buckme_large);
        return snprintf(out, cap,
            TOK_L2_R2 " +/-%s   " TOK_L1_R1 " +/-%s   +/-%s", l, m, f);
    }

    cash_fmt_usd(f, sizeof f, cfg->atm_fine);
    cash_fmt_usd(m, sizeof m, cfg->atm_med);
    cash_fmt_usd(l, sizeof l, cfg->atm_large);
    if (kind == SCREEN_STASH) {
        return snprintf(out, cap,
            TOK_L2_R2 " +/-%s   " TOK_DPAD_UD " +/-%s   +/-%s", l, m, f);
    }
    return snprintf(out, cap,
        TOK_L2_R2 " +/-%s   " TOK_L1_R1 " +/-%s   +/-%s", l, m, f);
}

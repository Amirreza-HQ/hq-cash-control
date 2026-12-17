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
#define GXT_OBJ_STASH_MIN_W   0x8061678df60ULL  /* "~COLOR_WHITE~Min~s~" */
#define GXT_OBJ_STASH_MIN_G   0x806167932f0ULL  /* "~COLOR_GREY~Min~s~" */
#define GXT_OBJ_BM_GOAL_K     0x8061674d130ULL  /* "Goal ~1$~K" */
#define GXT_OBJ_BM_GOAL_M     0x8061678aad0ULL  /* "Goal ~1$~M" */
#define GXT_OBJ_BM_GOAL_DM    0x80616775f00ULL  /* "Goal ~1$~.~2~M" */
#define GXT_OBJ_BM_GOAL_ALL   0x80616728750ULL  /* "All goals reached!" */
#define GXT_OBJ_ADJUST_1      0x8061671d660ULL  /* "Adjust" */
#define GXT_OBJ_ADJUST_2      0x80616736970ULL  /* "Adjust" */

/* Native GTA VI DualSense button tokens verified in the GXT2 bank. */
#define TOK_DPAD_LR  "~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~"
#define TOK_DPAD_UD  "~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~"
#define TOK_L1_R1    "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~"
#define TOK_L2_R2    "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~"
#define TOK_TRIANGLE "~INPUT_FRONTEND_Y~"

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

static inline int cash_prompt_atm_subtitle_ex(char *out, size_t cap, int is_deposit,
                                               const struct cash_cfg *cfg, int show_type) {
    if (!out || cap == 0 || !cfg) return 0;
    char f[24], m[24], l[24];
    cash_fmt_usd(f, sizeof f, cfg->atm_fine);
    cash_fmt_usd(m, sizeof m, cfg->atm_med);
    cash_fmt_usd(l, sizeof l, cfg->atm_large);
    return snprintf(out, cap,
        "Choose how much you would like to %s~n~"
        TOK_DPAD_LR " +/-%s   " TOK_L1_R1 " +/-%s   " TOK_L2_R2 " +/-%s%s",
        is_deposit ? "deposit" : "withdraw", f, m, l,
        show_type ? "   " TOK_TRIANGLE " Type" : "");
}

static inline int cash_prompt_atm_subtitle(char *out, size_t cap, int is_deposit, const struct cash_cfg *cfg) {
    return cash_prompt_atm_subtitle_ex(out, cap, is_deposit, cfg, 0);
}

/* Keeps Jason's Stash top instruction row single-line (~n~ is clipped in this bar) right next to Min/Max. */
static inline int cash_prompt_stash_min_ex(char *out, size_t cap, int is_grey,
                                           const struct cash_cfg *cfg, int show_type) {
    if (!out || cap == 0 || !cfg) return 0;
    char m[24], l[24];
    cash_fmt_usd(m, sizeof m, cfg->atm_med);
    cash_fmt_usd(l, sizeof l, cfg->atm_large);
    const char *min_lbl = is_grey ? "~COLOR_GREY~Min~s~" : "~COLOR_WHITE~Min~s~";
    if (show_type) {
        return snprintf(out, cap,
            "Type " TOK_TRIANGLE "  |  +/-%s " TOK_L2_R2 "  |  +/-%s " TOK_DPAD_UD "  |  %s",
            l, m, min_lbl);
    }
    return snprintf(out, cap,
        "+/-%s " TOK_L2_R2 "  |  +/-%s " TOK_DPAD_UD "  |  %s",
        l, m, min_lbl);
}

static inline int cash_prompt_stash_min(char *out, size_t cap, int is_grey, const struct cash_cfg *cfg) {
    return cash_prompt_stash_min_ex(out, cap, is_grey, cfg, 0);
}

/* Displays BuckMe transfer controls on the phone screen using crisp ASCII key badges (phone strips ~INPUT_~ tokens). */
static inline int cash_prompt_buckme_goal(char *out, size_t cap, const char *goal_tmpl, const struct cash_cfg *cfg) {
    if (!out || cap == 0 || !goal_tmpl || !cfg) return 0;
    char f[24], m[24], l[24];
    cash_fmt_usd(f, sizeof f, cfg->buckme_fine);
    cash_fmt_usd(m, sizeof m, cfg->buckme_med);
    cash_fmt_usd(l, sizeof l, cfg->buckme_large);
    return snprintf(out, cap,
        "%s~n~~n~"
        "[D-Pad]  +/-%s~n~"
        "[L1/R1]  +/-%s~n~"
        "[L2/R2]  +/-%s",
        goal_tmpl, f, m, l);
}

/* Pre-arms GTA VI's bottom-right "Adjust [D-Pad]" instruction label with real DualSense icons for BuckMe & ATM. */
static inline int cash_prompt_adjust_ex(char *out, size_t cap, enum cash_screen_kind kind,
                                        const struct cash_cfg *cfg, int show_type) {
    if (!out || cap == 0) return 0;
    if (!cfg || (kind != SCREEN_ATM && kind != SCREEN_BUCKME)) {
        out[0] = 0;
        return 0;
    }

    char f[24], m[24], l[24];
    if (kind == SCREEN_BUCKME) {
        cash_fmt_usd(f, sizeof f, cfg->buckme_fine);
        cash_fmt_usd(m, sizeof m, cfg->buckme_med);
        cash_fmt_usd(l, sizeof l, cfg->buckme_large);
    } else {
        cash_fmt_usd(f, sizeof f, cfg->atm_fine);
        cash_fmt_usd(m, sizeof m, cfg->atm_med);
        cash_fmt_usd(l, sizeof l, cfg->atm_large);
    }
    if (kind == SCREEN_ATM && show_type) {
        return snprintf(out, cap,
            "Type " TOK_TRIANGLE "  |  +/-%s " TOK_L2_R2 "  |  +/-%s " TOK_L1_R1 "  |  +/-%s",
            l, m, f);
    }
    return snprintf(out, cap,
        "+/-%s " TOK_L2_R2 "  |  +/-%s " TOK_L1_R1 "  |  +/-%s",
        l, m, f);
}

static inline int cash_prompt_adjust(char *out, size_t cap, enum cash_screen_kind kind, const struct cash_cfg *cfg) {
    return cash_prompt_adjust_ex(out, cap, kind, cfg, 0);
}

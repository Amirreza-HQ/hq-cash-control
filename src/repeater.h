#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cash_ctrl.h"

struct cash_cfg {
    int32_t atm_fine;
    int32_t atm_med;
    int32_t atm_large;
    int32_t buckme_fine;
    int32_t buckme_med;
    int32_t buckme_large;
    int32_t hold_delay_ms;
    int32_t repeat_ms;
    int32_t trigger_press;
    int32_t trigger_release;
    int32_t lock_lstick;
    int32_t startup_notify;
    int32_t show_prompts;
    int32_t enable_keypad;
};

struct cash_repeater {
    int      active_dir;    /* -3..+3, 0 = idle */
    int      l2_latched;
    int      r2_latched;
    uint64_t next_fire_ms;
    int      in_hold;
};

static inline int32_t cash_clamp_i32(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline void cash_cfg_defaults(struct cash_cfg *cfg) {
    if (!cfg) return;
    cfg->atm_fine        = 1;
    cfg->atm_med         = 100;
    cfg->atm_large       = 1000;
    cfg->buckme_fine     = 100;
    cfg->buckme_med      = 1000;
    cfg->buckme_large    = 10000;
    cfg->hold_delay_ms   = 320;
    cfg->repeat_ms       = 75;
    cfg->trigger_press   = 100;
    cfg->trigger_release = 60;
    cfg->lock_lstick     = 1;
    cfg->startup_notify  = 1;
    cfg->show_prompts    = 1;
    cfg->enable_keypad   = 1;
}

static inline void cash_cfg_clamp(struct cash_cfg *cfg) {
    if (!cfg) return;
    cfg->atm_fine        = cash_clamp_i32(cfg->atm_fine, 1, 1000000);
    cfg->atm_med         = cash_clamp_i32(cfg->atm_med, 1, 1000000);
    cfg->atm_large       = cash_clamp_i32(cfg->atm_large, 1, 10000000);
    cfg->buckme_fine     = cash_clamp_i32((cfg->buckme_fine / 100) * 100, 100, 1000000);
    cfg->buckme_med      = cash_clamp_i32((cfg->buckme_med / 100) * 100, 100, 1000000);
    cfg->buckme_large    = cash_clamp_i32((cfg->buckme_large / 100) * 100, 100, 10000000);
    cfg->hold_delay_ms   = cash_clamp_i32(cfg->hold_delay_ms, 80, 2000);
    cfg->repeat_ms       = cash_clamp_i32(cfg->repeat_ms, 25, 1000);
    cfg->trigger_press   = cash_clamp_i32(cfg->trigger_press, 10, 250);
    cfg->trigger_release = cash_clamp_i32(cfg->trigger_release, 5, cfg->trigger_press - 1);
    cfg->lock_lstick     = cfg->lock_lstick ? 1 : 0;
    cfg->startup_notify  = cfg->startup_notify ? 1 : 0;
    cfg->show_prompts    = cfg->show_prompts ? 1 : 0;
    cfg->enable_keypad   = cfg->enable_keypad ? 1 : 0;
}

static inline void cash_cfg_parse(struct cash_cfg *cfg, const char *text) {
    if (!cfg) return;
    cash_cfg_defaults(cfg);
    if (!text) return;

    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[160];
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;

        char *s = line;
        while (*s == ' ' || *s == '\t' || *s == '\r') s++;
        if (*s && *s != '#') {
            char *eq = strchr(s, '=');
            if (eq) {
                *eq = 0;
                char *k = s;
                char *kend = eq;
                while (kend > k && (kend[-1] == ' ' || kend[-1] == '\t')) *--kend = 0;
                char *v = eq + 1;
                while (*v == ' ' || *v == '\t') v++;
                long val = strtol(v, NULL, 10);

                if (strcmp(k, "atm_fine") == 0)             cfg->atm_fine = (int32_t)val;
                else if (strcmp(k, "atm_med") == 0)         cfg->atm_med = (int32_t)val;
                else if (strcmp(k, "atm_large") == 0)       cfg->atm_large = (int32_t)val;
                else if (strcmp(k, "buckme_fine") == 0)     cfg->buckme_fine = (int32_t)val;
                else if (strcmp(k, "buckme_med") == 0)      cfg->buckme_med = (int32_t)val;
                else if (strcmp(k, "buckme_large") == 0)    cfg->buckme_large = (int32_t)val;
                else if (strcmp(k, "hold_delay_ms") == 0)   cfg->hold_delay_ms = (int32_t)val;
                else if (strcmp(k, "repeat_ms") == 0)       cfg->repeat_ms = (int32_t)val;
                else if (strcmp(k, "trigger_press") == 0)   cfg->trigger_press = (int32_t)val;
                else if (strcmp(k, "trigger_release") == 0) cfg->trigger_release = (int32_t)val;
                else if (strcmp(k, "lock_lstick") == 0)     cfg->lock_lstick = (int32_t)val;
                else if (strcmp(k, "startup_notify") == 0)  cfg->startup_notify = (int32_t)val;
                else if (strcmp(k, "show_prompts") == 0)    cfg->show_prompts = (int32_t)val;
                else if (strcmp(k, "enable_keypad") == 0)   cfg->enable_keypad = (int32_t)val;
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    cash_cfg_clamp(cfg);
}

static inline int cash_cfg_format(char *buf, size_t cap, const struct cash_cfg *cfg) {
    if (!buf || !cap || !cfg) return 0;
    return snprintf(buf, cap,
        "# HQ Cash Control configuration (changes reload automatically)\n"
        "# Fine = D-Pad Left/Right, Medium = L1/R1, Large = L2/R2\n"
        "\n"
        "# ATM step sizes ($1 minimum step)\n"
        "atm_fine=%d\n"
        "atm_med=%d\n"
        "atm_large=%d\n"
        "\n"
        "# BuckMe app step sizes ($100 minimum step, rounded to $100)\n"
        "buckme_fine=%d\n"
        "buckme_med=%d\n"
        "buckme_large=%d\n"
        "\n"
        "# Linear hold timing in milliseconds (tap -> hold_delay_ms -> steady repeat_ms)\n"
        "hold_delay_ms=%d\n"
        "repeat_ms=%d\n"
        "\n"
        "# Analog L2/R2 thresholds (0..255)\n"
        "trigger_press=%d\n"
        "trigger_release=%d\n"
        "\n"
        "# Center left stick X while ATM/BuckMe picker is open (1=yes, 0=no)\n"
        "lock_lstick=%d\n"
        "\n"
        "# Show a PS5 popup once when HQ Cash Control starts (1=yes, 0=no)\n"
        "startup_notify=%d\n"
        "\n"
        "# Show native on-screen button prompts on ATM/BuckMe/Stash (1=yes, 0=no)\n"
        "show_prompts=%d\n"
        "\n"
        "# Press Triangle on ATMs & Jason's Stash to type an exact amount with the PS5 keypad (1=yes, 0=no)\n"
        "enable_keypad=%d\n",
        (int)cfg->atm_fine, (int)cfg->atm_med, (int)cfg->atm_large,
        (int)cfg->buckme_fine, (int)cfg->buckme_med, (int)cfg->buckme_large,
        (int)cfg->hold_delay_ms, (int)cfg->repeat_ms,
        (int)cfg->trigger_press, (int)cfg->trigger_release,
        (int)cfg->lock_lstick, (int)cfg->startup_notify, (int)cfg->show_prompts,
        (int)cfg->enable_keypad);
}

static inline void cash_repeater_reset(struct cash_repeater *r) {
    if (!r) return;
    memset(r, 0, sizeof *r);
}

/* Decodes raw buttons + analog L2/R2 into a single signed tier (-3..+3), or 0 if idle,
   opposing buttons cancel within a tier, or multiple tiers are held simultaneously.
   When med_use_ud != 0 (Jason's Stash), D-Pad Down/Up drive medium steps (-2/+2) and L1/R1 are ignored. */
static inline int cash_repeater_decode_ex(struct cash_repeater *r, const struct cash_cfg *cfg,
                                          uint32_t raw_buttons, uint8_t raw_l2, uint8_t raw_r2,
                                          int med_use_ud) {
    if (!r || !cfg) return 0;

    if (r->l2_latched) {
        if ((int)raw_l2 < cfg->trigger_release) r->l2_latched = 0;
    } else {
        if ((int)raw_l2 >= cfg->trigger_press) r->l2_latched = 1;
    }

    if (r->r2_latched) {
        if ((int)raw_r2 < cfg->trigger_release) r->r2_latched = 0;
    } else {
        if ((int)raw_r2 >= cfg->trigger_press) r->r2_latched = 1;
    }

    int fine_l  = (raw_buttons & BTN_LEFT)  != 0;
    int fine_r  = (raw_buttons & BTN_RIGHT) != 0;
    int med_l   = med_use_ud ? ((raw_buttons & BTN_DOWN) != 0) : ((raw_buttons & BTN_L1) != 0);
    int med_r   = med_use_ud ? ((raw_buttons & BTN_UP)   != 0) : ((raw_buttons & BTN_R1) != 0);
    int large_l = r->l2_latched;
    int large_r = r->r2_latched;

    int active_tiers = 0;
    int dir = 0;

    if (fine_l ^ fine_r)   { active_tiers++; dir = fine_r  ?  1 : -1; }
    if (med_l ^ med_r)     { active_tiers++; dir = med_r   ?  2 : -2; }
    if (large_l ^ large_r) { active_tiers++; dir = large_r ?  3 : -3; }

    /* Opposing inputs on one tier (e.g. L1+R1 shortcut combo) or multi-tier overlaps stay 0. */
    if ((fine_l && fine_r) || (med_l && med_r) || (large_l && large_r) || active_tiers != 1)
        return 0;
    return dir;
}

static inline int cash_repeater_decode(struct cash_repeater *r, const struct cash_cfg *cfg,
                                       uint32_t raw_buttons, uint8_t raw_l2, uint8_t raw_r2) {
    return cash_repeater_decode_ex(r, cfg, raw_buttons, raw_l2, raw_r2, 0);
}

/* Advances the linear hold repeater. Returns non-zero signed tier only on ticks that should step now. */
static inline int cash_repeater_tick_ex(struct cash_repeater *r, const struct cash_cfg *cfg,
                                        uint32_t raw_buttons, uint8_t raw_l2, uint8_t raw_r2,
                                        uint64_t now_ms, int med_use_ud) {
    if (!r || !cfg) return 0;
    int dir = cash_repeater_decode_ex(r, cfg, raw_buttons, raw_l2, raw_r2, med_use_ud);

    if (dir == 0) {
        r->active_dir = 0;
        r->in_hold = 0;
        r->next_fire_ms = 0;
        return 0;
    }

    if (dir != r->active_dir) {
        r->active_dir = dir;
        r->in_hold = 0;
        r->next_fire_ms = now_ms + (uint64_t)cfg->hold_delay_ms;
        return dir;
    }

    if (now_ms >= r->next_fire_ms) {
        uint64_t rep = (uint64_t)cfg->repeat_ms;
        r->in_hold = 1;
        r->next_fire_ms = (now_ms - r->next_fire_ms >= rep) ? (now_ms + rep) : (r->next_fire_ms + rep);
        return dir;
    }

    return 0;
}

static inline int cash_repeater_tick(struct cash_repeater *r, const struct cash_cfg *cfg,
                                     uint32_t raw_buttons, uint8_t raw_l2, uint8_t raw_r2,
                                     uint64_t now_ms) {
    return cash_repeater_tick_ex(r, cfg, raw_buttons, raw_l2, raw_r2, now_ms, 0);
}

static inline int32_t cash_step_for_tier(const struct cash_cfg *cfg, int is_buckme, int tier) {
    if (!cfg || tier == 0) return 0;
    int mag = tier < 0 ? -tier : tier;
    int32_t step = 0;
    if (is_buckme) {
        step = (mag == 1) ? cfg->buckme_fine : (mag == 2) ? cfg->buckme_med : cfg->buckme_large;
    } else {
        step = (mag == 1) ? cfg->atm_fine : (mag == 2) ? cfg->atm_med : cfg->atm_large;
    }
    return tier < 0 ? -step : step;
}

/* Computes target amount, optional pre-write amount (`target - sign * base_unit`), and direction button.
   Returns 1 if a step should happen, 0 if already clamped at the boundary (`target == cur`). */
static inline int cash_calc_nudge(int32_t cur, int32_t delta, int32_t min_v, int32_t max_v,
                                  int32_t base_unit, int32_t *target_out, int32_t *pre_out,
                                  int *need_write_out, uint32_t *dir_btn_out) {
    if (base_unit <= 0 || max_v < min_v || delta == 0) return 0;

    int64_t raw = (int64_t)cur + (int64_t)delta;
    if (raw < min_v) raw = min_v;
    if (raw > max_v) raw = max_v;

    if (base_unit > 1) {
        int64_t rel = raw - (int64_t)min_v;
        rel = (rel / base_unit) * base_unit;
        raw = (int64_t)min_v + rel;
        if (raw < min_v) raw = min_v;
    }

    int32_t target = (int32_t)raw;
    if (target == cur) return 0;

    int32_t sign = (target > cur) ? 1 : -1;
    int32_t pre = target - sign * base_unit;
    uint32_t btn = (sign > 0) ? BTN_RIGHT : BTN_LEFT;

    if (target_out) *target_out = target;
    if (pre_out) *pre_out = pre;
    if (need_write_out) *need_write_out = (pre != cur) ? 1 : 0;
    if (dir_btn_out) *dir_btn_out = btn;
    return 1;
}

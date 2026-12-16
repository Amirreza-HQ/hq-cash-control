#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "repeater.h"

int main(void) {
    struct cash_cfg cfg;
    cash_cfg_defaults(&cfg);
    assert(cfg.atm_fine == 1);
    assert(cfg.atm_med == 100);
    assert(cfg.atm_large == 1000);
    assert(cfg.buckme_fine == 100);
    assert(cfg.buckme_med == 1000);
    assert(cfg.buckme_large == 10000);

    char formatted[1024];
    int fn = cash_cfg_format(formatted, sizeof formatted, &cfg);
    assert(fn > 0 && (size_t)fn < sizeof formatted);

    struct cash_cfg reparsed;
    cash_cfg_parse(&reparsed, formatted);
    assert(memcmp(&cfg, &reparsed, sizeof cfg) == 0);

    /* Custom parsing & clamping (BuckMe steps snapped to $100, release < press) */
    cash_cfg_parse(&cfg,
        "atm_fine = 5\n"
        "buckme_med = 1550\n"
        "hold_delay_ms = 200\n"
        "repeat_ms = 80\n"
        "trigger_press = 90\n"
        "trigger_release = 200\n");
    assert(cfg.atm_fine == 5);
    assert(cfg.buckme_med == 1500);
    assert(cfg.hold_delay_ms == 200);
    assert(cfg.repeat_ms == 80);
    assert(cfg.trigger_release < cfg.trigger_press);

    cash_cfg_defaults(&cfg);
    struct cash_repeater r;
    cash_repeater_reset(&r);

    /* Tap fires immediately, stays silent during 320 ms hold delay, then repeats linearly every 75 ms */
    assert(cash_repeater_tick(&r, &cfg, 0, 0, 0, 1000) == 0);
    assert(cash_repeater_tick(&r, &cfg, BTN_R1, 0, 0, 1010) == 2);
    assert(cash_repeater_tick(&r, &cfg, BTN_R1, 0, 0, 1100) == 0);
    assert(cash_repeater_tick(&r, &cfg, BTN_R1, 0, 0, 1329) == 0);
    assert(cash_repeater_tick(&r, &cfg, BTN_R1, 0, 0, 1330) == 2);
    assert(cash_repeater_tick(&r, &cfg, BTN_R1, 0, 0, 1404) == 0);
    assert(cash_repeater_tick(&r, &cfg, BTN_R1, 0, 0, 1405) == 2);
    assert(cash_repeater_tick(&r, &cfg, BTN_R1, 0, 0, 1480) == 2);

    /* Opposing combo (L1 + R1, Left + Right) cancels cleanly */
    assert(cash_repeater_tick(&r, &cfg, BTN_L1 | BTN_R1, 0, 0, 1500) == 0);
    assert(cash_repeater_tick(&r, &cfg, BTN_LEFT | BTN_RIGHT, 0, 0, 1510) == 0);

    /* Analog L2/R2 trigger hysteresis */
    cash_repeater_reset(&r);
    assert(cash_repeater_tick(&r, &cfg, BTN_R2, 0, 99, 2000) == 0);
    assert(cash_repeater_tick(&r, &cfg, BTN_R2, 0, 100, 2010) == 3);
    assert(cash_repeater_tick(&r, &cfg, BTN_R2, 0, 70, 2330) == 3); /* still latched above release=60 */
    assert(cash_repeater_tick(&r, &cfg, 0, 0, 59, 2350) == 0);       /* released below 60 */
    assert(cash_repeater_tick(&r, &cfg, 0, 120, 0, 2360) == -3);     /* L2 large decrement */

    /* Nudge math: ATM */
    int32_t target = 0, pre = 0;
    int need_wr = 0;
    uint32_t btn = 0;
    assert(cash_calc_nudge(436, 1000, 0, 92713, 1, &target, &pre, &need_wr, &btn) == 1);
    assert(target == 1436 && pre == 1435 && need_wr == 1 && btn == BTN_RIGHT);

    assert(cash_calc_nudge(436, 1, 0, 92713, 1, &target, &pre, &need_wr, &btn) == 1);
    assert(target == 437 && pre == 436 && need_wr == 0 && btn == BTN_RIGHT);

    assert(cash_calc_nudge(92713, 1000, 0, 92713, 1, &target, &pre, &need_wr, &btn) == 0);

    /* Nudge math: BuckMe ($100 minimum step, previewed live cap $66,400) */
    assert(cash_calc_nudge(3000, 1000, 100, 66400, 100, &target, &pre, &need_wr, &btn) == 1);
    assert(target == 4000 && pre == 3900 && need_wr == 1 && btn == BTN_RIGHT);

    assert(cash_calc_nudge(300, -10000, 100, 66400, 100, &target, &pre, &need_wr, &btn) == 1);
    assert(target == 100 && pre == 200 && need_wr == 1 && btn == BTN_LEFT);

    assert(cash_calc_nudge(100, -100, 100, 66400, 100, &target, &pre, &need_wr, &btn) == 0);

    /* Jason's Stash mode (med_use_ud=1): D-Pad Up/Down drive medium (+/-2), L1/R1 ignored */
    cash_repeater_reset(&r);
    assert(cash_repeater_tick_ex(&r, &cfg, BTN_L1, 0, 0, 3000, 1) == 0);
    assert(cash_repeater_tick_ex(&r, &cfg, BTN_R1, 0, 0, 3010, 1) == 0);
    assert(cash_repeater_tick_ex(&r, &cfg, BTN_UP, 0, 0, 3020, 1) == 2);
    assert(cash_repeater_tick_ex(&r, &cfg, BTN_UP, 0, 0, 3340, 1) == 2);
    assert(cash_repeater_tick_ex(&r, &cfg, BTN_DOWN, 0, 0, 3350, 1) == -2);
    assert(cash_repeater_tick_ex(&r, &cfg, BTN_UP | BTN_DOWN, 0, 0, 3360, 1) == 0);
    assert(cash_repeater_tick_ex(&r, &cfg, 0, 150, 0, 3370, 1) == -3);

    printf("repeater ok\n");
    return 0;
}

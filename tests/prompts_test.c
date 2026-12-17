#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "prompts.h"

int main(void) {
    char buf[320];

    assert(cash_fmt_usd(buf, sizeof buf, 1) > 0 && strcmp(buf, "$1") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 100) > 0 && strcmp(buf, "$100") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 1000) > 0 && strcmp(buf, "$1,000") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 10000) > 0 && strcmp(buf, "$10,000") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 1234567) > 0 && strcmp(buf, "$1,234,567") == 0);

    struct cash_cfg cfg;
    cash_cfg_defaults(&cfg);
    assert(cfg.show_prompts == 1);
    assert(cfg.enable_keypad == 1);

    /* Config round-trip for show_prompts and enable_keypad */
    char cfg_txt[1024];
    cfg.show_prompts = 0;
    cfg.enable_keypad = 0;
    assert(cash_cfg_format(cfg_txt, sizeof cfg_txt, &cfg) > 0);
    assert(strstr(cfg_txt, "show_prompts=0") != NULL);
    assert(strstr(cfg_txt, "enable_keypad=0") != NULL);
    struct cash_cfg parsed;
    cash_cfg_parse(&parsed, cfg_txt);
    assert(parsed.show_prompts == 0);
    assert(parsed.enable_keypad == 0);
    cash_cfg_parse(&parsed, "show_prompts=1\nenable_keypad=1\n");
    assert(parsed.show_prompts == 1);
    assert(parsed.enable_keypad == 1);

    /* ATM Withdraw & Deposit subtitles (with and without Triangle Type hint) */
    int nw = cash_prompt_atm_subtitle(buf, sizeof buf, 0, &cfg);
    assert(nw > 0 && (size_t)nw < CASH_PROMPT_ATM_CAP);
    assert(strstr(buf, "Choose how much you would like to withdraw~n~") == buf);
    assert(strstr(buf, "~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~ +/-$1") != NULL);
    assert(strstr(buf, "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~ +/-$100") != NULL);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$1,000") != NULL);
    assert(strstr(buf, "Type") == NULL);

    int nw_type = cash_prompt_atm_subtitle_ex(buf, sizeof buf, 0, &cfg, 1);
    assert(nw_type > 0 && (size_t)nw_type < CASH_PROMPT_ATM_CAP);
    assert(strstr(buf, TOK_TRIANGLE " Type") != NULL);

    int nd = cash_prompt_atm_subtitle_ex(buf, sizeof buf, 1, &cfg, 1);
    assert(nd > 0 && (size_t)nd < CASH_PROMPT_ATM_CAP);
    assert(strstr(buf, "Choose how much you would like to deposit~n~") == buf);
    assert(strstr(buf, "+/-$1,000") != NULL);
    assert(strstr(buf, TOK_TRIANGLE " Type") != NULL);

    /* Jason's Stash single-line hint before ~COLOR_WHITE~Min~s~ and ~COLOR_GREY~Min~s~ (no ~n~) */
    int sw = cash_prompt_stash_min(buf, sizeof buf, 0, &cfg);
    assert(sw > 0 && (size_t)sw < CASH_PROMPT_STASH_CAP);
    assert(strstr(buf, "~n~") == NULL);
    assert(strcmp(buf, "+/-$1,000 ~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~  |  +/-$100 ~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~  |  ~COLOR_WHITE~Min~s~") == 0);

    int sg = cash_prompt_stash_min(buf, sizeof buf, 1, &cfg);
    assert(sg > 0 && (size_t)sg < CASH_PROMPT_STASH_CAP);
    assert(strstr(buf, "~n~") == NULL);
    assert(strstr(buf, "~COLOR_GREY~Min~s~") != NULL);

    int swt = cash_prompt_stash_min_ex(buf, sizeof buf, 0, &cfg, 1);
    assert(swt > 0 && (size_t)swt < CASH_PROMPT_STASH_CAP);
    assert(strcmp(buf, "Type ~INPUT_FRONTEND_Y~  |  +/-$1,000 ~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~  |  +/-$100 ~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~  |  ~COLOR_WHITE~Min~s~") == 0);

    /* BuckMe phone-screen stacked rows under all 4 Family Savings Goal templates */
    const char *tmpls[4] = {
        "Goal ~1$~K",
        "Goal ~1$~M",
        "Goal ~1$~.~2~M",
        "All goals reached!"
    };
    for (int i = 0; i < 4; i++) {
        int nb = cash_prompt_buckme_goal(buf, sizeof buf, tmpls[i], &cfg);
        assert(nb > 0 && (size_t)nb < CASH_PROMPT_BM_CAP);
        assert(strncmp(buf, tmpls[i], strlen(tmpls[i])) == 0);
        assert(strstr(buf, "~INPUT_") == NULL);
        assert(strstr(buf, "~n~~n~[D-Pad]  +/-$100~n~") != NULL);
        assert(strstr(buf, "[L1/R1]  +/-$1,000~n~") != NULL);
        assert(strstr(buf, "[L2/R2]  +/-$10,000") != NULL);
    }

    /* Pre-armed bottom-right Adjust instruction bar with real DualSense icons */
    int ab = cash_prompt_adjust(buf, sizeof buf, SCREEN_BUCKME, &cfg);
    assert(ab > 0 && (size_t)ab < CASH_PROMPT_ADJ_CAP);
    assert(strstr(buf, "~n~") == NULL);
    assert(strcmp(buf, "+/-$10,000 ~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~  |  +/-$1,000 ~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~  |  +/-$100") == 0);

    int aa = cash_prompt_adjust(buf, sizeof buf, SCREEN_ATM, &cfg);
    assert(aa > 0 && (size_t)aa < CASH_PROMPT_ADJ_CAP);
    assert(strstr(buf, "~n~") == NULL);
    assert(strcmp(buf, "+/-$1,000 ~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~  |  +/-$100 ~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~  |  +/-$1") == 0);

    int aat = cash_prompt_adjust_ex(buf, sizeof buf, SCREEN_ATM, &cfg, 1);
    assert(aat > 0 && (size_t)aat < CASH_PROMPT_ADJ_CAP);
    assert(strcmp(buf, "Type ~INPUT_FRONTEND_Y~  |  +/-$1,000 ~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~  |  +/-$100 ~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~  |  +/-$1") == 0);

    assert(cash_prompt_adjust(buf, sizeof buf, SCREEN_STASH, &cfg) == 0);
    assert(buf[0] == 0);
    assert(cash_prompt_adjust(buf, sizeof buf, SCREEN_NONE, &cfg) == 0);
    assert(buf[0] == 0);

    /* Custom large step sizes stay within dedicated BSS buffer capacities */
    cfg.atm_fine = 5;
    cfg.atm_med = 250;
    cfg.atm_large = 50000;
    cfg.buckme_fine = 500;
    cfg.buckme_med = 5000;
    cfg.buckme_large = 100000;
    assert(cash_prompt_atm_subtitle_ex(buf, sizeof buf, 0, &cfg, 1) < (int)CASH_PROMPT_ATM_CAP);
    assert(cash_prompt_stash_min_ex(buf, sizeof buf, 0, &cfg, 1) < (int)CASH_PROMPT_STASH_CAP);
    assert(cash_prompt_buckme_goal(buf, sizeof buf, "Goal ~1$~.~2~M", &cfg) < (int)CASH_PROMPT_BM_CAP);
    assert(cash_prompt_adjust(buf, sizeof buf, SCREEN_BUCKME, &cfg) < (int)CASH_PROMPT_ADJ_CAP);
    assert(cash_prompt_adjust_ex(buf, sizeof buf, SCREEN_ATM, &cfg, 1) < (int)CASH_PROMPT_ADJ_CAP);

    /* Verify BSS prompt buffers stay strictly in [0xE7C5880, 0xE7C6000] with zero overlap */
    assert(CASH_PROMPT_BM_K_RVA >= 0xE7C5880ULL);
    assert(CASH_PROMPT_BM_K_RVA + CASH_PROMPT_BM_CAP == CASH_PROMPT_BM_M_RVA);
    assert(CASH_PROMPT_BM_M_RVA + CASH_PROMPT_BM_CAP == CASH_PROMPT_BM_DM_RVA);
    assert(CASH_PROMPT_BM_DM_RVA + CASH_PROMPT_BM_CAP == CASH_PROMPT_BM_ALL_RVA);
    assert(CASH_PROMPT_BM_ALL_RVA + CASH_PROMPT_BM_CAP == CASH_PROMPT_ADJ_RVA);
    assert(CASH_PROMPT_ADJ_RVA + CASH_PROMPT_ADJ_CAP == CASH_CTRL_RVA);
    assert(CASH_PROMPT_ATM_W_RVA == CASH_CTRL_RVA + 0x80ULL);
    assert(CASH_PROMPT_ATM_W_RVA + CASH_PROMPT_ATM_CAP == CASH_PROMPT_ATM_D_RVA);
    assert(CASH_PROMPT_ATM_D_RVA + CASH_PROMPT_ATM_CAP == CASH_PROMPT_STASH_MIN_W_RVA);
    assert(CASH_PROMPT_STASH_MIN_W_RVA + CASH_PROMPT_STASH_CAP == CASH_PROMPT_STASH_MIN_G_RVA);
    assert(CASH_PROMPT_STASH_MIN_G_RVA + CASH_PROMPT_STASH_CAP <= 0xE7C6000ULL);

    printf("prompts ok\n");
    return 0;
}

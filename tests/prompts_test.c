#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "prompts.h"

int main(void) {
    char buf[256];

    assert(cash_fmt_usd(buf, sizeof buf, 1) > 0 && strcmp(buf, "$1") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 100) > 0 && strcmp(buf, "$100") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 1000) > 0 && strcmp(buf, "$1,000") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 10000) > 0 && strcmp(buf, "$10,000") == 0);
    assert(cash_fmt_usd(buf, sizeof buf, 1234567) > 0 && strcmp(buf, "$1,234,567") == 0);

    struct cash_cfg cfg;
    cash_cfg_defaults(&cfg);
    assert(cfg.show_prompts == 1);

    /* Config round-trip for show_prompts */
    char cfg_txt[1024];
    cfg.show_prompts = 0;
    assert(cash_cfg_format(cfg_txt, sizeof cfg_txt, &cfg) > 0);
    assert(strstr(cfg_txt, "show_prompts=0") != NULL);
    struct cash_cfg parsed;
    cash_cfg_parse(&parsed, cfg_txt);
    assert(parsed.show_prompts == 0);
    cash_cfg_parse(&parsed, "show_prompts=1\n");
    assert(parsed.show_prompts == 1);

    /* ATM Withdraw & Deposit subtitles */
    int nw = cash_prompt_atm_subtitle(buf, sizeof buf, 0, &cfg);
    assert(nw > 0 && (size_t)nw < CASH_PROMPT_CAP);
    assert(strstr(buf, "Choose how much you would like to withdraw~n~") == buf);
    assert(strstr(buf, "~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~ +/-$1") != NULL);
    assert(strstr(buf, "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~ +/-$100") != NULL);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$1,000") != NULL);

    int nd = cash_prompt_atm_subtitle(buf, sizeof buf, 1, &cfg);
    assert(nd > 0 && (size_t)nd < CASH_PROMPT_CAP);
    assert(strstr(buf, "Choose how much you would like to deposit~n~") == buf);
    assert(strstr(buf, "+/-$1,000") != NULL);

    /* Jason's Stash stacked rows above ~COLOR_WHITE~Min~s~ and ~COLOR_GREY~Min~s~ */
    int sw = cash_prompt_stash_min(buf, sizeof buf, 0, &cfg);
    assert(sw > 0 && (size_t)sw < CASH_PROMPT_CAP);
    assert(strstr(buf, "+/-$1,000 ~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~~n~") == buf);
    assert(strstr(buf, "+/-$100 ~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~~n~") != NULL);
    assert(strstr(buf, "+/-$1 ~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~~n~~COLOR_WHITE~Min~s~") != NULL);

    int sg = cash_prompt_stash_min(buf, sizeof buf, 1, &cfg);
    assert(sg > 0 && (size_t)sg < CASH_PROMPT_CAP);
    assert(strstr(buf, "~COLOR_GREY~Min~s~") != NULL);

    /* BuckMe phone-screen stacked rows under all 4 Family Savings Goal templates */
    const char *tmpls[4] = {
        "Goal ~1$~K",
        "Goal ~1$~M",
        "Goal ~1$~.~2~M",
        "All goals reached!"
    };
    for (int i = 0; i < 4; i++) {
        int nb = cash_prompt_buckme_goal(buf, sizeof buf, tmpls[i], &cfg);
        assert(nb > 0 && (size_t)nb < CASH_PROMPT_CAP);
        assert(strncmp(buf, tmpls[i], strlen(tmpls[i])) == 0);
        assert(strstr(buf, "~n~~n~~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~ +/-$100~n~") != NULL);
        assert(strstr(buf, "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~ +/-$1,000~n~") != NULL);
        assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$10,000") != NULL);
    }

    /* Custom large step sizes still stay within CASH_PROMPT_CAP */
    cfg.atm_fine = 5;
    cfg.atm_med = 250;
    cfg.atm_large = 50000;
    cfg.buckme_fine = 500;
    cfg.buckme_med = 5000;
    cfg.buckme_large = 100000;
    assert(cash_prompt_atm_subtitle(buf, sizeof buf, 0, &cfg) < (int)CASH_PROMPT_CAP);
    assert(cash_prompt_stash_min(buf, sizeof buf, 0, &cfg) < (int)CASH_PROMPT_CAP);
    assert(cash_prompt_buckme_goal(buf, sizeof buf, "Goal ~1$~.~2~M", &cfg) < (int)CASH_PROMPT_CAP);

    /* Verify BSS prompt buffers do not overlap mvfg_bridge, cash_ctrl, or MVFG VA_DATA */
    assert(CASH_PROMPT_BM_K_RVA >= 0xE7C5880ULL);
    assert(CASH_PROMPT_BM_K_RVA + CASH_PROMPT_CAP == CASH_PROMPT_BM_M_RVA);
    assert(CASH_PROMPT_BM_M_RVA + CASH_PROMPT_CAP == CASH_PROMPT_BM_DM_RVA);
    assert(CASH_PROMPT_BM_DM_RVA + CASH_PROMPT_CAP == CASH_PROMPT_BM_ALL_RVA);
    assert(CASH_PROMPT_BM_ALL_RVA + CASH_PROMPT_CAP == CASH_CTRL_RVA);
    assert(CASH_PROMPT_ATM_W_RVA == CASH_CTRL_RVA + 0x80ULL);
    assert(CASH_PROMPT_ATM_W_RVA + CASH_PROMPT_CAP == CASH_PROMPT_ATM_D_RVA);
    assert(CASH_PROMPT_ATM_D_RVA + CASH_PROMPT_CAP == CASH_PROMPT_STASH_MIN_W_RVA);
    assert(CASH_PROMPT_STASH_MIN_W_RVA + CASH_PROMPT_CAP == CASH_PROMPT_STASH_MIN_G_RVA);
    assert(CASH_PROMPT_STASH_MIN_G_RVA + CASH_PROMPT_CAP <= 0xE7C6000ULL);

    printf("prompts ok\n");
    return 0;
}

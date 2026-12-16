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
    assert(nw > 0 && (size_t)nw < CASH_PROMPT_ATM_W_CAP);
    assert(strstr(buf, "Choose how much you would like to withdraw~n~") == buf);
    assert(strstr(buf, "~INPUT_FRONTEND_LEFT~~INPUT_FRONTEND_RIGHT~ +/-$1") != NULL);
    assert(strstr(buf, "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~ +/-$100") != NULL);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$1,000") != NULL);

    int nd = cash_prompt_atm_subtitle(buf, sizeof buf, 1, &cfg);
    assert(nd > 0 && (size_t)nd < CASH_PROMPT_ATM_D_CAP);
    assert(strstr(buf, "Choose how much you would like to deposit~n~") == buf);
    assert(strstr(buf, "+/-$1,000") != NULL);

    /* Custom step size check */
    cfg.atm_fine = 5;
    cfg.atm_med = 250;
    cfg.atm_large = 5000;
    nw = cash_prompt_atm_subtitle(buf, sizeof buf, 0, &cfg);
    assert(nw > 0 && (size_t)nw < CASH_PROMPT_ATM_W_CAP);
    assert(strstr(buf, "+/-$5") != NULL);
    assert(strstr(buf, "+/-$250") != NULL);
    assert(strstr(buf, "+/-$5,000") != NULL);
    cash_cfg_defaults(&cfg);

    /* Stash Withdraw & Deposit actions keep (~1$~) placeholder intact */
    int sw = cash_prompt_stash_action(buf, sizeof buf, 0, &cfg);
    assert(sw > 0 && (size_t)sw < CASH_PROMPT_STASH_W_CAP);
    assert(strstr(buf, "Withdraw (~1$~)") == buf);
    assert(strstr(buf, "~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~ +/-$100") != NULL);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$1,000") != NULL);

    int sd = cash_prompt_stash_action(buf, sizeof buf, 1, &cfg);
    assert(sd > 0 && (size_t)sd < CASH_PROMPT_STASH_D_CAP);
    assert(strstr(buf, "Deposit (~1$~)") == buf);
    assert(strstr(buf, "~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~ +/-$100") != NULL);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$1,000") != NULL);

    /* Adjust button prompt across screens */
    int na = cash_prompt_adjust(buf, sizeof buf, SCREEN_ATM, &cfg);
    assert(na > 0 && (size_t)na < CASH_PROMPT_ADJ_CAP);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$1,000") != NULL);
    assert(strstr(buf, "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~ +/-$100") != NULL);
    assert(strstr(buf, "+/-$1") != NULL);

    int nb = cash_prompt_adjust(buf, sizeof buf, SCREEN_BUCKME, &cfg);
    assert(nb > 0 && (size_t)nb < CASH_PROMPT_ADJ_CAP);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$10,000") != NULL);
    assert(strstr(buf, "~INPUT_GAME_MENU_TAB_LEFT~~INPUT_GAME_MENU_TAB_RIGHT~ +/-$1,000") != NULL);
    assert(strstr(buf, "+/-$100") != NULL);

    int ns = cash_prompt_adjust(buf, sizeof buf, SCREEN_STASH, &cfg);
    assert(ns > 0 && (size_t)ns < CASH_PROMPT_ADJ_CAP);
    assert(strstr(buf, "~INPUT_SCRIPT_LT~~INPUT_SCRIPT_RT~ +/-$1,000") != NULL);
    assert(strstr(buf, "~INPUT_FRONTEND_UP~~INPUT_FRONTEND_DOWN~ +/-$100") != NULL);
    assert(strstr(buf, "+/-$1") != NULL);

    assert(cash_prompt_adjust(buf, sizeof buf, SCREEN_NONE, &cfg) == 0);
    assert(buf[0] == 0);

    /* Verify BSS prompt buffers stay strictly below MVFG's 0xE7C6000 */
    assert(CASH_PROMPT_ADJ_RVA + CASH_PROMPT_ADJ_CAP <= 0xE7C6000ULL);

    printf("prompts ok\n");
    return 0;
}

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ime_keypad.h"

int main(void) {
    assert(sizeof(struct cash_ime_param) == 96);
    assert(sizeof(struct cash_ime_result) == 16);
    assert(sizeof(struct cash_ime_mem) <= 4096);

    uint16_t u16[32];
    char asc[32];
    assert(cash_utf16_from_ascii(u16, 32, "12345") == 5);
    assert(u16[0] == '1' && u16[4] == '5' && u16[5] == 0);
    assert(cash_utf16_to_ascii(asc, sizeof asc, u16, 32) == 5);
    assert(strcmp(asc, "12345") == 0);

    int32_t amt = -1;

    /* Valid plain integer */
    cash_utf16_from_ascii(u16, 32, "25000");
    assert(cash_ime_parse_amount(u16, 32, 10, 100000, &amt) == 1 && amt == 25000);

    /* Formatted with $, commas, spaces */
    cash_utf16_from_ascii(u16, 32, " $12,345 ");
    assert(cash_ime_parse_amount(u16, 32, 10, 100000, &amt) == 1 && amt == 12345);

    /* Clamp below min and above max */
    cash_utf16_from_ascii(u16, 32, "3");
    assert(cash_ime_parse_amount(u16, 32, 10, 100000, &amt) == 1 && amt == 10);

    cash_utf16_from_ascii(u16, 32, "999999999");
    assert(cash_ime_parse_amount(u16, 32, 10, 91465, &amt) == 1 && amt == 91465);

    /* Reject empty, formatting-only, or non-numeric garbage */
    cash_utf16_from_ascii(u16, 32, "");
    assert(cash_ime_parse_amount(u16, 32, 10, 100000, &amt) == 0);

    cash_utf16_from_ascii(u16, 32, "  $, ");
    assert(cash_ime_parse_amount(u16, 32, 10, 100000, &amt) == 0);

    cash_utf16_from_ascii(u16, 32, "12a34");
    assert(cash_ime_parse_amount(u16, 32, 10, 100000, &amt) == 0);

    /* Remote pointer construction for ATM Deposit & Withdraw */
    struct cash_ime_mem mem;
    const uint64_t rbase = 0x7000100000ULL;
    cash_ime_build_atm_param(&mem, rbase, 0x10000001, 2, 10, 91465);
    assert(mem.user_id == 0x10000001);
    assert(mem.param.user_id == 0x10000001);
    assert(mem.param.type == CASH_IME_TYPE_NUMBER);
    assert(mem.param.max_text_length == CASH_IME_MAX_DIGITS);
    assert(mem.param.input_text_buffer == rbase + offsetof(struct cash_ime_mem, input_buf));
    assert(mem.param.placeholder == rbase + offsetof(struct cash_ime_mem, placeholder_buf));
    assert(mem.param.title == rbase + offsetof(struct cash_ime_mem, title_buf));
    assert(mem.param.horizontal_alignment == CASH_IME_ALIGN_CENTER);
    assert(mem.param.vertical_alignment == CASH_IME_ALIGN_CENTER);
    for (size_t i = 0; i < sizeof mem.param.reserved; i++)
        assert(mem.param.reserved[i] == 0);

    assert(cash_utf16_to_ascii(asc, sizeof asc, mem.title_buf, 64) > 0);
    assert(strcmp(asc, "ATM Deposit ($10 - $91,465)") == 0);
    assert(cash_utf16_to_ascii(asc, sizeof asc, mem.placeholder_buf, 32) > 0);
    assert(strcmp(asc, "10 - 91465") == 0);

    /* Stash Withdraw & Deposit title and placeholder */
    cash_ime_build_param(&mem, rbase, 0x10000001, SCREEN_STASH, 1, 1, 100000000);
    assert(cash_utf16_to_ascii(asc, sizeof asc, mem.title_buf, 64) > 0);
    assert(strcmp(asc, "Stash Withdraw") == 0);
    assert(cash_utf16_to_ascii(asc, sizeof asc, mem.placeholder_buf, 32) > 0);
    assert(strcmp(asc, "Enter amount") == 0);

    cash_ime_build_param(&mem, rbase, 0x10000001, SCREEN_STASH, 2, 1, 100000000);
    assert(cash_utf16_to_ascii(asc, sizeof asc, mem.title_buf, 64) > 0);
    assert(strcmp(asc, "Stash Deposit") == 0);

    printf("ime_keypad ok\n");
    return 0;
}

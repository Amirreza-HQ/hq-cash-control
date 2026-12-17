#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "prompts.h"

#define CASH_SYSMOD_IME_DIALOG  0x0096u
#define CASH_IME_TYPE_NUMBER    4u
#define CASH_IME_ALIGN_CENTER   1u
#define CASH_IME_MAX_DIGITS     9u

#define CASH_IME_STATUS_NONE     0u
#define CASH_IME_STATUS_RUNNING  1u
#define CASH_IME_STATUS_FINISHED 2u

#define CASH_IME_END_OK          0u
#define CASH_IME_END_CANCELED    1u
#define CASH_IME_END_ABORTED     2u

/* Exact PS4/PS5 libSceImeDialog SceImeDialogParam layout (96 bytes). */
struct cash_ime_param {
    int32_t  user_id;              /* +0x00 */
    uint32_t type;                 /* +0x04 */
    uint64_t supported_languages;  /* +0x08 */
    uint32_t enter_label;          /* +0x10 */
    uint32_t input_method;         /* +0x14 */
    uint64_t filter;               /* +0x18 */
    uint32_t option;               /* +0x20 */
    uint32_t max_text_length;      /* +0x24 */
    uint64_t input_text_buffer;    /* +0x28 */
    float    posx;                 /* +0x30 */
    float    posy;                 /* +0x34 */
    uint32_t horizontal_alignment; /* +0x38 */
    uint32_t vertical_alignment;   /* +0x3C */
    uint64_t placeholder;          /* +0x40 */
    uint64_t title;                /* +0x48 */
    uint8_t  reserved[16];         /* +0x50..+0x5F */
};

_Static_assert(sizeof(struct cash_ime_param) == 96, "cash_ime_param must be 96 bytes");
_Static_assert(offsetof(struct cash_ime_param, user_id) == 0x00, "offset user_id");
_Static_assert(offsetof(struct cash_ime_param, type) == 0x04, "offset type");
_Static_assert(offsetof(struct cash_ime_param, supported_languages) == 0x08, "offset supported_languages");
_Static_assert(offsetof(struct cash_ime_param, enter_label) == 0x10, "offset enter_label");
_Static_assert(offsetof(struct cash_ime_param, input_method) == 0x14, "offset input_method");
_Static_assert(offsetof(struct cash_ime_param, filter) == 0x18, "offset filter");
_Static_assert(offsetof(struct cash_ime_param, option) == 0x20, "offset option");
_Static_assert(offsetof(struct cash_ime_param, max_text_length) == 0x24, "offset max_text_length");
_Static_assert(offsetof(struct cash_ime_param, input_text_buffer) == 0x28, "offset input_text_buffer");
_Static_assert(offsetof(struct cash_ime_param, posx) == 0x30, "offset posx");
_Static_assert(offsetof(struct cash_ime_param, posy) == 0x34, "offset posy");
_Static_assert(offsetof(struct cash_ime_param, horizontal_alignment) == 0x38, "offset horizontal_alignment");
_Static_assert(offsetof(struct cash_ime_param, vertical_alignment) == 0x3C, "offset vertical_alignment");
_Static_assert(offsetof(struct cash_ime_param, placeholder) == 0x40, "offset placeholder");
_Static_assert(offsetof(struct cash_ime_param, title) == 0x48, "offset title");
_Static_assert(offsetof(struct cash_ime_param, reserved) == 0x50, "offset reserved");

struct cash_ime_result {
    uint32_t endstatus;
    uint8_t  reserved[12];
};

_Static_assert(sizeof(struct cash_ime_result) == 16, "cash_ime_result must be 16 bytes");

/* Remote game-heap block allocated once per process via malloc(4096). */
struct cash_ime_mem {
    struct cash_ime_param  param;
    struct cash_ime_result result;
    int32_t  user_id;
    uint32_t pad0;
    uint16_t input_buf[32];
    uint16_t title_buf[64];
    uint16_t placeholder_buf[32];
};

_Static_assert(sizeof(struct cash_ime_mem) <= 4096, "cash_ime_mem must fit in 4096B");

static inline size_t cash_utf16_from_ascii(uint16_t *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return 0;
    size_t i = 0;
    if (src) {
        while (src[i] && i + 1 < cap) {
            dst[i] = (uint16_t)(unsigned char)src[i];
            i++;
        }
    }
    dst[i] = 0;
    return i;
}

static inline size_t cash_utf16_to_ascii(char *dst, size_t cap, const uint16_t *src, size_t max_in) {
    if (!dst || cap == 0) return 0;
    size_t out = 0;
    if (src) {
        for (size_t i = 0; i < max_in && src[i] != 0 && out + 1 < cap; i++) {
            uint16_t ch = src[i];
            dst[out++] = (ch >= 0x20u && ch <= 0x7Eu) ? (char)ch : '?';
        }
    }
    dst[out] = 0;
    return out;
}

/* Parses a UTF-16 numeric input buffer (allowing spaces, commas, and '$') and clamps to [min_v, max_v].
   Returns 1 on valid numeric input, 0 if empty or containing invalid characters. */
static inline int cash_ime_parse_amount(const uint16_t *utf16, size_t max_chars,
                                        int32_t min_v, int32_t max_v, int32_t *out_amt) {
    if (!utf16 || !out_amt || max_v < min_v) return 0;

    int64_t val = 0;
    int digits = 0;
    for (size_t i = 0; i < max_chars && utf16[i] != 0; i++) {
        uint16_t ch = utf16[i];
        if (ch >= (uint16_t)'0' && ch <= (uint16_t)'9') {
            int64_t d = (int64_t)(ch - (uint16_t)'0');
            if (val < 1000000000LL)
                val = val * 10LL + d;
            digits++;
        } else if (ch == (uint16_t)' ' || ch == (uint16_t)',' || ch == (uint16_t)'$') {
            continue;
        } else {
            return 0;
        }
    }

    if (digits == 0) return 0;
    if (val < (int64_t)min_v) val = (int64_t)min_v;
    if (val > (int64_t)max_v) val = (int64_t)max_v;
    *out_amt = (int32_t)val;
    return 1;
}

static inline void cash_ime_build_param(struct cash_ime_mem *mem, uint64_t remote_base,
                                        int32_t user_id, enum cash_screen_kind kind,
                                        int mode, int32_t min_v, int32_t max_v) {
    if (!mem) return;
    memset(mem, 0, sizeof *mem);
    mem->user_id = user_id;

    char lo_s[24], hi_s[24], title_s[64], ph_s[32];
    if (kind == SCREEN_STASH) {
        snprintf(title_s, sizeof title_s, "Stash %s", mode == 2 ? "Deposit" : "Withdraw");
        snprintf(ph_s, sizeof ph_s, "Enter amount");
    } else {
        cash_fmt_usd(lo_s, sizeof lo_s, min_v);
        cash_fmt_usd(hi_s, sizeof hi_s, max_v);
        snprintf(title_s, sizeof title_s, "ATM %s (%s - %s)",
                 mode == 2 ? "Deposit" : "Withdraw", lo_s, hi_s);
        snprintf(ph_s, sizeof ph_s, "%d - %d", (int)min_v, (int)max_v);
    }

    cash_utf16_from_ascii(mem->title_buf, sizeof mem->title_buf / sizeof mem->title_buf[0], title_s);
    cash_utf16_from_ascii(mem->placeholder_buf, sizeof mem->placeholder_buf / sizeof mem->placeholder_buf[0], ph_s);

    mem->param.user_id              = user_id;
    mem->param.type                 = CASH_IME_TYPE_NUMBER;
    mem->param.supported_languages  = 0;
    mem->param.enter_label          = 0;
    mem->param.input_method         = 0;
    mem->param.filter               = 0;
    mem->param.option               = 0;
    mem->param.max_text_length      = CASH_IME_MAX_DIGITS;
    mem->param.input_text_buffer    = remote_base + offsetof(struct cash_ime_mem, input_buf);
    mem->param.posx                 = 960.0f;
    mem->param.posy                 = 540.0f;
    mem->param.horizontal_alignment = CASH_IME_ALIGN_CENTER;
    mem->param.vertical_alignment   = CASH_IME_ALIGN_CENTER;
    mem->param.placeholder          = remote_base + offsetof(struct cash_ime_mem, placeholder_buf);
    mem->param.title                = remote_base + offsetof(struct cash_ime_mem, title_buf);
}

static inline void cash_ime_build_atm_param(struct cash_ime_mem *mem, uint64_t remote_base,
                                            int32_t user_id, int atm_mode,
                                            int32_t min_v, int32_t max_v) {
    cash_ime_build_param(mem, remote_base, user_id, SCREEN_ATM, atm_mode, min_v, max_v);
}

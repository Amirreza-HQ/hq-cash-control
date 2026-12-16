#pragma once

#include <stddef.h>
#include <stdint.h>

#define CASH_GAME_BASE    0x400000ULL
#define CASH_CTRL_RVA     0xE7C5C00ULL   /* 128B in verified-zero gap between fm_bridge (0xE7C5800) & mvfg reg_shared (0xE7C6000) */
#define CASH_PROMPT_BM_CAP          160u
#define CASH_PROMPT_ADJ_CAP         256u
#define CASH_PROMPT_CAP             224u
#define CASH_PROMPT_BM_K_RVA        0xE7C5880ULL  /* 0x880..0x920 */
#define CASH_PROMPT_BM_M_RVA        0xE7C5920ULL  /* 0x920..0x9C0 */
#define CASH_PROMPT_BM_DM_RVA       0xE7C59C0ULL  /* 0x9C0..0xA60 */
#define CASH_PROMPT_BM_ALL_RVA      0xE7C5A60ULL  /* 0xA60..0xB00 */
#define CASH_PROMPT_ADJ_RVA         0xE7C5B00ULL  /* 0xB00..0xC00 */
#define CASH_PROMPT_ATM_W_RVA       0xE7C5C80ULL  /* 0xC80..0xD60 */
#define CASH_PROMPT_ATM_D_RVA       0xE7C5D60ULL  /* 0xD60..0xE40 */
#define CASH_PROMPT_STASH_MIN_W_RVA 0xE7C5E40ULL  /* 0xE40..0xF20 */
#define CASH_PROMPT_STASH_MIN_G_RVA 0xE7C5F20ULL  /* 0xF20..0x1000 */
#define CASH_PAD_GOT_RVA  0xA3EA780ULL
#define CASH_MAGIC        0x48534143u   /* "CASH" little-endian */

#define BTN_UP            0x0010u
#define BTN_RIGHT         0x0020u
#define BTN_DOWN          0x0040u
#define BTN_LEFT          0x0080u
#define BTN_L2            0x0100u
#define BTN_R2            0x0200u
#define BTN_L1            0x0400u
#define BTN_R1            0x0800u
#define BTN_MASK_DEFAULT  (BTN_LEFT | BTN_RIGHT | BTN_L1 | BTN_R1 | BTN_L2 | BTN_R2)
#define BTN_MASK_STASH    (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN | BTN_L2 | BTN_R2)

/* Shared 128-byte IPC block in unused game .bss, shared between pad_hook.S and the daemon. */
struct cash_ctrl {
    uint32_t magic;           /* +0x00: CASH_MAGIC once initialized */
    uint32_t active;          /* +0x04: non-zero when an ATM or BuckMe picker is open */
    uint64_t orig_pad;        /* +0x08: original scePadReadState address */
    uint32_t cave_rva;        /* +0x10: RVA where pad_hook.S was placed */
    uint32_t mask_buttons;    /* +0x14: button bits suppressed from the game while active */
    uint32_t raw_buttons;     /* +0x18: latest raw buttons read on primary_handle */
    uint32_t raw_seq;         /* +0x1C: incremented on every primary_handle read */
    uint8_t  raw_l2;          /* +0x20: latest analog L2 byte (0..255) */
    uint8_t  raw_r2;          /* +0x21: latest analog R2 byte (0..255) */
    uint8_t  mask_lstick;     /* +0x22: non-zero to center d[4] (left stick X) while active */
    uint8_t  pad0;            /* +0x23 */
    int32_t  primary_handle;  /* +0x24: handle currently driving UI, or -1 */
    uint32_t inject_btn;      /* +0x28: button bit injected during a 1-frame pulse */
    uint32_t pulse_req;       /* +0x2C: incremented by daemon to trigger a pulse */
    uint32_t pulse_ack;       /* +0x30: copied from pulse_req by hook when latched */
    uint32_t pulse_left;      /* +0x34: remaining reads to hold inject_btn */
    uint32_t pulse_reads;     /* +0x38: reads per pulse (default 1) */
    uint32_t pad1;            /* +0x3C */
    uint64_t total_calls;     /* +0x40: total intercepted scePadReadState calls */
    uint64_t total_pulses;    /* +0x48: total injected pulse frames */
    uint32_t reserved[12];    /* +0x50..+0x7F */
};

_Static_assert(sizeof(struct cash_ctrl) == 128, "struct cash_ctrl must be 128 bytes");
_Static_assert(offsetof(struct cash_ctrl, magic) == 0x00, "offset magic");
_Static_assert(offsetof(struct cash_ctrl, active) == 0x04, "offset active");
_Static_assert(offsetof(struct cash_ctrl, orig_pad) == 0x08, "offset orig_pad");
_Static_assert(offsetof(struct cash_ctrl, cave_rva) == 0x10, "offset cave_rva");
_Static_assert(offsetof(struct cash_ctrl, mask_buttons) == 0x14, "offset mask_buttons");
_Static_assert(offsetof(struct cash_ctrl, raw_buttons) == 0x18, "offset raw_buttons");
_Static_assert(offsetof(struct cash_ctrl, raw_seq) == 0x1C, "offset raw_seq");
_Static_assert(offsetof(struct cash_ctrl, raw_l2) == 0x20, "offset raw_l2");
_Static_assert(offsetof(struct cash_ctrl, raw_r2) == 0x21, "offset raw_r2");
_Static_assert(offsetof(struct cash_ctrl, mask_lstick) == 0x22, "offset mask_lstick");
_Static_assert(offsetof(struct cash_ctrl, primary_handle) == 0x24, "offset primary_handle");
_Static_assert(offsetof(struct cash_ctrl, inject_btn) == 0x28, "offset inject_btn");
_Static_assert(offsetof(struct cash_ctrl, pulse_req) == 0x2C, "offset pulse_req");
_Static_assert(offsetof(struct cash_ctrl, pulse_ack) == 0x30, "offset pulse_ack");
_Static_assert(offsetof(struct cash_ctrl, pulse_left) == 0x34, "offset pulse_left");
_Static_assert(offsetof(struct cash_ctrl, pulse_reads) == 0x38, "offset pulse_reads");
_Static_assert(offsetof(struct cash_ctrl, total_calls) == 0x40, "offset total_calls");
_Static_assert(offsetof(struct cash_ctrl, total_pulses) == 0x48, "offset total_pulses");

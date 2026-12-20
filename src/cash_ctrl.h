#pragma once

#include <stddef.h>
#include <stdint.h>

#define CASH_GAME_BASE    0x400000ULL
#define CASH_CTRL_RVA     0xE7C5C00ULL   /* Legacy v1.1.2 .bss slot (kept for unit test/migration reference) */
#define CASH_PROMPT_BM_CAP          160u
#define CASH_PROMPT_ADJ_CAP         256u
#define CASH_PROMPT_ATM_CAP         272u
#define CASH_PROMPT_STASH_CAP       176u
#define CASH_PROMPT_CAP             CASH_PROMPT_ATM_CAP
#define CASH_PROMPT_BM_K_RVA        0xE7C5880ULL  /* Legacy 0x880..0x920 */
#define CASH_PROMPT_BM_M_RVA        0xE7C5920ULL  /* Legacy 0x920..0x9C0 */
#define CASH_PROMPT_BM_DM_RVA       0xE7C59C0ULL  /* Legacy 0x9C0..0xA60 */
#define CASH_PROMPT_BM_ALL_RVA      0xE7C5A60ULL  /* Legacy 0xA60..0xB00 */
#define CASH_PROMPT_ADJ_RVA         0xE7C5B00ULL  /* Legacy 0xB00..0xC00 */
#define CASH_PROMPT_ATM_W_RVA       0xE7C5C80ULL  /* Legacy 0xC80..0xD90 */
#define CASH_PROMPT_ATM_D_RVA       0xE7C5D90ULL  /* Legacy 0xD90..0xEA0 */
#define CASH_PROMPT_STASH_MIN_W_RVA 0xE7C5EA0ULL  /* Legacy 0xEA0..0xF50 */
#define CASH_PROMPT_STASH_MIN_G_RVA 0xE7C5F50ULL  /* Legacy 0xF50..0x1000 */

/* Dedicated 64 KiB RWX own-block layout (zero permanent bytes in eboot .text or .bss). */
#define CASH_OWN_SZ                 0x10000ULL
#define CASH_OWN_CTRL_OFF           0x0000ULL  /* 128B struct cash_ctrl */
#define CASH_OWN_PAD_OFF            0x0100ULL  /* pad_hook.S (300B) */
#define CASH_OWN_SYSUI_OFF          0x0400ULL  /* sysui_hook.S (51B) */
#define CASH_OWN_EXEC_OFF           0x0500ULL  /* 6B exec-verify stub, zeroed after test */
#define CASH_OWN_PROMPT_BM_K_OFF        0x0800ULL  /* +0x0800..+0x08A0 (160B) */
#define CASH_OWN_PROMPT_BM_M_OFF        0x08A0ULL  /* +0x08A0..+0x0940 (160B) */
#define CASH_OWN_PROMPT_BM_DM_OFF       0x0940ULL  /* +0x0940..+0x09E0 (160B) */
#define CASH_OWN_PROMPT_BM_ALL_OFF      0x09E0ULL  /* +0x09E0..+0x0A80 (160B) */
#define CASH_OWN_PROMPT_ADJ_OFF         0x0A80ULL  /* +0x0A80..+0x0B80 (256B) */
#define CASH_OWN_PROMPT_ATM_W_OFF       0x0B80ULL  /* +0x0B80..+0x0C90 (272B) */
#define CASH_OWN_PROMPT_ATM_D_OFF       0x0C90ULL  /* +0x0C90..+0x0DA0 (272B) */
#define CASH_OWN_PROMPT_STASH_MIN_W_OFF 0x0DA0ULL  /* +0x0DA0..+0x0E50 (176B) */
#define CASH_OWN_PROMPT_STASH_MIN_G_OFF 0x0E50ULL  /* +0x0E50..+0x0F00 (176B) */
#define CASH_OWN_PROMPT_END_OFF         0x2000ULL

/* Temporary .bss scratch ranges for one-shot own_loader (clear of fgng 0xE7C5C00/0xE7C7000/0xE7C7800). */
#define CASH_TMP_BSS_LO             0xE7C5000ULL
#define CASH_TMP_BSS_HI             0xE7C5800ULL
#define CASH_TMP_BSS_WIDE_LO        0xE7C7E00ULL
#define CASH_TMP_BSS_WIDE_HI        0xE7C8800ULL
#define CASH_PAD_GOT_RVA  0xA3EA780ULL
#define CASH_GOT_SCAN_RVA 0xA3E9000ULL
#define CASH_GOT_SCAN_LEN 0x3000u
#define CASH_MAGIC        0x48534143u   /* "CASH" little-endian */

#define BTN_UP            0x0010u
#define BTN_RIGHT         0x0020u
#define BTN_DOWN          0x0040u
#define BTN_LEFT          0x0080u
#define BTN_L2            0x0100u
#define BTN_R2            0x0200u
#define BTN_L1            0x0400u
#define BTN_R1            0x0800u
#define BTN_TRIANGLE      0x1000u
#define BTN_CIRCLE        0x2000u
#define BTN_CROSS         0x4000u
#define BTN_SQUARE        0x8000u
#define BTN_MASK_DEFAULT      (BTN_LEFT | BTN_RIGHT | BTN_L1 | BTN_R1 | BTN_L2 | BTN_R2)
#define BTN_MASK_ATM          (BTN_MASK_DEFAULT | BTN_TRIANGLE)
#define BTN_MASK_STASH        (BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN | BTN_L2 | BTN_R2)
#define BTN_MASK_STASH_KEYPAD (BTN_MASK_STASH | BTN_TRIANGLE)
#define BTN_MASK_ALL          0x7FFFFFFFu
#define BTN_MASK_ALL_CLEAR    0xFFFFFFFFu

#define CASH_RPC_IDLE     0u
#define CASH_RPC_REQ      1u
#define CASH_RPC_BUSY     2u
#define CASH_RPC_DONE     3u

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
    uint32_t sysui_got_rva;   /* +0x3C: RVA of sceSystemServiceGetStatus GOT slot */
    uint64_t total_calls;     /* +0x40: total intercepted scePadReadState calls */
    uint64_t total_pulses;    /* +0x48: total injected pulse frames */
    uint64_t rpc_fn;          /* +0x50: in-game function pointer for single-call RPC */
    uint64_t rpc_arg0;        /* +0x58: first argument (%rdi) */
    uint64_t rpc_arg1;        /* +0x60: second argument (%rsi) */
    int64_t  rpc_ret;         /* +0x68: return value (%rax) */
    uint32_t rpc_state;       /* +0x70: 0=idle, 1=req, 2=busy, 3=done */
    uint32_t clear_sysui;     /* +0x74: non-zero only during post-IME apply window */
    uint64_t orig_sysui;      /* +0x78: original sceSystemServiceGetStatus address */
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
_Static_assert(offsetof(struct cash_ctrl, sysui_got_rva) == 0x3C, "offset sysui_got_rva");
_Static_assert(offsetof(struct cash_ctrl, total_calls) == 0x40, "offset total_calls");
_Static_assert(offsetof(struct cash_ctrl, total_pulses) == 0x48, "offset total_pulses");
_Static_assert(offsetof(struct cash_ctrl, rpc_fn) == 0x50, "offset rpc_fn");
_Static_assert(offsetof(struct cash_ctrl, rpc_arg0) == 0x58, "offset rpc_arg0");
_Static_assert(offsetof(struct cash_ctrl, rpc_arg1) == 0x60, "offset rpc_arg1");
_Static_assert(offsetof(struct cash_ctrl, rpc_ret) == 0x68, "offset rpc_ret");
_Static_assert(offsetof(struct cash_ctrl, rpc_state) == 0x70, "offset rpc_state");
_Static_assert(offsetof(struct cash_ctrl, clear_sysui) == 0x74, "offset clear_sysui");
_Static_assert(offsetof(struct cash_ctrl, orig_sysui) == 0x78, "offset orig_sysui");

/* One-shot mmap / exec-test request block used temporarily by own_loader.S. */
struct cash_own_req {
    uint64_t orig_pad;    /* +0x00 */
    uint64_t fn_call;     /* +0x08 */
    uint64_t map_addr;    /* +0x10 */
    uint64_t map_res;     /* +0x18 */
    uint32_t req;         /* +0x20: 1=asked, 3=running, 2=done */
    uint32_t prot;        /* +0x24 */
    uint32_t map_sz;      /* +0x28 */
    uint32_t map_flags;   /* +0x2C */
    uint64_t reserved[2]; /* +0x30..+0x40 */
};

_Static_assert(sizeof(struct cash_own_req) == 64, "struct cash_own_req must be 64 bytes");
_Static_assert(offsetof(struct cash_own_req, orig_pad) == 0x00, "own_req orig_pad");
_Static_assert(offsetof(struct cash_own_req, fn_call) == 0x08, "own_req fn_call");
_Static_assert(offsetof(struct cash_own_req, map_addr) == 0x10, "own_req map_addr");
_Static_assert(offsetof(struct cash_own_req, map_res) == 0x18, "own_req map_res");
_Static_assert(offsetof(struct cash_own_req, req) == 0x20, "own_req req");
_Static_assert(offsetof(struct cash_own_req, prot) == 0x24, "own_req prot");
_Static_assert(offsetof(struct cash_own_req, map_sz) == 0x28, "own_req map_sz");
_Static_assert(offsetof(struct cash_own_req, map_flags) == 0x2C, "own_req map_flags");

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "cash_ctrl.h"
#include "cave_find.h"
#include "pad_hook_cave.h"
#include "sysui_hook_cave.h"

struct fake_pad_state {
    int32_t  rc;
    uint32_t buttons;
    uint8_t  lx;
    uint8_t  ly;
    uint8_t  rx;
    uint8_t  ry;
    uint8_t  l2;
    uint8_t  r2;
    int32_t  last_handle;
    int      null_data;
};

static struct fake_pad_state g_pad;

static int32_t fake_orig_pad(int32_t handle, uint8_t *data) {
    g_pad.last_handle = handle;
    if (g_pad.rc != 0) return g_pad.rc;
    if (!data || g_pad.null_data) return 0;
    memset(data, 0, 64);
    memcpy(data, &g_pad.buttons, 4);
    data[4] = g_pad.lx;
    data[5] = g_pad.ly;
    data[6] = g_pad.rx;
    data[7] = g_pad.ry;
    data[8] = g_pad.l2;
    data[9] = g_pad.r2;
    return 0;
}

static int64_t fake_rpc_sum(uint64_t a, uint64_t b) {
    return (int64_t)(a * 3ULL + b);
}

static int32_t g_sysui_rc = 0;

static int32_t fake_orig_sysui(uint8_t *st) {
    if (g_sysui_rc != 0) return g_sysui_rc;
    if (st) {
        st[0] = 0x11; st[1] = 0x22; st[2] = 0x33; st[3] = 0x44;
        st[4] = 1;    /* is_system_ui_overlaid = 1 */
        st[5] = 0x55; st[6] = 0x66; st[7] = 0x77;
    }
    return 0;
}

typedef int32_t (*pad_hook_fn)(int32_t handle, uint8_t *data);
typedef int32_t (*sysui_hook_fn)(uint8_t *status);

int main(void) {
    unsigned char *page = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                               MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(page != MAP_FAILED);

    unsigned char *cave_mem = page;
    struct cash_ctrl *ctrl = (struct cash_ctrl *)(page + 1024);
    memset(ctrl, 0, sizeof *ctrl);
    ctrl->magic          = CASH_MAGIC;
    ctrl->active         = 0;
    ctrl->orig_pad       = (uint64_t)(uintptr_t)&fake_orig_pad;
    ctrl->mask_buttons   = BTN_MASK_DEFAULT;
    ctrl->mask_lstick    = 1;
    ctrl->primary_handle = -1;
    ctrl->pulse_reads    = 1;

    assert(cash_patch_cave(cave_mem, PAD_HOOK_CAVE, PAD_HOOK_LEN,
                           PAD_HOOK_REL_OFF, PAD_HOOK_REL_ADDEND,
                           (uint64_t)(uintptr_t)cave_mem,
                           (uint64_t)(uintptr_t)ctrl) == 1);

    pad_hook_fn hook = (pad_hook_fn)(uintptr_t)cave_mem;
    uint8_t buf[64];

    /* 1. active == 0: pass everything through untouched */
    memset(&g_pad, 0, sizeof g_pad);
    g_pad.buttons = BTN_R1 | BTN_LEFT | 0x4000u; /* R1 + Left + Cross */
    g_pad.lx = 220;
    g_pad.l2 = 180;
    g_pad.r2 = 210;
    assert(hook(0x10001, buf) == 0);
    assert(ctrl->total_calls == 1);
    uint32_t out_btn = 0;
    memcpy(&out_btn, buf, 4);
    assert(out_btn == g_pad.buttons);
    assert(buf[4] == 220 && buf[8] == 180 && buf[9] == 210);

    /* 2. active == 1: mask D-pad L/R, L1/R1, L2/R2 + left stick X; keep Cross + bit 31 */
    ctrl->active = 1;
    g_pad.buttons = 0x80004000u | BTN_R1 | BTN_L2 | BTN_RIGHT | BTN_UP;
    g_pad.lx = 240;
    g_pad.l2 = 200;
    g_pad.r2 = 0;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == (0x80004000u | BTN_UP));
    assert(buf[4] == 0x80 && buf[8] == 0 && buf[9] == 0);
    assert(ctrl->primary_handle == 0x10001);
    assert(ctrl->raw_buttons == (0x4000u | BTN_R1 | BTN_L2 | BTN_RIGHT | BTN_UP));
    assert(ctrl->raw_l2 == 200 && ctrl->raw_r2 == 0);

    /* 3. Secondary idle handle must NOT overwrite raw_buttons or steal pulses */
    ctrl->inject_btn = BTN_RIGHT;
    ctrl->pulse_req = 1;
    g_pad.buttons = 0;
    g_pad.lx = 128;
    g_pad.l2 = 0;
    assert(hook(0x20002, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == 0);
    assert(ctrl->primary_handle == 0x10001);
    assert(ctrl->raw_buttons == (0x4000u | BTN_R1 | BTN_L2 | BTN_RIGHT | BTN_UP));
    assert(ctrl->pulse_ack == 0 && ctrl->total_pulses == 0);

    /* 4. Primary handle receives 1-frame BTN_RIGHT pulse, then drops back to 0 */
    g_pad.buttons = BTN_R1;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == BTN_RIGHT);
    assert(ctrl->pulse_ack == 1 && ctrl->pulse_left == 0 && ctrl->total_pulses == 1);

    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == 0);
    assert(ctrl->total_pulses == 1);

    /* 5. Non-zero rc and NULL data pass cleanly without crashing */
    assert(hook(0x10001, NULL) == 0);
    g_pad.rc = -5;
    assert(hook(0x10001, buf) == -5);

    /* 6. Single-call RPC works while active == 0 and active == 1, preserving orig_pad rc */
    ctrl->active = 0;
    ctrl->rpc_fn = (uint64_t)(uintptr_t)&fake_rpc_sum;
    ctrl->rpc_arg0 = 10;
    ctrl->rpc_arg1 = 7;
    ctrl->rpc_ret = 0;
    ctrl->rpc_state = CASH_RPC_REQ;
    assert(hook(0x10001, buf) == -5);
    assert(ctrl->rpc_state == CASH_RPC_DONE && ctrl->rpc_ret == 37);

    g_pad.rc = 0;
    ctrl->active = 1;
    ctrl->rpc_fn = (uint64_t)(uintptr_t)&fake_rpc_sum;
    ctrl->rpc_arg0 = 100;
    ctrl->rpc_arg1 = 23;
    ctrl->rpc_ret = 0;
    ctrl->rpc_state = CASH_RPC_REQ;
    assert(hook(0x10001, buf) == 0);
    assert(ctrl->rpc_state == CASH_RPC_DONE && ctrl->rpc_ret == 323);

    /* Null rpc_fn safely transitions 1 -> 3 */
    ctrl->rpc_fn = 0;
    ctrl->rpc_state = CASH_RPC_REQ;
    assert(hook(0x10001, buf) == 0);
    assert(ctrl->rpc_state == CASH_RPC_DONE);

    /* 7. BTN_MASK_ATM masks Triangle while capturing it; BTN_MASK_ALL still injects pulses */
    ctrl->mask_buttons = BTN_MASK_ATM;
    g_pad.buttons = BTN_TRIANGLE | BTN_CROSS | BTN_R1;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == BTN_CROSS);
    assert((ctrl->raw_buttons & BTN_TRIANGLE) != 0);

    ctrl->mask_buttons = BTN_MASK_ALL;
    ctrl->inject_btn = BTN_RIGHT;
    ctrl->pulse_req++;
    g_pad.buttons = BTN_TRIANGLE | BTN_CROSS | BTN_CIRCLE;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == BTN_RIGHT);

    /* 8. SCE_PAD_INTERCEPTED (0x80000000) is preserved normally, cleared only on synthetic pulse */
    ctrl->mask_buttons = BTN_MASK_ALL;
    g_pad.buttons = 0x80000000u | BTN_CIRCLE;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == 0x80000000u);

    ctrl->inject_btn = BTN_RIGHT;
    ctrl->pulse_req++;
    g_pad.buttons = 0x80000000u | BTN_CIRCLE;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == BTN_RIGHT);

    /* 9. BTN_MASK_ALL_CLEAR (0xFFFFFFFF) clears 0x80000000 on every read and injects BTN_RIGHT on pulse */
    ctrl->mask_buttons = BTN_MASK_ALL_CLEAR;
    g_pad.buttons = 0x80000000u | BTN_CIRCLE;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == 0u);

    ctrl->inject_btn = BTN_RIGHT;
    ctrl->pulse_req++;
    assert(hook(0x10001, buf) == 0);
    memcpy(&out_btn, buf, 4);
    assert(out_btn == BTN_RIGHT);

    /* 10. sysui_hook clears is_system_ui_overlaid (byte 4) only when clear_sysui != 0 */
    unsigned char *sys_mem = page + 2048;
    ctrl->orig_sysui = (uint64_t)(uintptr_t)&fake_orig_sysui;
    ctrl->clear_sysui = 0;
    assert(cash_patch_cave(sys_mem, SYSUI_HOOK_CAVE, SYSUI_HOOK_LEN,
                           SYSUI_HOOK_REL_OFF, SYSUI_HOOK_REL_ADDEND,
                           (uint64_t)(uintptr_t)sys_mem,
                           (uint64_t)(uintptr_t)ctrl) == 1);
    sysui_hook_fn sysui = (sysui_hook_fn)(uintptr_t)sys_mem;

    uint8_t st[16];
    memset(st, 0, sizeof st);
    g_sysui_rc = 0;
    assert(sysui(st) == 0);
    assert(st[4] == 1 && st[0] == 0x11 && st[5] == 0x55);

    ctrl->clear_sysui = 1;
    memset(st, 0, sizeof st);
    assert(sysui(st) == 0);
    assert(st[4] == 0 && st[0] == 0x11 && st[3] == 0x44 && st[5] == 0x55 && st[7] == 0x77);

    assert(sysui(NULL) == 0);
    g_sysui_rc = -2;
    assert(sysui(st) == -2);

    munmap(page, 4096);
    printf("pad_hook ok (%u + %u bytes caves)\n", PAD_HOOK_LEN, SYSUI_HOOK_LEN);
    return 0;
}

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "cave_find.h"
#include "cash_ctrl.h"

struct mock_cave_ctx {
    uint64_t expected_cave;
};

static int mock_cave_matches(uint64_t cave_addr, void *ctx) {
    const struct mock_cave_ctx *m = (const struct mock_cave_ctx *)ctx;
    return m && m->expected_cave != 0 && cave_addr == m->expected_cave;
}

int main(void) {
    unsigned char area[CASH_CA_SPAN];
    memset(area, 0, sizeof area);

    /* Clean area picks preferred RVA */
    uint64_t rva = cash_find_free_cave(area, 128, CASH_CA_PREF_RVA, 16);
    assert(rva == CASH_CA_PREF_RVA);

    /* Simulate other mods occupying CASH_CA_PREF_RVA and some earlier slots */
    memset(area + (CASH_CA_PREF_RVA - CASH_CA_LO), 0xCC, 256);
    rva = cash_find_free_cave(area, 128, CASH_CA_PREF_RVA, 16);
    assert(rva >= CASH_CA_LO && rva + 128 <= CASH_CA_HI);
    assert((rva & 0xFULL) == 0);

    /* Verify foreign margin constraint */
    size_t off = (size_t)(rva - CASH_CA_LO);
    for (size_t i = off; i < off + 128; i++) assert(area[i] == 0);
    for (size_t i = (off > 16 ? off - 16 : 0); i < off; i++) assert(area[i] == 0);

    /* Full area returns 0 */
    memset(area, 0x90, sizeof area);
    assert(cash_find_free_cave(area, 64, 0, 8) == 0);

    /* RIP-relative patch & verification */
    static const unsigned char tmpl[16] = {
        0x53, 0x4C, 0x8D, 0x2D, 0x00, 0x00, 0x00, 0x00, 0x48, 0x89, 0xC0, 0x5B, 0xC3, 0x90, 0x90, 0x90
    };
    unsigned char dst[16];
    uint64_t cave_addr = 0x0000000009369C00ULL;
    uint64_t ctrl_addr = 0x000000000EBC5C00ULL;
    assert(cash_patch_cave(dst, tmpl, sizeof tmpl, 4, -4, cave_addr, ctrl_addr) == 1);

    int32_t disp = 0;
    memcpy(&disp, dst + 4, 4);
    assert((int64_t)(cave_addr + 4 + 4) + (int64_t)disp == (int64_t)ctrl_addr);
    assert(cash_cave_matches(dst, tmpl, sizeof tmpl, 4, -4, cave_addr, ctrl_addr) == 1);

    dst[4] ^= 1;
    assert(cash_cave_matches(dst, tmpl, sizeof tmpl, 4, -4, cave_addr, ctrl_addr) == 0);

    /* sysui GOT slot regression tests */
    static uint64_t got[CASH_GOT_SCAN_LEN / 8u];
    const size_t got_cnt = sizeof got / sizeof got[0];
    const uint64_t orig_sysui = 0x800DD0640ULL;
    const uint64_t foreign_slot_rva = 0xA3E9198ULL;
    const uint64_t sysui_slot_rva = 0xA3EA868ULL;
    const uint64_t foreign_cave = CASH_GAME_BASE + CASH_CA_LO + 0x100ULL;
    const uint64_t pad_cave = CASH_GAME_BASE + CASH_CA_PREF_RVA;
    const uint64_t sysui_cave = CASH_GAME_BASE + CASH_CA_HI - 0x40ULL;
    const size_t idx_foreign = (size_t)((foreign_slot_rva - CASH_GOT_SCAN_RVA) / 8ULL);
    const size_t idx_pad = (size_t)((CASH_PAD_GOT_RVA - CASH_GOT_SCAN_RVA) / 8ULL);
    const size_t idx_sysui = (size_t)((sysui_slot_rva - CASH_GOT_SCAN_RVA) / 8ULL);

    /* Case 1: Fresh install skips earlier foreign cave & pad_hook and picks orig_sysui */
    memset(got, 0, sizeof got);
    got[idx_foreign] = foreign_cave;
    got[idx_pad] = pad_cave;
    got[idx_sysui] = orig_sysui;
    struct mock_cave_ctx mctx = { sysui_cave };
    uint64_t out_rva = 0, out_cave = 0;
    assert(cash_sysui_find_got(got, got_cnt, CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
                               orig_sysui, 0, 0, 51, mock_cave_matches, &mctx,
                               &out_rva, &out_cave) == CASH_SYSUI_INSTALL);
    assert(out_rva == sysui_slot_rva);

    /* Case 2: Hot-reload with saved_got_rva == 0 never touches earlier foreign cave when sysui cave matches */
    got[idx_sysui] = sysui_cave;
    out_rva = out_cave = 0;
    assert(cash_sysui_find_got(got, got_cnt, CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
                               orig_sysui, orig_sysui, 0, 51, mock_cave_matches, &mctx,
                               &out_rva, &out_cave) == CASH_SYSUI_REATTACH);
    assert(out_rva == sysui_slot_rva && out_cave == sysui_cave);

    /* Case 3: Hot-reload with saved_got_rva pointing to stale non-matching sysui cave restores only saved slot */
    mctx.expected_cave = 0;
    out_rva = out_cave = 0;
    assert(cash_sysui_find_got(got, got_cnt, CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
                               orig_sysui, orig_sysui, (uint32_t)sysui_slot_rva, 51,
                               mock_cave_matches, &mctx, &out_rva, &out_cave) == CASH_SYSUI_RESTORE);
    assert(out_rva == sysui_slot_rva && out_cave == sysui_cave);

    /* Case 4: Unknown saved_got_rva and only foreign caves present -> refuse to guess */
    out_rva = out_cave = 0;
    assert(cash_sysui_find_got(got, got_cnt, CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
                               orig_sysui, orig_sysui, 0, 51, mock_cave_matches, &mctx,
                               &out_rva, &out_cave) == CASH_SYSUI_NOT_FOUND);

    /* Case 5: Corrupted saved_got_rva == pad_got_rva is ignored and falls back to scan */
    got[idx_sysui] = orig_sysui;
    out_rva = out_cave = 0;
    assert(cash_sysui_find_got(got, got_cnt, CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
                               orig_sysui, orig_sysui, (uint32_t)CASH_PAD_GOT_RVA, 51,
                               mock_cave_matches, &mctx, &out_rva, &out_cave) == CASH_SYSUI_INSTALL);
    assert(out_rva == sysui_slot_rva);

    /* Case 6: Own-block sysui cave reattaches cleanly via cash_sysui_find_got_ex */
    const uint64_t own_sysui = CASH_GAME_BASE + 0xEA00000ULL + CASH_OWN_SYSUI_OFF;
    got[idx_sysui] = own_sysui;
    mctx.expected_cave = own_sysui;
    out_rva = out_cave = 0;
    assert(cash_sysui_find_got_ex(got, got_cnt, CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
                                  own_sysui, orig_sysui, orig_sysui, 0, 51,
                                  mock_cave_matches, &mctx, &out_rva, &out_cave) == CASH_SYSUI_REATTACH);
    assert(out_rva == sysui_slot_rva && out_cave == own_sysui);

    /* Case 7: Stale own-block sysui cave restores only when saved_got_rva matches */
    mctx.expected_cave = 0;
    out_rva = out_cave = 0;
    assert(cash_sysui_find_got_ex(got, got_cnt, CASH_GAME_BASE, CASH_GOT_SCAN_RVA, CASH_PAD_GOT_RVA,
                                  own_sysui, orig_sysui, orig_sysui, (uint32_t)sysui_slot_rva, 51,
                                  mock_cave_matches, &mctx, &out_rva, &out_cave) == CASH_SYSUI_RESTORE);
    assert(out_rva == sysui_slot_rva && out_cave == own_sysui);

    /* cash_is_pad_got_resolved checks */
    assert(cash_is_pad_got_resolved(0ULL) == 0);
    assert(cash_is_pad_got_resolved(0x9367396ULL) == 0);        /* unresolved PLT lazy stub */
    assert(cash_is_pad_got_resolved(0x8009faa60ULL) == 1);      /* libScePad.sprx */
    assert(cash_is_pad_got_resolved(0x20c0e0000ULL) == 1);      /* fgng core */
    assert(cash_is_pad_got_resolved(0x936a9e0ULL) == 1);        /* legacy .text cave */
    assert(cash_is_pad_got_resolved(0xed00000ULL) == 1);        /* HQ Quick Nav own block */
    assert(cash_is_pad_got_resolved(0xee00100ULL) == 1);        /* HQ Cash Control own block */

    printf("cave_find ok\n");
    return 0;
}

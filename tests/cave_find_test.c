#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "cave_find.h"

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
    uint64_t cave_addr = 0x000000000936B800ULL;
    uint64_t ctrl_addr = 0x000000000EBC6000ULL;
    assert(cash_patch_cave(dst, tmpl, sizeof tmpl, 4, -4, cave_addr, ctrl_addr) == 1);

    int32_t disp = 0;
    memcpy(&disp, dst + 4, 4);
    assert((int64_t)(cave_addr + 4 + 4) + (int64_t)disp == (int64_t)ctrl_addr);
    assert(cash_cave_matches(dst, tmpl, sizeof tmpl, 4, -4, cave_addr, ctrl_addr) == 1);

    dst[4] ^= 1;
    assert(cash_cave_matches(dst, tmpl, sizeof tmpl, 4, -4, cave_addr, ctrl_addr) == 0);

    printf("cave_find ok\n");
    return 0;
}

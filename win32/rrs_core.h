/* Road Rash .RRS format core - shared by the app and the self-test.
 *
 * 160 bytes, magic 0xCAFEDEAD at 0x04, cash u32 at 0x10, bike id at 0x0C,
 * name at 0x14 (28 bytes). The 32-bit checksum at 0x00 covers 0x04..0x9F,
 * taken two bytes at a time with the weight counting down from 156:
 *
 *   sum  += a + b
 *   diff += -a + b
 *   w    += n*a + (n-1)*b        (all mod 2^32)
 *   cksum = ((diff << 16) | (sum & 0xFFFF)) ^ w
 *
 * Lifted from career_save_42f000 / career_load_42f110 in road-sdl2-rash and
 * validated against four saves written by the game itself.
 */
#ifndef RRS_CORE_H
#define RRS_CORE_H

#include <stdint.h>

#define RRS_SIZE 160

static inline uint32_t rrs_read32(const uint8_t *b, int o) {
    return (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) |
           ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24);
}

static inline void rrs_write32(uint8_t *b, int o, uint32_t v) {
    b[o] = (uint8_t)(v & 0xFF);
    b[o + 1] = (uint8_t)((v >> 8) & 0xFF);
    b[o + 2] = (uint8_t)((v >> 16) & 0xFF);
    b[o + 3] = (uint8_t)((v >> 24) & 0xFF);
}

static inline uint32_t rrs_checksum(const uint8_t *b) {
    uint32_t sum = 0, diff = 0, w = 0;
    int n = 0x9C, i = 0x04;
    while (n > 0) {
        uint32_t a = b[i], c = b[i + 1];
        sum += a + c;
        w += (uint32_t)n * a + (uint32_t)(n - 1) * c;
        diff -= a;
        diff += c;
        i += 2;
        n -= 2;
    }
    return (((diff << 16) | (sum & 0xFFFFu)) ^ w);
}

#endif /* RRS_CORE_H */

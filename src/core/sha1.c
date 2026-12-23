/*
 * IronNet CLR Interpreter
 * sha1.c - SHA-1 as FIPS 180-4 section 6.1 specifies it, on bytes, so the result does not depend on the host's byte
 * order
 */

#include "sha1.h"
#include <string.h>

#define SHA1_BLOCK_SIZE 64u

static iron_u32 rotate_left(iron_u32 value, unsigned count)
{
    return (value << count) | (value >> (32u - count));
}

/* FIPS 180-4, 6.1.2: processes one 512-bit block into the hash state. */
static void sha1_block(iron_u32 state[5], const iron_u8 block[SHA1_BLOCK_SIZE])
{
    iron_u32 schedule[80];
    iron_u32 a = state[0];
    iron_u32 b = state[1];
    iron_u32 c = state[2];
    iron_u32 d = state[3];
    iron_u32 e = state[4];
    unsigned t;

    for (t = 0; t < 16; t++) {
        schedule[t] = ((iron_u32)block[t * 4] << 24) | ((iron_u32)block[t * 4 + 1] << 16) | ((iron_u32)block[t * 4 + 2] << 8) | (iron_u32)block[t * 4 + 3];
    }
    for (t = 16; t < 80; t++) {
        schedule[t] = rotate_left(schedule[t - 3] ^ schedule[t - 8] ^ schedule[t - 14] ^ schedule[t - 16], 1);
    }
    for (t = 0; t < 80; t++) {
        iron_u32 f;
        iron_u32 k;
        iron_u32 temp;

        if (t < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999u;
        } else if (t < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (t < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        temp = rotate_left(a, 5) + f + e + k + schedule[t];
        e = d;
        d = c;
        c = rotate_left(b, 30);
        b = a;
        a = temp;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

void iron_sha1(const iron_u8 *data, iron_size size, iron_u8 digest[IRON_SHA1_DIGEST_SIZE])
{
    /* FIPS 180-4, 5.3.1: the initial hash value. */
    iron_u32 state[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    iron_u8 tail[SHA1_BLOCK_SIZE * 2];
    iron_size remaining = size;
    iron_size tail_size;
    iron_u64 bit_length = (iron_u64)size * 8u;
    unsigned index;

    for (; remaining >= SHA1_BLOCK_SIZE; remaining -= SHA1_BLOCK_SIZE, data += SHA1_BLOCK_SIZE) {
        sha1_block(state, data);
    }

    /* FIPS 180-4, 5.1.1: a 1 bit, zeros up to 448 bits modulo 512, then the message length in bits, big-endian. */
    memset(tail, 0, sizeof(tail));
    if (remaining != 0) {
        memcpy(tail, data, remaining);
    }
    tail[remaining] = 0x80u;
    tail_size = remaining + 1 + 8 <= SHA1_BLOCK_SIZE ? SHA1_BLOCK_SIZE : SHA1_BLOCK_SIZE * 2;
    for (index = 0; index < 8; index++) {
        tail[tail_size - 1 - index] = (iron_u8)(bit_length >> (index * 8u));
    }
    sha1_block(state, tail);
    if (tail_size > SHA1_BLOCK_SIZE) {
        sha1_block(state, tail + SHA1_BLOCK_SIZE);
    }

    for (index = 0; index < 5; index++) {
        digest[index * 4] = (iron_u8)(state[index] >> 24);
        digest[index * 4 + 1] = (iron_u8)(state[index] >> 16);
        digest[index * 4 + 2] = (iron_u8)(state[index] >> 8);
        digest[index * 4 + 3] = (iron_u8)state[index];
    }
}

#include "sha256.h"

static uint32_t rotr(uint32_t value, unsigned bits) {
    return (value >> bits) | (value << (32U - bits));
}

static void clear_bytes(void *output, size_t size) {
    unsigned char *bytes = output;
    size_t index;
    for (index = 0; index < size; ++index)
        bytes[index] = 0;
}

static void transform(struct bo_sha256 *context,
                      const unsigned char block[64]) {
    static const uint32_t constants[64] = {
        0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,
        0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
        0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,
        0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
        0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,
        0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
        0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,
        0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
        0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,
        0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
        0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,
        0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
        0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,
        0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
        0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,
        0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U,
    };
    uint32_t words[64], a, b, c, d, e, f, g, h;
    unsigned index;
    for (index = 0; index < 16; ++index) {
        unsigned at = index * 4U;
        words[index] = ((uint32_t)block[at] << 24) |
            ((uint32_t)block[at + 1U] << 16) |
            ((uint32_t)block[at + 2U] << 8) | block[at + 3U];
    }
    for (index = 16; index < 64; ++index) {
        uint32_t x = words[index - 15U], y = words[index - 2U];
        words[index] = words[index - 16U] +
            (rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3)) + words[index - 7U] +
            (rotr(y, 17) ^ rotr(y, 19) ^ (y >> 10));
    }
    a=context->state[0]; b=context->state[1]; c=context->state[2];
    d=context->state[3]; e=context->state[4]; f=context->state[5];
    g=context->state[6]; h=context->state[7];
    for (index = 0; index < 64; ++index) {
        uint32_t first = h + (rotr(e,6)^rotr(e,11)^rotr(e,25)) +
            ((e&f)^((~e)&g)) + constants[index] + words[index];
        uint32_t second = (rotr(a,2)^rotr(a,13)^rotr(a,22)) +
            ((a&b)^(a&c)^(b&c));
        h=g; g=f; f=e; e=d+first; d=c; c=b; b=a; a=first+second;
    }
    context->state[0]+=a; context->state[1]+=b; context->state[2]+=c;
    context->state[3]+=d; context->state[4]+=e; context->state[5]+=f;
    context->state[6]+=g; context->state[7]+=h;
}

void bo_sha256_init(struct bo_sha256 *context) {
    static const uint32_t initial[8] = {
        0x6a09e667U,0xbb67ae85U,0x3c6ef372U,0xa54ff53aU,
        0x510e527fU,0x9b05688cU,0x1f83d9abU,0x5be0cd19U,
    };
    unsigned index;
    clear_bytes(context, sizeof(*context));
    for (index = 0; index < 8; ++index)
        context->state[index] = initial[index];
}

void bo_sha256_update(struct bo_sha256 *context,
                      const void *data, size_t size) {
    const unsigned char *input = data;
    size_t index = 0;
    context->bytes += size;
    while (index < size) {
        size_t available = 64U - context->used;
        size_t take = size - index < available ? size - index : available;
        size_t part;
        for (part = 0; part < take; ++part)
            context->block[context->used + part] = input[index + part];
        context->used += take;
        index += take;
        if (context->used == 64U) {
            transform(context, context->block);
            context->used = 0;
        }
    }
}

void bo_sha256_final(struct bo_sha256 *context, unsigned char digest[32]) {
    uint64_t bits = context->bytes * UINT64_C(8);
    unsigned char padding[128];
    size_t padding_size, index;
    clear_bytes(padding, sizeof(padding));
    padding[0] = 0x80;
    padding_size = context->used < 56U ?
        56U - context->used : 120U - context->used;
    bo_sha256_update(context, padding, padding_size);
    for (index = 0; index < 8; ++index)
        padding[index] = (unsigned char)(bits >> (56U - index * 8U));
    bo_sha256_update(context, padding, 8);
    for (index = 0; index < 32; ++index)
        digest[index] = (unsigned char)(context->state[index / 4U] >>
            (24U - (index % 4U) * 8U));
}

#ifndef BOOT_OMARCHY_SHA256_H
#define BOOT_OMARCHY_SHA256_H

#include <stddef.h>
#include <stdint.h>

struct bo_sha256 {
    uint32_t state[8];
    uint64_t bytes;
    unsigned char block[64];
    size_t used;
};

void bo_sha256_init(struct bo_sha256 *context);
void bo_sha256_update(struct bo_sha256 *context, const void *data, size_t size);
void bo_sha256_final(struct bo_sha256 *context, unsigned char digest[32]);

#endif

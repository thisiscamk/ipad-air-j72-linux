#ifndef BOOT_OMARCHY_HANDOFF_MANIFEST_H
#define BOOT_OMARCHY_HANDOFF_MANIFEST_H

#include <stdint.h>

#define BO_HANDOFF_MANIFEST_MAGIC 0x424f484dU /* BOHM */
#define BO_HANDOFF_MANIFEST_VERSION 2U
#define BO_HANDOFF_MANIFEST_BYTES 144U

struct bo_handoff_manifest {
    uint32_t magic;
    uint16_t version;
    uint16_t bytes;
    uint64_t plugin_bytes;
    uint8_t plugin_sha256[32];
    uint64_t asset_manifest_bytes;
    uint8_t asset_manifest_sha256[32];
    uint64_t asset_bytes;
    uint8_t asset_sha256[32];
    uint8_t reserved[16];
};

_Static_assert(sizeof(struct bo_handoff_manifest) == BO_HANDOFF_MANIFEST_BYTES,
    "handoff manifest layout changed");

#endif

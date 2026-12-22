#ifndef BOOT_OMARCHY_BOOT_ASSET_H
#define BOOT_OMARCHY_BOOT_ASSET_H

#include <stddef.h>
#include <stdint.h>

#define BO_BOOT_ASSET_MAGIC 0x424f4241U /* BOBA */
#define BO_BOOT_ASSET_VERSION 1U
#define BO_BOOT_ASSET_MAX_COMPONENTS 16U
#define BO_BOOT_ASSET_MANIFEST_BYTES 952U
#define BO_BOOT_ASSET_MAX_BYTES (64U * 1024U * 1024U)

enum bo_boot_asset_kind {
    BO_ASSET_LOADER = 1,
    BO_ASSET_LOGO = 2,
    BO_ASSET_BOOTARGS = 3,
    BO_ASSET_DTB_J72 = 4,
    BO_ASSET_DTB_N61 = 5,
    BO_ASSET_DTB_J81 = 6,
    BO_ASSET_DTB_J82 = 7,
    BO_ASSET_KERNEL = 8,
    BO_ASSET_INITRAMFS_HEADER = 9,
    BO_ASSET_INITRAMFS = 10,
};

struct bo_boot_asset_component {
    uint32_t kind;
    uint32_t reserved;
    uint64_t offset;
    uint64_t bytes;
    uint8_t sha256[32];
};

struct bo_boot_asset_manifest {
    uint32_t magic;
    uint16_t version;
    uint16_t bytes;
    uint64_t image_bytes;
    uint8_t image_sha256[32];
    uint32_t component_count;
    uint32_t reserved;
    struct bo_boot_asset_component components[BO_BOOT_ASSET_MAX_COMPONENTS];
};

_Static_assert(sizeof(struct bo_boot_asset_component) == 56,
    "boot asset component layout changed");
_Static_assert(sizeof(struct bo_boot_asset_manifest) ==
    BO_BOOT_ASSET_MANIFEST_BYTES, "boot asset manifest layout changed");

typedef int (*bo_boot_asset_reader)(void *context, uint64_t offset,
    void *output, size_t bytes);

int bo_verify_boot_asset(const struct bo_boot_asset_manifest *manifest,
    bo_boot_asset_reader reader, void *reader_context,
    char *error, size_t error_bytes);

#endif

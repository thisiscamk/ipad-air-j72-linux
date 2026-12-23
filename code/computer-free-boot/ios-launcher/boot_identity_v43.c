#include "boot_identity.h"

/* Fail-closed V163b loader identity (V163 m1n1 component 0 with 4-byte CPU1 SMP branch
 * 0x94001adf at 0x28da0; V33 proven warm-boot kernel untouched; 0x81+0x1b ASP + WD1 wdreboot). */
static const uint8_t expected_loader_sha256[32] = {
    0x7e, 0xcc, 0xa3, 0xc8, 0x24, 0x6b, 0x9f, 0x98,
    0xd9, 0xf2, 0xe2, 0x35, 0xa6, 0xa7, 0x3a, 0xc4,
    0xf7, 0x28, 0x4e, 0x4e, 0x5e, 0x48, 0xec, 0x25,
    0x71, 0x0c, 0x5e, 0x1e, 0xeb, 0x18, 0x02, 0x67,
};
static const uint8_t expected_bootargs_sha256[32] = {
    0xcb, 0xb6, 0xd3, 0x9e, 0xe9, 0xe7, 0xe3, 0xd2,
    0x24, 0xc9, 0x58, 0xb9, 0x9b, 0xc3, 0x27, 0x4d,
    0x8f, 0xa9, 0x35, 0xf9, 0x9e, 0x82, 0x09, 0xae,
    0x57, 0x17, 0xc6, 0x38, 0x87, 0xe0, 0x23, 0x39,
};
static const uint8_t expected_j72_dtb_sha256[32] = {
    0xe2, 0x05, 0xe2, 0x07, 0xd9, 0x83, 0xd7, 0x36,
    0xe2, 0x33, 0xd9, 0xb1, 0x9e, 0xae, 0x89, 0xde,
    0xe8, 0x7c, 0x61, 0xbb, 0x64, 0x11, 0x7d, 0x71,
    0xb5, 0xd1, 0xef, 0x5a, 0x22, 0x51, 0xb2, 0x65
};

static void set_error(char *output, size_t capacity, const char *message)
{
    size_t index = 0;
    if (output == 0 || capacity == 0) return;
    while (message[index] != 0 && index + 1 < capacity) {
        output[index] = message[index];
        ++index;
    }
    output[index] = 0;
}

static int same_digest(const uint8_t left[32], const uint8_t right[32])
{
    size_t index;
    for (index = 0; index < 32; ++index)
        if (left[index] != right[index]) return 0;
    return 1;
}

int bo_validate_j72_boot_identity(
    const struct bo_boot_asset_manifest *manifest,
    char *error, size_t error_bytes)
{
    const struct bo_boot_asset_component *loader, *bootargs, *j72;
    set_error(error, error_bytes,
        "invalid cold-reference current-root J72 boot identity arguments");
    if (manifest == 0 || manifest->magic != BO_BOOT_ASSET_MAGIC ||
        manifest->version != BO_BOOT_ASSET_VERSION ||
        manifest->bytes != sizeof(*manifest) ||
        manifest->component_count != 10U) return -1;
    loader = &manifest->components[BO_ASSET_LOADER - 1U];
    bootargs = &manifest->components[BO_ASSET_BOOTARGS - 1U];
    j72 = &manifest->components[BO_ASSET_DTB_J72 - 1U];
    if (loader->kind != BO_ASSET_LOADER || loader->bytes != 1277952U ||
        !same_digest(loader->sha256, expected_loader_sha256)) {
        set_error(error, error_bytes,
            "V43 asp-open-wdreboot loader identity differs");
        return -1;
    }
    if (bootargs->kind != BO_ASSET_BOOTARGS || bootargs->bytes != 128U ||
        !same_digest(bootargs->sha256, expected_bootargs_sha256)) {
        set_error(error, error_bytes,
            "V43 panic=20 boot-argument identity differs");
        return -1;
    }
    if (j72->kind != BO_ASSET_DTB_J72 || j72->bytes != 42670U ||
        !same_digest(j72->sha256, expected_j72_dtb_sha256)) {
        set_error(error, error_bytes,
            "current J72 device-tree identity differs");
        return -1;
    }
    set_error(error, error_bytes,
        "V43 asp-open-wdreboot loader, bootargs and J72 identities verified");
    return 0;
}

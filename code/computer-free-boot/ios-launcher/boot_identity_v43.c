#include "boot_identity.h"

/* Fail-closed V43 loader identity (byte-identical to V26-V39 V94-parity loader;
 * V33 proven warm-boot kernel untouched; V43 adds 0x81 power/dies + 0x1b OPEN + WD1 wdreboot). */
static const uint8_t expected_loader_sha256[32] = {
    0x56, 0xf1, 0x82, 0xae, 0xdd, 0x46, 0xb3, 0xd0,
    0xd0, 0xd7, 0xb2, 0xdf, 0x70, 0xba, 0x3a, 0x19,
    0xbf, 0x19, 0x44, 0x2c, 0xe8, 0xf2, 0x34, 0x09,
    0xca, 0x64, 0xbc, 0x0a, 0xbb, 0xbb, 0x2e, 0x1d,
};
static const uint8_t expected_bootargs_sha256[32] = {
    0xcb, 0xb6, 0xd3, 0x9e, 0xe9, 0xe7, 0xe3, 0xd2,
    0x24, 0xc9, 0x58, 0xb9, 0x9b, 0xc3, 0x27, 0x4d,
    0x8f, 0xa9, 0x35, 0xf9, 0x9e, 0x82, 0x09, 0xae,
    0x57, 0x17, 0xc6, 0x38, 0x87, 0xe0, 0x23, 0x39,
};
static const uint8_t expected_j72_dtb_sha256[32] = {
    0xcb, 0x0a, 0xb1, 0x5d, 0xd8, 0x91, 0xcb, 0x37,
    0x6e, 0xe4, 0xd1, 0xf5, 0x31, 0xe1, 0x60, 0x41,
    0x5e, 0x64, 0xae, 0x4a, 0xb7, 0x2c, 0x8a, 0x0b,
    0x29, 0x1c, 0x8c, 0x3f, 0x66, 0x22, 0x14, 0xea,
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
    if (j72->kind != BO_ASSET_DTB_J72 || j72->bytes != 38721U ||
        !same_digest(j72->sha256, expected_j72_dtb_sha256)) {
        set_error(error, error_bytes,
            "current J72 device-tree identity differs");
        return -1;
    }
    set_error(error, error_bytes,
        "V43 asp-open-wdreboot loader, bootargs and J72 identities verified");
    return 0;
}

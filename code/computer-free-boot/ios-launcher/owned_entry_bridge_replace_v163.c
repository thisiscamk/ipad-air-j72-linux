#include "owned_entry_bridge_replace.h"

#include "../common/sha256.h"

#define BRIDGE_BYTES BO_J72_STAGE_BRIDGE_BYTES
#define PAGE_BYTES UINT64_C(4096)
#define CONFIG_BYTES 112U

static const uint8_t bridge_sha256[32] = {
    0xcc, 0x4b, 0xd0, 0x9a, 0xb1, 0xc3, 0x85, 0x07,
    0x9c, 0x05, 0x13, 0xa0, 0x7e, 0x14, 0x80, 0xae,
    0x13, 0xa5, 0x59, 0x53, 0x1f, 0x5a, 0x0c, 0xba,
    0x4a, 0xdb, 0x86, 0xf3, 0xa7, 0x34, 0xc1, 0xff,
};

static void clear(void *pointer, size_t count)
{
    uint8_t *bytes = pointer;
    size_t index;
    for (index = 0; index < count; ++index) bytes[index] = 0;
}

static int equal(const uint8_t *left, const uint8_t *right, size_t count)
{
    size_t index;
    uint8_t delta = 0;
    for (index = 0; index < count; ++index) delta |= left[index] ^ right[index];
    return delta == 0;
}

static int zero(const uint8_t *bytes, size_t count)
{
    size_t index;
    uint8_t combined = 0;
    for (index = 0; index < count; ++index) combined |= bytes[index];
    return combined == 0;
}

static void store32(uint8_t *bytes, uint32_t value)
{
    unsigned index;
    for (index = 0; index < 4; ++index)
        bytes[index] = (uint8_t)(value >> (index * 8U));
}

static void store64(uint8_t *bytes, uint64_t value)
{
    unsigned index;
    for (index = 0; index < 8; ++index)
        bytes[index] = (uint8_t)(value >> (index * 8U));
}

static int overlaps(uint64_t a, uint64_t a_bytes,
    uint64_t b, uint64_t b_bytes)
{
    if (!a_bytes || !b_bytes || a > UINT64_MAX - a_bytes ||
        b > UINT64_MAX - b_bytes) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static int valid_blob(const uint8_t *blob, size_t count)
{
    struct bo_sha256 hash;
    uint8_t digest[32];
    if (!blob || count != BO_J72_STAGE_BRIDGE_BLOB_BYTES ||
        !zero(blob + BO_J72_OWNED_ENTRY_BRIDGE_CONFIG_OFFSET,
            CONFIG_BYTES) ||
        !zero(blob + BO_J72_STAGE_BRIDGE_RESULT_OFFSET, 128U)) return 0;
    bo_sha256_init(&hash);
    bo_sha256_update(&hash, blob, count);
    bo_sha256_final(&hash, digest);
    return equal(digest, bridge_sha256, sizeof(digest));
}

int bo_j72_owned_entry_bridge_replace(
    const struct bo_j72_owned_entry_bridge_replace_config *config,
    const struct bo_j72_stage_bridge_ops *ops,
    const struct bo_j72_owned_entry_page *target,
    struct bo_j72_stage_bridge_result *bridge)
{
    struct bo_sha256 hash;
    uint64_t translated, continuation;
    uint32_t branch;
    int mutated = 0;
    if (!config || !ops || !target || !bridge || !ops->region_owns ||
        !ops->translate || !ops->zero || !ops->read || !ops->write ||
        !ops->publish_code || !ops->fatal_uncertainty || !config->scratch ||
        config->scratch_bytes != BRIDGE_BYTES) return 0;
    bridge->failure_stage = 71U;
    if (
        overlaps((uint64_t)(uintptr_t)config->blob, config->blob_bytes,
            (uint64_t)(uintptr_t)config->scratch, config->scratch_bytes) ||
        !valid_blob(config->blob, config->blob_bytes) ||
        !config->nonce || config->aff0 > 255U ||
        config->patch_physical > UINT64_MAX - 4U) return 0;
    bridge->failure_stage = 72U;
    if (
        !bridge->prepared || !bridge->owned || !bridge->verified ||
        !bridge->written || !bridge->published || bridge->freed ||
        bridge->absent || bridge->fatal_uncertainty ||
        !target->prepared || !target->owned || !target->verified ||
        !target->published || target->freed || target->absent ||
        target->fatal_uncertainty) return 0;
    bridge->failure_stage = 73U;
    if (
        !bridge->virtual_address || !bridge->physical_address ||
        !target->virtual_address || !target->physical_address ||
        (bridge->virtual_address & (PAGE_BYTES - 1U)) ||
        (bridge->physical_address & (PAGE_BYTES - 1U)) ||
        (target->virtual_address & (PAGE_BYTES - 1U)) ||
        (target->physical_address & (PAGE_BYTES - 1U)) ||
        bridge->virtual_address > UINT64_MAX - BRIDGE_BYTES ||
        bridge->physical_address > UINT64_MAX - BRIDGE_BYTES ||
        target->virtual_address > UINT64_MAX - BRIDGE_BYTES ||
        target->physical_address > UINT64_MAX - BRIDGE_BYTES ||
        overlaps(bridge->virtual_address, BRIDGE_BYTES,
            target->virtual_address, BRIDGE_BYTES) ||
        overlaps(bridge->physical_address, BRIDGE_BYTES,
            target->physical_address, BRIDGE_BYTES)) return 0;
    bridge->failure_stage = 74U;
    if (
        ops->fatal_uncertainty(ops->context) ||
        !ops->region_owns(ops->context, bridge->virtual_address, BRIDGE_BYTES) ||
        !ops->region_owns(ops->context, target->virtual_address, BRIDGE_BYTES) ||
        !ops->translate(ops->context, bridge->virtual_address, &translated) ||
        translated != bridge->physical_address ||
        !ops->translate(ops->context,
            bridge->virtual_address + PAGE_BYTES, &translated) ||
        translated != bridge->physical_address + PAGE_BYTES ||
        !ops->translate(ops->context, target->virtual_address, &translated) ||
        translated != target->physical_address ||
        !bo_j72_stage_bridge_build_branch(config->patch_physical,
            bridge->physical_address, &branch) ||
        branch != bridge->replacement_word) return 0;

    continuation = config->patch_physical + 4U;
    bridge->prepared = 0;
    bridge->published = 0;
    bridge->failure_stage = 81U;
    mutated = 1;
    if (!ops->zero(ops->context, bridge->virtual_address, BRIDGE_BYTES) ||
        !ops->read(ops->context, bridge->virtual_address,
            config->scratch, BRIDGE_BYTES) ||
        ops->fatal_uncertainty(ops->context) ||
        !zero(config->scratch, BRIDGE_BYTES)) goto fail;
    clear(config->scratch, BRIDGE_BYTES);
    for (size_t i = 0; i < config->blob_bytes; ++i)
        config->scratch[i] = config->blob[i];
    store64(config->scratch + BO_J72_OWNED_ENTRY_BRIDGE_CONFIG_OFFSET,
        continuation);
    store64(config->scratch + BO_J72_OWNED_ENTRY_BRIDGE_CONFIG_OFFSET + 8U,
        target->physical_address);
    store64(config->scratch + BO_J72_OWNED_ENTRY_BRIDGE_CONFIG_OFFSET + 16U,
        config->nonce);
    store64(config->scratch + BO_J72_OWNED_ENTRY_BRIDGE_CONFIG_OFFSET + 24U,
        config->aff0);
    store32(config->scratch + BO_J72_OWNED_ENTRY_BRIDGE_BRANCH_OFFSET,
        branch);
    bo_sha256_init(&hash);
    bo_sha256_update(&hash, config->scratch, BRIDGE_BYTES);
    bo_sha256_final(&hash, bridge->expected_sha256);
    bridge->failure_stage = 82U;
    if (!ops->write(ops->context, bridge->virtual_address,
            config->scratch, BRIDGE_BYTES) ||
        ops->fatal_uncertainty(ops->context)) goto fail;
    clear(config->scratch, BRIDGE_BYTES);
    if (!ops->read(ops->context, bridge->virtual_address,
            config->scratch, BRIDGE_BYTES) ||
        ops->fatal_uncertainty(ops->context)) goto fail;
    bo_sha256_init(&hash);
    bo_sha256_update(&hash, config->scratch, BRIDGE_BYTES);
    bo_sha256_final(&hash, bridge->readback_sha256);
    if (!equal(bridge->expected_sha256, bridge->readback_sha256, 32)) goto fail;
    bridge->failure_stage = 83U;
    if (!ops->publish_code(ops->context, bridge->virtual_address,
            PAGE_BYTES) || ops->fatal_uncertainty(ops->context)) goto fail;
    bridge->replacement_source_virtual = bridge->virtual_address +
        BO_J72_OWNED_ENTRY_BRIDGE_BRANCH_OFFSET;
    bridge->published = 1;
    bridge->prepared = 1;
    bridge->failure_stage = 0;
    return 1;
fail:
    if (mutated) bridge->fatal_uncertainty = 1;
    return 0;
}

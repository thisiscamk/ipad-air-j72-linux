#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sha256.h"
#include "stage_layout.h"
#include "stage_payload.h"

#define VIRT_BASE UINT64_C(0xfffffff000000000)
#define PHYS_BASE UINT64_C(0x800400000)
#define PHYS_BYTES UINT64_C(0x3ce00000)
#define KERNEL_BASE UINT64_C(0xfffffff003204000)

struct allocation {
    uint8_t *data;
    uint64_t virtual_address;
    uint64_t physical_address;
    int present;
};

struct mock {
    struct allocation allocations[BO_J72_STAGE_MAX_ALLOCATIONS + 192U];
    uint32_t collide_first;
    uint32_t count;
    uint32_t allocate_fail_at;
    uint32_t publish_calls;
    uint32_t publish_fail_at;
    uint32_t read_calls;
    uint32_t corrupt_read_at;
    uint32_t zero_calls;
    uint32_t zero_fail_at;
    uint32_t uncertain_after_allocate_at;
    int uncertain;
};

struct image_source {
    const uint8_t *data;
    size_t bytes;
};

static struct allocation *lookup(struct mock *mock, uint64_t address,
    size_t bytes)
{
    uint32_t index;
    for (index = 0; index < mock->count; ++index) {
        struct allocation *allocation = &mock->allocations[index];
        uint64_t offset;
        if (!allocation->present || address < allocation->virtual_address)
            continue;
        offset = address - allocation->virtual_address;
        if (offset <= BO_J72_STAGE_CHUNK_BYTES &&
            bytes <= BO_J72_STAGE_CHUNK_BYTES - offset) return allocation;
    }
    return 0;
}

static int allocate(void *opaque, uint64_t bytes, uint64_t alignment,
    uint64_t *virtual_address, uint64_t *physical_address)
{
    struct mock *mock = opaque;
    struct allocation *allocation;
    if (bytes != BO_J72_STAGE_CHUNK_BYTES ||
        alignment != BO_J72_STAGE_CHUNK_BYTES ||
        mock->count >= BO_J72_STAGE_MAX_ALLOCATIONS + 192U) return 0;
    if (mock->allocate_fail_at != 0 &&
        mock->count + 1U == mock->allocate_fail_at) return 0;
    allocation = &mock->allocations[mock->count];
    allocation->data = calloc(1, (size_t)bytes);
    assert(allocation->data != 0);
    allocation->virtual_address = UINT64_C(0xffff000100000000) +
        (uint64_t)mock->count * BO_J72_STAGE_CHUNK_BYTES;
    allocation->physical_address =
        (mock->count < mock->collide_first ? UINT64_C(0x80c000000) :
         UINT64_C(0x807000000)) +
        (uint64_t)mock->count * BO_J72_STAGE_CHUNK_BYTES;
    allocation->present = 1;
    *virtual_address = allocation->virtual_address;
    *physical_address = allocation->physical_address;
    ++mock->count;
    if (mock->uncertain_after_allocate_at == mock->count)
        mock->uncertain = 1;
    return 1;
}

static int region_owns(void *opaque, uint64_t address, uint64_t bytes)
{
    return lookup(opaque, address, (size_t)bytes) != 0;
}

static int translate(void *opaque, uint64_t address, uint64_t *physical)
{
    struct mock *mock = opaque;
    struct allocation *allocation = lookup(mock, address, 1);
    if (allocation == 0) return 0;
    *physical = allocation->physical_address +
        (address - allocation->virtual_address);
    return 1;
}

static int write_memory(void *opaque, uint64_t address,
    const void *data, size_t bytes)
{
    struct mock *mock = opaque;
    struct allocation *allocation = lookup(mock, address, bytes);
    if (allocation == 0) return 0;
    memcpy(allocation->data + (address - allocation->virtual_address),
        data, bytes);
    return 1;
}

static int read_memory(void *opaque, uint64_t address,
    void *data, size_t bytes)
{
    struct mock *mock = opaque;
    struct allocation *allocation = lookup(mock, address, bytes);
    if (allocation == 0) return 0;
    memcpy(data, allocation->data + (address - allocation->virtual_address),
        bytes);
    ++mock->read_calls;
    if (bytes != 0 && mock->corrupt_read_at != 0 &&
        mock->read_calls == mock->corrupt_read_at)
        ((uint8_t *)data)[0] ^= 0x80;
    return 1;
}

static int zero_memory(void *opaque, uint64_t address, uint64_t bytes)
{
    struct mock *mock = opaque;
    struct allocation *allocation = lookup(mock, address, (size_t)bytes);
    if (allocation == 0) return 0;
    ++mock->zero_calls;
    if (mock->zero_fail_at != 0 && mock->zero_calls == mock->zero_fail_at)
        return 0;
    memset(allocation->data + (address - allocation->virtual_address), 0,
        (size_t)bytes);
    return 1;
}

static int publish(void *opaque, uint64_t address, size_t bytes)
{
    struct mock *mock = opaque;
    ++mock->publish_calls;
    return lookup(mock, address, bytes) != 0 &&
        (mock->publish_fail_at == 0 ||
         mock->publish_calls != mock->publish_fail_at);
}

static int free_memory(void *opaque, uint64_t address, uint64_t bytes)
{
    struct mock *mock = opaque;
    struct allocation *allocation = lookup(mock, address, (size_t)bytes);
    if (allocation == 0 || address != allocation->virtual_address ||
        bytes != BO_J72_STAGE_CHUNK_BYTES) return 0;
    free(allocation->data);
    allocation->data = 0;
    allocation->present = 0;
    return 1;
}

static int present(void *opaque, uint64_t address)
{
    return lookup(opaque, address, 1) != 0;
}

static int uncertain(void *opaque)
{
    return ((struct mock *)opaque)->uncertain;
}

static int image_reader(void *opaque, uint64_t offset,
    void *output, size_t bytes)
{
    const struct image_source *source = opaque;
    if (offset > source->bytes || bytes > source->bytes - (size_t)offset)
        return 0;
    memcpy(output, source->data + (size_t)offset, bytes);
    return 1;
}

static uint8_t *read_file(const char *path, size_t *bytes)
{
    FILE *input = fopen(path, "rb");
    uint8_t *data;
    long length;
    assert(input != 0 && fseek(input, 0, SEEK_END) == 0);
    length = ftell(input);
    assert(length > 0 && fseek(input, 0, SEEK_SET) == 0);
    data = malloc((size_t)length);
    assert(data != 0 && fread(data, 1, (size_t)length, input) ==
        (size_t)length && fclose(input) == 0);
    *bytes = (size_t)length;
    return data;
}

static void snapshot_inputs(struct bo_amethyst_metadata *metadata,
    struct bo_live_snapshot *snapshot)
{
    memset(metadata, 0, sizeof(*metadata));
    memset(snapshot, 0, sizeof(*snapshot));
    metadata->kernel_base = KERNEL_BASE;
    metadata->virtual_base = VIRT_BASE;
    metadata->physical_base = PHYS_BASE;
    snapshot->virtual_base = VIRT_BASE;
    snapshot->physical_base = PHYS_BASE;
    snapshot->physical_bytes = PHYS_BYTES;
    snapshot->adt_bytes = BO_LIVE_J72_ADT_BYTES;
    snapshot->kernel_text_physical = UINT64_C(0x803604000);
    snapshot->kernel_text_bytes = UINT64_C(0x3cc000);
    snapshot->kernel_data_const_physical = UINT64_C(0x8039d0000);
    snapshot->kernel_data_const_bytes = UINT64_C(0x1c8000);
    snapshot->kernel_text_exec_physical = UINT64_C(0x803b98000);
    snapshot->kernel_text_exec_bytes = UINT64_C(0x11f0000);
    snapshot->kernel_last_physical = UINT64_C(0x804d88000);
    snapshot->kernel_last_bytes = UINT64_C(0x4000);
}

static struct bo_j72_stage_payload_ops operations(struct mock *mock)
{
    struct bo_j72_stage_payload_ops ops = {
        mock, allocate, region_owns, translate, write_memory, read_memory,
        zero_memory, publish, free_memory, present, uncertain,
    };
    return ops;
}

static void force_free(struct mock *mock)
{
    uint32_t index;
    for (index = 0; index < mock->count; ++index) {
        free(mock->allocations[index].data);
        mock->allocations[index].data = 0;
        mock->allocations[index].present = 0;
    }
}

int main(int argc, char **argv)
{
    struct bo_amethyst_metadata metadata;
    struct bo_live_snapshot snapshot;
    struct bo_boot_asset_manifest manifest;
    struct bo_j72_stage_plan plan;
    struct bo_j72_stage_payload_config config;
    struct bo_j72_stage_payload_result result;
    struct mock success = {0}, current_adt = {0}, allocation_failure = {0},
        corruption = {0}, publication_failure = {0}, retry = {0},
        separate = {0}, ambiguous = {0}, colliding = {0}, collision_failure = {0}, quarantine_full = {0};
    struct bo_j72_stage_payload_ops ops;
    struct image_source source, small_source;
    struct bo_sha256 sha;
    uint8_t *image, *small_image, *scratch, boot_args[0x480], adt[103632];
    size_t image_bytes, manifest_bytes, index;
    char error[128];
    assert(argc == 3);
    image = read_file(argv[1], &image_bytes);
    {
        uint8_t *manifest_data = read_file(argv[2], &manifest_bytes);
        assert(manifest_bytes == sizeof(manifest));
        memcpy(&manifest, manifest_data, sizeof(manifest));
        free(manifest_data);
    }
    scratch = malloc(BO_J72_STAGE_CHUNK_BYTES);
    assert(scratch != 0 && image_bytes == manifest.image_bytes);
    for (index = 0; index < sizeof(boot_args); ++index)
        boot_args[index] = (uint8_t)(index * 7U + 1U);
    for (index = 0; index < sizeof(adt); ++index)
        adt[index] = (uint8_t)(index * 11U + 3U);
    snapshot_inputs(&metadata, &snapshot);
    assert(bo_plan_j72_stage(&metadata, &snapshot, &manifest, &plan,
        error, sizeof(error)) == 0);
    source = (struct image_source){image, image_bytes};
    config = (struct bo_j72_stage_payload_config){
        &plan, &manifest, image_reader, &source,
        boot_args, sizeof(boot_args), adt, BO_LIVE_J72_ADT_BYTES, scratch,
        BO_J72_STAGE_CHUNK_BYTES, PHYS_BASE, PHYS_BYTES,
    };

    ops = operations(&success);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(result.prepared && result.allocations_retained ==
        plan.allocation_count && result.allocations_published + 1U ==
        plan.allocation_count && result.source_sha256_pass &&
        result.readback_sha256_pass && result.payload_chunks_verified ==
        plan.payload_chunks && result.adt_chunks_verified == plan.adt_chunks);
    assert(success.allocations[plan.payload_chunks].data[
        plan.inline_boot_args_offset] == boot_args[0]);
    assert(bo_j72_stage_payload_cancel(&ops, &result, scratch,
        BO_J72_STAGE_CHUNK_BYTES));
    assert(!result.prepared);

    /* V95: two colliding iOS chunks stay owned until a disjoint replacement
     * is staged, then each is zeroed and freed before return. */
    colliding.collide_first = 2;
    ops = operations(&colliding);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(result.prepared && colliding.count == plan.allocation_count + 2U);
    for (index = 0; index < 2U; ++index)
        assert(!colliding.allocations[index].present &&
            colliding.allocations[index].data == 0);
    assert(bo_j72_stage_payload_cancel(&ops, &result, scratch,
        BO_J72_STAGE_CHUNK_BYTES));

    /* The same cleanup is required on an allocation error. */
    collision_failure.collide_first = 2;
    collision_failure.allocate_fail_at = 3;
    ops = operations(&collision_failure);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && collision_failure.count == 2U &&
        !collision_failure.allocations[0].present &&
        !collision_failure.allocations[1].present);

    /* A 65th collision fails closed; no chunk remains allocated. */
    quarantine_full.collide_first = 65;
    ops = operations(&quarantine_full);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && quarantine_full.count == 65U);
    for (index = 0; index < quarantine_full.count; ++index)
        assert(!quarantine_full.allocations[index].present);

    snapshot.adt_bytes = 103632U;
    assert(bo_plan_j72_stage(&metadata, &snapshot, &manifest, &plan,
        error, sizeof(error)) == 0);
    config.adt_bytes = snapshot.adt_bytes;
    ops = operations(&current_adt);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0 &&
        result.prepared && result.adt_chunks_verified == plan.adt_chunks &&
        result.readback_sha256_pass);
    {
        const struct bo_j72_stage_chunk *last =
            &result.chunks[plan.allocation_count - 1U];
        const struct allocation *stored =
            &current_adt.allocations[plan.allocation_count - 1U];
        size_t old_tail = BO_LIVE_J72_ADT_BYTES - BO_J72_STAGE_CHUNK_BYTES;
        assert(last->kind == BO_J72_STAGE_ADT &&
            last->source_bytes == 103632U - BO_J72_STAGE_CHUNK_BYTES &&
            memcmp(stored->data + old_tail, adt + BO_LIVE_J72_ADT_BYTES,
                103632U - BO_LIVE_J72_ADT_BYTES) == 0);
    }
    assert(bo_j72_stage_payload_cancel(&ops, &result, scratch,
        BO_J72_STAGE_CHUNK_BYTES));
    snapshot.adt_bytes = BO_LIVE_J72_ADT_BYTES;
    assert(bo_plan_j72_stage(&metadata, &snapshot, &manifest, &plan,
        error, sizeof(error)) == 0);
    config.adt_bytes = snapshot.adt_bytes;

    allocation_failure.allocate_fail_at = 20;
    ops = operations(&allocation_failure);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && result.cleanup_complete &&
        result.allocations_owned == 19 && result.allocations_freed == 19);

    corruption.corrupt_read_at = 1;
    ops = operations(&corruption);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && result.cleanup_complete &&
        result.source_sha256_pass && !result.readback_sha256_pass &&
        result.allocations_freed == plan.allocation_count);

    publication_failure.publish_fail_at = 7;
    ops = operations(&publication_failure);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && result.cleanup_complete &&
        result.allocations_freed == plan.allocation_count);

    retry.zero_fail_at = 5;
    ops = operations(&retry);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(result.prepared && result.zero_retries == 1);
    assert(bo_j72_stage_payload_cancel(&ops, &result, scratch,
        BO_J72_STAGE_CHUNK_BYTES));

    ambiguous.uncertain_after_allocate_at = 5;
    ops = operations(&ambiguous);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && result.fatal_uncertainty &&
        !result.cleanup_complete && result.allocations_owned == 5 &&
        result.allocations_retained == 5 && result.allocations_freed == 0);
    force_free(&ambiguous);

    small_image = malloc(BO_J72_STAGE_CHUNK_BYTES);
    assert(small_image != 0);
    for (index = 0; index < BO_J72_STAGE_CHUNK_BYTES; ++index)
        small_image[index] = (uint8_t)(index * 13U + 5U);
    manifest.image_bytes = BO_J72_STAGE_CHUNK_BYTES;
    bo_sha256_init(&sha);
    bo_sha256_update(&sha, small_image, BO_J72_STAGE_CHUNK_BYTES);
    bo_sha256_final(&sha, manifest.image_sha256);
    assert(bo_plan_j72_stage(&metadata, &snapshot, &manifest, &plan,
        error, sizeof(error)) == 0 && plan.boot_args_separate_allocation);
    small_source = (struct image_source){small_image,
        BO_J72_STAGE_CHUNK_BYTES};
    config.plan = &plan;
    config.image_reader_context = &small_source;
    ops = operations(&separate);
    assert(bo_j72_stage_payload_prepare(&config, &ops, &result) == 0);
    assert(result.prepared && result.chunks[2].kind == BO_J72_STAGE_BOOT_ARGS &&
        separate.allocations[2].data[0] == boot_args[0]);
    assert(bo_j72_stage_payload_cancel(&ops, &result, scratch,
        BO_J72_STAGE_CHUNK_BYTES));

    free(small_image);
    free(scratch);
    free(image);
    puts("PASS: dynamic owned payload/metadata stage, readback and cleanup");
    return 0;
}

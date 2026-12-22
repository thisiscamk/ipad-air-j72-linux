#include "stage_layout.h"

#define J72_TEXT_PHYSICAL UINT64_C(0x803604000)
#define J72_TEXT_BYTES UINT64_C(0x3cc000)
#define J72_DATA_CONST_PHYSICAL UINT64_C(0x8039d0000)
#define J72_DATA_CONST_BYTES UINT64_C(0x1c8000)
#define J72_TEXT_EXEC_PHYSICAL UINT64_C(0x803b98000)
#define J72_TEXT_EXEC_BYTES UINT64_C(0x11f0000)
#define J72_LAST_PHYSICAL UINT64_C(0x804d88000)
#define J72_LAST_BYTES UINT64_C(0x4000)
#define DESCRIPTOR_BYTES UINT64_C(32)
#define DESCRIPTOR_OFFSET UINT64_C(0x3000)
#define STACK_OFFSET UINT64_C(0x8000)
#define J72_RELOC_IMAGE_PA UINT64_C(0x80c000000)
#define J72_RELOC_IMAGE_LIMIT UINT64_C(0x80d000000)

static void clear_bytes(void *pointer, size_t bytes)
{
    uint8_t *output = pointer;
    size_t index;
    if (pointer == 0) return;
    for (index = 0; index < bytes; ++index) output[index] = 0;
}

static void set_error(char *output, size_t capacity, const char *message)
{
    size_t index = 0;
    if (output == 0 || capacity == 0) return;
    while (message[index] != 0 && index + 1U < capacity) {
        output[index] = message[index];
        ++index;
    }
    output[index] = 0;
}

static int add_ok(uint64_t left, uint64_t right, uint64_t *sum)
{
    if (sum == 0 || left > UINT64_MAX - right) return 0;
    *sum = left + right;
    return 1;
}

static int align_ok(uint64_t value, uint64_t alignment, uint64_t *output)
{
    uint64_t added;
    if (alignment == 0 || (alignment & (alignment - 1U)) != 0 ||
        !add_ok(value, alignment - 1U, &added)) return 0;
    *output = added & ~(alignment - 1U);
    return 1;
}

static int exact_memory_map(const struct bo_live_snapshot *snapshot)
{
    return snapshot->kernel_text_physical == J72_TEXT_PHYSICAL &&
        snapshot->kernel_text_bytes == J72_TEXT_BYTES &&
        snapshot->kernel_data_const_physical == J72_DATA_CONST_PHYSICAL &&
        snapshot->kernel_data_const_bytes == J72_DATA_CONST_BYTES &&
        snapshot->kernel_text_exec_physical == J72_TEXT_EXEC_PHYSICAL &&
        snapshot->kernel_text_exec_bytes == J72_TEXT_EXEC_BYTES &&
        snapshot->kernel_last_physical == J72_LAST_PHYSICAL &&
        snapshot->kernel_last_bytes == J72_LAST_BYTES &&
        J72_TEXT_PHYSICAL + J72_TEXT_BYTES == J72_DATA_CONST_PHYSICAL &&
        J72_DATA_CONST_PHYSICAL + J72_DATA_CONST_BYTES ==
            J72_TEXT_EXEC_PHYSICAL &&
        J72_TEXT_EXEC_PHYSICAL + J72_TEXT_EXEC_BYTES == J72_LAST_PHYSICAL;
}

int bo_plan_j72_stage(const struct bo_amethyst_metadata *metadata,
    const struct bo_live_snapshot *snapshot,
    const struct bo_boot_asset_manifest *asset,
    struct bo_j72_stage_plan *plan, char *error, size_t error_bytes)
{
    uint64_t kernel_offset, translated_kernel, patch_end, patch_page_end;
    uint64_t image_unrounded_end, boot_args_end, adt_end;
    uint64_t payload_chunks, adt_chunks, descriptors, allocations;
    uint64_t last_payload_bytes, inline_offset;
    clear_bytes(plan, plan == 0 ? 0 : sizeof(*plan));
    set_error(error, error_bytes, "invalid J72 stage-layout arguments");
    if (metadata == 0 || snapshot == 0 || asset == 0 || plan == 0 ||
        asset->magic != BO_BOOT_ASSET_MAGIC ||
        asset->version != BO_BOOT_ASSET_VERSION ||
        asset->bytes != BO_BOOT_ASSET_MANIFEST_BYTES ||
        asset->image_bytes == 0 || asset->image_bytes > BO_BOOT_ASSET_MAX_BYTES ||
        asset->component_count != 10U ||
        asset->components[0].kind != BO_ASSET_LOADER ||
        asset->components[0].offset != 0 || asset->components[0].bytes <= 0x800U)
        return -1;
    if (!exact_memory_map(snapshot)) {
        set_error(error, error_bytes, "live J72 retired kernel map differs");
        return -1;
    }
    if (metadata->physical_base != snapshot->physical_base ||
        metadata->virtual_base != snapshot->virtual_base ||
        metadata->kernel_base < metadata->virtual_base) {
        set_error(error, error_bytes, "Amethyst and live memory bases differ");
        return -1;
    }
    kernel_offset = metadata->kernel_base - metadata->virtual_base;
    if (!add_ok(snapshot->physical_base, kernel_offset, &translated_kernel) ||
        translated_kernel != snapshot->kernel_text_physical ||
        !add_ok(metadata->kernel_base, BO_J72_STAGE_START_CPU_OFFSET,
            &plan->patch_virtual) ||
        !add_ok(snapshot->kernel_text_physical,
            BO_J72_STAGE_START_CPU_OFFSET, &plan->patch_physical) ||
        !add_ok(plan->patch_physical, 4U, &patch_end) ||
        plan->patch_physical < snapshot->kernel_text_exec_physical ||
        patch_end > snapshot->kernel_last_physical) {
        set_error(error, error_bytes, "J72 start_cpu hook mapping differs");
        clear_bytes(plan, sizeof(*plan));
        return -1;
    }
    plan->patch_page = plan->patch_physical & ~(BO_J72_STAGE_PAGE_BYTES - 1U);
    plan->image_physical = J72_RELOC_IMAGE_PA;
    if (!add_ok(plan->patch_page, BO_J72_STAGE_PAGE_BYTES, &patch_page_end) ||
        !align_ok(asset->image_bytes, BO_J72_STAGE_PAGE_BYTES,
            &plan->image_rounded_bytes) ||
        !add_ok(plan->image_physical, asset->image_bytes,
            &image_unrounded_end) ||
        !add_ok(plan->image_physical, plan->image_rounded_bytes,
            &plan->boot_args_physical) ||
        !add_ok(plan->boot_args_physical,
            BO_J72_STAGE_APPLE_BOOT_ARGS_BYTES, &boot_args_end) ||
        !align_ok(boot_args_end, BO_J72_STAGE_PAGE_BYTES,
            &plan->adt_physical) ||
        !add_ok(plan->adt_physical, snapshot->adt_bytes, &adt_end) ||
        !align_ok(adt_end, BO_J72_STAGE_PAGE_BYTES, &plan->image_end) ||
        image_unrounded_end > plan->boot_args_physical ||
        plan->patch_page + BO_J72_STAGE_PAGE_BYTES > plan->image_physical ||
        plan->image_end > J72_RELOC_IMAGE_LIMIT) {
        set_error(error, error_bytes, "sealed image does not fit retired J72 prefix");
        clear_bytes(plan, sizeof(*plan));
        return -1;
    }
    payload_chunks = (asset->image_bytes + BO_J72_STAGE_CHUNK_BYTES - 1U) /
        BO_J72_STAGE_CHUNK_BYTES;
    adt_chunks = (snapshot->adt_bytes + BO_J72_STAGE_CHUNK_BYTES - 1U) /
        BO_J72_STAGE_CHUNK_BYTES;
    descriptors = payload_chunks + 1U + adt_chunks;
    last_payload_bytes = asset->image_bytes -
        (payload_chunks - 1U) * BO_J72_STAGE_CHUNK_BYTES;
    if (!align_ok(last_payload_bytes, 64U, &inline_offset)) {
        clear_bytes(plan, sizeof(*plan));
        return -1;
    }
    allocations = 1U + payload_chunks + adt_chunks;
    if (inline_offset + BO_J72_STAGE_APPLE_BOOT_ARGS_BYTES <=
            BO_J72_STAGE_CHUNK_BYTES) {
        plan->inline_boot_args_offset = (uint32_t)inline_offset;
    } else {
        ++allocations;
        plan->boot_args_separate_allocation = 1U;
    }
    if (descriptors > (STACK_OFFSET - DESCRIPTOR_OFFSET) / DESCRIPTOR_BYTES ||
        payload_chunks > UINT32_MAX || adt_chunks > UINT32_MAX ||
        allocations > UINT32_MAX) {
        set_error(error, error_bytes, "J72 gather table capacity exceeded");
        clear_bytes(plan, sizeof(*plan));
        return -1;
    }
    plan->image_bytes = asset->image_bytes;
    plan->adt_bytes = snapshot->adt_bytes;
    plan->loader_entry_physical = plan->image_physical + 0x800U;
    plan->retired_prefix_end = J72_RELOC_IMAGE_LIMIT;
    plan->headroom_bytes = plan->retired_prefix_end - plan->image_end;
    plan->payload_chunks = (uint32_t)payload_chunks;
    plan->adt_chunks = (uint32_t)adt_chunks;
    plan->descriptor_count = (uint32_t)descriptors;
    plan->allocation_count = (uint32_t)allocations;
    set_error(error, error_bytes, "sealed image fits proven J72 stage layout");
    return 0;
}

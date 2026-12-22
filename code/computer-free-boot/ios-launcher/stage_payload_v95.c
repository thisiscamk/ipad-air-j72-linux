#include "stage_payload.h"

#include "sha256.h"

static void clear_bytes(void *pointer, size_t bytes)
{
    uint8_t *output = pointer;
    size_t index;
    if (pointer == 0) return;
    for (index = 0; index < bytes; ++index) output[index] = 0;
}

static void copy_bytes(void *output, const void *input, size_t bytes)
{
    uint8_t *to = output;
    const uint8_t *from = input;
    size_t index;
    for (index = 0; index < bytes; ++index) to[index] = from[index];
}

static int same_bytes(const void *first, const void *second, size_t bytes)
{
    const uint8_t *left = first, *right = second;
    size_t index;
    for (index = 0; index < bytes; ++index)
        if (left[index] != right[index]) return 0;
    return 1;
}

static int all_zero(const void *data, size_t bytes)
{
    const uint8_t *value = data;
    size_t index;
    for (index = 0; index < bytes; ++index)
        if (value[index] != 0) return 0;
    return 1;
}

static int add_ok(uint64_t left, uint64_t right, uint64_t *sum)
{
    if (sum == 0 || left > UINT64_MAX - right) return 0;
    *sum = left + right;
    return 1;
}

static int contains(uint64_t outer, uint64_t outer_bytes,
    uint64_t inner, uint64_t inner_bytes)
{
    uint64_t outer_end, inner_end;
    return outer_bytes != 0 && inner_bytes != 0 &&
        add_ok(outer, outer_bytes, &outer_end) &&
        add_ok(inner, inner_bytes, &inner_end) &&
        inner >= outer && inner_end <= outer_end;
}

static int overlaps(uint64_t first, uint64_t first_bytes,
    uint64_t second, uint64_t second_bytes)
{
    uint64_t first_end, second_end;
    if (!add_ok(first, first_bytes, &first_end) ||
        !add_ok(second, second_bytes, &second_end)) return 1;
    return first < second_end && second < first_end;
}

static int valid_ops(const struct bo_j72_stage_payload_ops *ops)
{
    return ops != 0 && ops->allocate != 0 && ops->region_owns != 0 &&
        ops->translate != 0 && ops->write != 0 && ops->read != 0 &&
        ops->zero != 0 && ops->publish_data != 0 && ops->free != 0 &&
        ops->region_present != 0 && ops->fatal_uncertainty != 0;
}

static int valid_config(const struct bo_j72_stage_payload_config *config)
{
    const struct bo_j72_stage_plan *plan;
    const struct bo_boot_asset_manifest *asset;
    uint64_t expected_allocations;
    if (config == 0 || (plan = config->plan) == 0 ||
        (asset = config->asset) == 0 || config->image_reader == 0 ||
        config->boot_args == 0 ||
        config->boot_args_bytes != BO_J72_STAGE_APPLE_BOOT_ARGS_BYTES ||
        config->adt == 0 || config->adt_bytes != plan->adt_bytes ||
        config->scratch == 0 ||
        config->scratch_bytes != BO_J72_STAGE_CHUNK_BYTES ||
        asset->magic != BO_BOOT_ASSET_MAGIC ||
        asset->version != BO_BOOT_ASSET_VERSION ||
        asset->bytes != BO_BOOT_ASSET_MANIFEST_BYTES ||
        asset->image_bytes != plan->image_bytes ||
        plan->image_bytes == 0 || plan->payload_chunks == 0 ||
        plan->adt_chunks == 0 || plan->descriptor_count !=
            plan->payload_chunks + 1U + plan->adt_chunks ||
        plan->allocation_count > BO_J72_STAGE_MAX_ALLOCATIONS ||
        plan->allocation_count < 4U || config->physical_bytes == 0 ||
        !contains(config->physical_base, config->physical_bytes,
            plan->patch_page, BO_J72_STAGE_PAGE_BYTES) ||
        !contains(config->physical_base, config->physical_bytes,
            plan->image_physical, plan->image_end - plan->image_physical))
        return 0;
    expected_allocations = 1U + plan->payload_chunks + plan->adt_chunks +
        (plan->boot_args_separate_allocation ? 1U : 0U);
    if (plan->allocation_count != expected_allocations ||
        plan->boot_args_separate_allocation > 1U) return 0;
    if (plan->boot_args_separate_allocation == 0) {
        uint64_t final_source = plan->image_bytes -
            ((uint64_t)plan->payload_chunks - 1U) * BO_J72_STAGE_CHUNK_BYTES;
        if (plan->inline_boot_args_offset < final_source ||
            plan->inline_boot_args_offset > BO_J72_STAGE_CHUNK_BYTES -
                BO_J72_STAGE_APPLE_BOOT_ARGS_BYTES) return 0;
    } else if (plan->inline_boot_args_offset != 0) return 0;
    return 1;
}

static int verify_allocation(const struct bo_j72_stage_payload_config *config,
    const struct bo_j72_stage_payload_ops *ops,
    struct bo_j72_stage_payload_result *result, uint32_t index)
{
    struct bo_j72_stage_chunk *chunk = &result->chunks[index];
    uint32_t page, prior;
    uint64_t translated;
    if (ops->fatal_uncertainty(ops->context) ||
        (chunk->virtual_address >> 48) != UINT64_C(0xffff) ||
        (chunk->virtual_address & (BO_J72_STAGE_CHUNK_BYTES - 1U)) != 0 ||
        (chunk->physical_address & (BO_J72_STAGE_CHUNK_BYTES - 1U)) != 0 ||
        !contains(config->physical_base, config->physical_bytes,
            chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES) ||
        !ops->region_owns(ops->context, chunk->virtual_address,
            BO_J72_STAGE_CHUNK_BYTES) ||
        overlaps(chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES,
            config->plan->patch_page, BO_J72_STAGE_PAGE_BYTES) ||
        overlaps(chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES,
            config->plan->image_physical,
            config->plan->image_end - config->plan->image_physical)) return 0;
    for (page = 0; page < 16U; ++page) {
        uint64_t offset = (uint64_t)page * BO_J72_STAGE_PAGE_BYTES;
        if (!ops->translate(ops->context, chunk->virtual_address + offset,
                &translated) || translated != chunk->physical_address + offset)
            return 0;
        ++result->pages_translated;
    }
    for (prior = 0; prior < index; ++prior) {
        const struct bo_j72_stage_chunk *old = &result->chunks[prior];
        if (overlaps(chunk->virtual_address, BO_J72_STAGE_CHUNK_BYTES,
                old->virtual_address, BO_J72_STAGE_CHUNK_BYTES) ||
            overlaps(chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES,
                old->physical_address, BO_J72_STAGE_CHUNK_BYTES)) return 0;
    }
    if (ops->fatal_uncertainty(ops->context)) return 0;
    chunk->verified = 1;
    ++result->allocations_verified;
    return 1;
}

struct quarantined_chunk {
    uint64_t va;
    uint64_t pa;
};

static int valid_quarantine(const struct bo_j72_stage_payload_config *config,
    const struct bo_j72_stage_payload_ops *ops,
    const struct bo_j72_stage_payload_result *result,
    const struct quarantined_chunk quarantine[64], uint32_t qcount,
    uint64_t va, uint64_t pa)
{
    uint32_t page, prior;
    uint64_t translated;
    if (ops->fatal_uncertainty(ops->context) ||
        (va >> 48) != UINT64_C(0xffff) ||
        (va & (BO_J72_STAGE_CHUNK_BYTES - 1U)) != 0 ||
        (pa & (BO_J72_STAGE_CHUNK_BYTES - 1U)) != 0 ||
        !contains(config->physical_base, config->physical_bytes,
            pa, BO_J72_STAGE_CHUNK_BYTES) ||
        !ops->region_owns(ops->context, va, BO_J72_STAGE_CHUNK_BYTES) ||
        overlaps(pa, BO_J72_STAGE_CHUNK_BYTES,
            config->plan->patch_page, BO_J72_STAGE_PAGE_BYTES)) return 0;
    for (page = 0; page < 16U; ++page) {
        uint64_t offset = (uint64_t)page * BO_J72_STAGE_PAGE_BYTES;
        if (!ops->translate(ops->context, va + offset, &translated) ||
            translated != pa + offset) return 0;
    }
    for (prior = 0; prior < qcount; ++prior)
        if (overlaps(va, BO_J72_STAGE_CHUNK_BYTES,
                quarantine[prior].va, BO_J72_STAGE_CHUNK_BYTES) ||
            overlaps(pa, BO_J72_STAGE_CHUNK_BYTES,
                quarantine[prior].pa, BO_J72_STAGE_CHUNK_BYTES)) return 0;
    for (prior = 0; prior < config->plan->allocation_count; ++prior) {
        const struct bo_j72_stage_chunk *chunk = &result->chunks[prior];
        if (chunk->owned && (overlaps(va, BO_J72_STAGE_CHUNK_BYTES,
                chunk->virtual_address, BO_J72_STAGE_CHUNK_BYTES) ||
            overlaps(pa, BO_J72_STAGE_CHUNK_BYTES,
                chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES))) return 0;
    }
    return !ops->fatal_uncertainty(ops->context);
}

static int release_quarantine(const struct bo_j72_stage_payload_ops *ops,
    struct quarantined_chunk quarantine[64], uint32_t qcount)
{
    uint32_t index;
    for (index = qcount; index > 0; --index) {
        uint64_t va = quarantine[index - 1U].va;
        if (ops->fatal_uncertainty(ops->context) ||
            !ops->zero(ops->context, va, BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            !ops->free(ops->context, va, BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            ops->region_present(ops->context, va)) return 0;
    }
    return 1;
}

int bo_j72_stage_payload_cancel(
    const struct bo_j72_stage_payload_ops *ops,
    struct bo_j72_stage_payload_result *result,
    uint8_t *scratch, size_t scratch_bytes)
{
    uint32_t index;
    if (!valid_ops(ops) || result == 0 || scratch == 0 ||
        scratch_bytes != BO_J72_STAGE_CHUNK_BYTES) return 0;
    result->prepared = 0;
    result->cleanup_attempted = result->allocations_owned != 0;
    for (index = BO_J72_STAGE_MAX_ALLOCATIONS; index > 0; --index) {
        struct bo_j72_stage_chunk *chunk = &result->chunks[index - 1U];
        if (!chunk->owned) continue;
        if (ops->fatal_uncertainty(ops->context)) break;
        if (!ops->zero(ops->context, chunk->virtual_address,
                BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            !ops->read(ops->context, chunk->virtual_address, scratch,
                BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            !all_zero(scratch, BO_J72_STAGE_CHUNK_BYTES)) break;
        chunk->zeroed = 1;
        if (!ops->free(ops->context, chunk->virtual_address,
                BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context)) break;
        chunk->freed = 1;
        ++result->allocations_freed;
        chunk->absent = ops->region_present(ops->context,
            chunk->virtual_address) == 0;
        if (!chunk->absent || ops->fatal_uncertainty(ops->context)) break;
        ++result->allocations_absent;
        chunk->owned = 0;
    }
    result->fatal_uncertainty = ops->fatal_uncertainty(ops->context) != 0;
    result->allocations_retained = 0;
    for (index = 0; index < BO_J72_STAGE_MAX_ALLOCATIONS; ++index)
        if (result->chunks[index].owned) ++result->allocations_retained;
    result->cleanup_complete = result->allocations_retained == 0 &&
        result->allocations_freed == result->allocations_owned &&
        result->allocations_absent == result->allocations_owned &&
        !result->fatal_uncertainty;
    return result->cleanup_complete;
}

int bo_j72_stage_payload_prepare(
    const struct bo_j72_stage_payload_config *config,
    const struct bo_j72_stage_payload_ops *ops,
    struct bo_j72_stage_payload_result *result)
{
    struct bo_sha256 source_sha, readback_sha;
    uint8_t source_digest[32], readback_digest[32];
    uint64_t image_offset = 0;
    uint32_t index, boot_args_index, adt_first;
    struct quarantined_chunk quarantine[64];
    uint32_t qcount = 0;
    int success = 0;
    clear_bytes(quarantine, sizeof(quarantine));
    if (result == 0) return -1;
    clear_bytes(result, sizeof(*result));
    if (!valid_ops(ops) || !valid_config(config)) return 0;
    boot_args_index = 1U + config->plan->payload_chunks;
    adt_first = boot_args_index +
        (config->plan->boot_args_separate_allocation ? 1U : 0U);
    for (index = 0; index < config->plan->allocation_count; ++index) {
        struct bo_j72_stage_chunk *chunk = &result->chunks[index];
        chunk->kind = index == 0 ? BO_J72_STAGE_TRANSITION :
            (index <= config->plan->payload_chunks ? BO_J72_STAGE_PAYLOAD :
            (config->plan->boot_args_separate_allocation &&
             index == boot_args_index ? BO_J72_STAGE_BOOT_ARGS :
             BO_J72_STAGE_ADT));
        result->failure_stage = 10;
        result->failure_index = index;
        ++result->allocations_requested;
        if (ops->fatal_uncertainty(ops->context)) goto finish;
        chunk->virtual_address = 0;
        chunk->physical_address = 0;
        for (;;) {
            chunk->virtual_address = 0;
            chunk->physical_address = 0;
            if (!ops->allocate(ops->context, BO_J72_STAGE_CHUNK_BYTES,
                    BO_J72_STAGE_CHUNK_BYTES, &chunk->virtual_address,
                    &chunk->physical_address)) break;
            if (!overlaps(chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES,
                    config->plan->image_physical,
                    config->plan->image_end - config->plan->image_physical)) break;
            if (qcount == 64U || !valid_quarantine(config, ops, result,
                    quarantine, qcount, chunk->virtual_address,
                    chunk->physical_address)) {
                chunk->owned = 1;
                ++result->allocations_owned;
                goto finish;
            }
            quarantine[qcount].va = chunk->virtual_address;
            quarantine[qcount].pa = chunk->physical_address;
            ++qcount;
            if (ops->fatal_uncertainty(ops->context)) goto finish;
        }
        if (chunk->virtual_address == 0 || chunk->physical_address == 0) {
            if (chunk->virtual_address != 0 || chunk->physical_address != 0) {
                chunk->owned = 1;
                ++result->allocations_owned;
            }
            goto finish;
        }
        chunk->owned = 1;
        ++result->allocations_owned;
        if (ops->fatal_uncertainty(ops->context)) goto finish;
        result->failure_stage = 11;
        if (!verify_allocation(config, ops, result, index)) goto finish;
        result->failure_stage = 12;
        if (!ops->zero(ops->context, chunk->virtual_address,
                BO_J72_STAGE_CHUNK_BYTES)) {
            ++result->zero_retries;
            if (ops->fatal_uncertainty(ops->context) ||
                !ops->zero(ops->context, chunk->virtual_address,
                    BO_J72_STAGE_CHUNK_BYTES)) goto finish;
        }
        if (ops->fatal_uncertainty(ops->context)) goto finish;
    }
    bo_sha256_init(&source_sha);
    bo_sha256_init(&readback_sha);
    for (index = 0; index < config->plan->payload_chunks; ++index) {
        struct bo_j72_stage_chunk *chunk = &result->chunks[index + 1U];
        uint64_t remaining = config->plan->image_bytes - image_offset;
        size_t source_bytes = remaining > BO_J72_STAGE_CHUNK_BYTES ?
            (size_t)BO_J72_STAGE_CHUNK_BYTES : (size_t)remaining;
        chunk->source_bytes = (uint32_t)source_bytes;
        result->failure_stage = 100;
        result->failure_index = index;
        if (ops->fatal_uncertainty(ops->context)) goto finish;
        clear_bytes(config->scratch, BO_J72_STAGE_CHUNK_BYTES);
        if (!config->image_reader(config->image_reader_context, image_offset,
                config->scratch, source_bytes)) goto finish;
        bo_sha256_update(&source_sha, config->scratch, source_bytes);
        if (!ops->write(ops->context, chunk->virtual_address,
                config->scratch, BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context)) goto finish;
        clear_bytes(config->scratch, BO_J72_STAGE_CHUNK_BYTES);
        if (!ops->read(ops->context, chunk->virtual_address,
                config->scratch, BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            !all_zero(config->scratch + source_bytes,
                BO_J72_STAGE_CHUNK_BYTES - source_bytes)) goto finish;
        bo_sha256_update(&readback_sha, config->scratch, source_bytes);
        ++result->payload_chunks_verified;
        image_offset += source_bytes;
    }
    bo_sha256_final(&source_sha, source_digest);
    bo_sha256_final(&readback_sha, readback_digest);
    copy_bytes(result->source_sha256, source_digest, sizeof(source_digest));
    copy_bytes(result->readback_sha256, readback_digest,
        sizeof(readback_digest));
    result->source_sha256_pass = image_offset == config->plan->image_bytes &&
        same_bytes(source_digest, config->asset->image_sha256,
            sizeof(source_digest));
    result->readback_sha256_pass = result->source_sha256_pass &&
        same_bytes(readback_digest, config->asset->image_sha256,
            sizeof(readback_digest));
    if (!result->readback_sha256_pass) goto finish;

    if (config->plan->boot_args_separate_allocation) {
        struct bo_j72_stage_chunk *chunk = &result->chunks[boot_args_index];
        chunk->source_bytes = (uint32_t)config->boot_args_bytes;
        if (!ops->write(ops->context, chunk->virtual_address,
                config->boot_args, config->boot_args_bytes) ||
            ops->fatal_uncertainty(ops->context) ||
            !ops->read(ops->context, chunk->virtual_address,
                config->scratch, config->boot_args_bytes) ||
            ops->fatal_uncertainty(ops->context) ||
            !same_bytes(config->scratch, config->boot_args,
                config->boot_args_bytes)) goto finish;
    } else {
        struct bo_j72_stage_chunk *chunk =
            &result->chunks[config->plan->payload_chunks];
        uint64_t address = chunk->virtual_address +
            config->plan->inline_boot_args_offset;
        if (!ops->write(ops->context, address, config->boot_args,
                config->boot_args_bytes) ||
            ops->fatal_uncertainty(ops->context) ||
            !ops->read(ops->context, address, config->scratch,
                config->boot_args_bytes) ||
            ops->fatal_uncertainty(ops->context) ||
            !same_bytes(config->scratch, config->boot_args,
                config->boot_args_bytes)) goto finish;
    }

    for (index = 0; index < config->plan->adt_chunks; ++index) {
        struct bo_j72_stage_chunk *chunk = &result->chunks[adt_first + index];
        size_t offset = (size_t)index * (size_t)BO_J72_STAGE_CHUNK_BYTES;
        size_t source_bytes = config->adt_bytes - offset;
        if (source_bytes > BO_J72_STAGE_CHUNK_BYTES)
            source_bytes = BO_J72_STAGE_CHUNK_BYTES;
        chunk->source_bytes = (uint32_t)source_bytes;
        clear_bytes(config->scratch, BO_J72_STAGE_CHUNK_BYTES);
        copy_bytes(config->scratch, config->adt + offset, source_bytes);
        if (!ops->write(ops->context, chunk->virtual_address,
                config->scratch, BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context)) goto finish;
        clear_bytes(config->scratch, BO_J72_STAGE_CHUNK_BYTES);
        if (!ops->read(ops->context, chunk->virtual_address,
                config->scratch, BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            !same_bytes(config->scratch, config->adt + offset, source_bytes) ||
            !all_zero(config->scratch + source_bytes,
                BO_J72_STAGE_CHUNK_BYTES - source_bytes)) goto finish;
        ++result->adt_chunks_verified;
    }
    for (index = 1; index < config->plan->allocation_count; ++index) {
        result->failure_stage = 300;
        result->failure_index = index;
        if (!ops->publish_data(ops->context,
                result->chunks[index].virtual_address,
                BO_J72_STAGE_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context)) goto finish;
        result->chunks[index].published = 1;
        ++result->allocations_published;
    }
    result->prepared = result->allocations_verified ==
            config->plan->allocation_count &&
        result->pages_translated == config->plan->allocation_count * 16U &&
        result->payload_chunks_verified == config->plan->payload_chunks &&
        result->adt_chunks_verified == config->plan->adt_chunks &&
        result->allocations_published + 1U == config->plan->allocation_count;
    success = result->prepared;
    if (success) {
        result->failure_stage = 0;
        result->failure_index = 0;
    }
finish:
    if (!release_quarantine(ops, quarantine, qcount)) {
        success = 0;
        result->prepared = 0;
    }
    result->fatal_uncertainty = ops->fatal_uncertainty(ops->context) != 0;
    if (!success) (void)bo_j72_stage_payload_cancel(ops, result,
        config->scratch, config->scratch_bytes);
    result->allocations_retained = 0;
    for (index = 0; index < BO_J72_STAGE_MAX_ALLOCATIONS; ++index)
        if (result->chunks[index].owned) ++result->allocations_retained;
    return 0;
}

#include "stage_ibec_scatter.h"

#include "../common/sha256.h"

#define BO_J72_IBEC_QUARANTINE_CAP 128U

static const uint8_t configured_image_sha256[32] = {
    0x76,0x2c,0xc0,0x8e,0xbd,0x5f,0xc3,0x15,
    0xd3,0x90,0x98,0x83,0x9d,0x0f,0x38,0x20,
    0x2c,0x2d,0x83,0x10,0x5d,0x1c,0x17,0xe6,
    0x0e,0x6d,0x8d,0xa1,0x60,0x27,0x0d,0x02,
};

static void clear_bytes(void *pointer, size_t bytes)
{
    uint8_t *value = pointer;
    size_t index;
    if (!pointer) return;
    for (index = 0; index < bytes; ++index) value[index] = 0;
}

static int same_bytes(const void *first, const void *second, size_t bytes)
{
    const uint8_t *left = first, *right = second;
    size_t index;
    for (index = 0; index < bytes; ++index)
        if (left[index] != right[index]) return 0;
    return 1;
}

static int all_zero(const void *input, size_t bytes)
{
    const uint8_t *value = input;
    size_t index;
    for (index = 0; index < bytes; ++index)
        if (value[index]) return 0;
    return 1;
}

static int add_ok(uint64_t left, uint64_t right, uint64_t *sum)
{
    if (!sum || left > UINT64_MAX - right) return 0;
    *sum = left + right;
    return 1;
}

static int contains(uint64_t outer, uint64_t outer_bytes,
    uint64_t inner, uint64_t inner_bytes)
{
    uint64_t outer_end, inner_end;
    return outer_bytes && inner_bytes && add_ok(outer, outer_bytes, &outer_end) &&
        add_ok(inner, inner_bytes, &inner_end) && inner >= outer &&
        inner_end <= outer_end;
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
    return ops && ops->allocate && ops->region_owns && ops->translate &&
        ops->write && ops->read && ops->zero && ops->publish_data &&
        ops->free && ops->region_present && ops->fatal_uncertainty;
}

static void hash_bytes(const void *input, size_t bytes, uint8_t output[32])
{
    struct bo_sha256 sha;
    bo_sha256_init(&sha);
    bo_sha256_update(&sha, input, bytes);
    bo_sha256_final(&sha, output);
}

static int valid_config(const struct bo_j72_ibec_scatter_config *config,
    const struct bo_j72_stage_payload_ops *ops)
{
    uint8_t digest[32];
    uint32_t index;
    const struct bo_j72_stage_plan *plan;
    const struct bo_j72_stage_payload_result *payload;
    if (!config || !(plan = config->plan) || !(payload = config->payload) ||
        !config->image || config->image_bytes != BO_J72_IBEC_SCATTER_IMAGE_BYTES ||
        !config->scratch ||
        config->scratch_bytes != BO_J72_IBEC_SCATTER_CHUNK_BYTES ||
        !config->physical_bytes || !valid_ops(ops) || !payload->prepared ||
        payload->fatal_uncertainty || !plan->allocation_count ||
        payload->allocations_owned != plan->allocation_count ||
        payload->allocations_retained != plan->allocation_count ||
        payload->allocations_published != plan->allocation_count)
        return 0;
    for (index = 0; index < plan->allocation_count; ++index) {
        const struct bo_j72_stage_chunk *chunk = &payload->chunks[index];
        if (!chunk->owned || !chunk->verified || !chunk->published ||
            chunk->freed || chunk->absent ||
            overlaps(chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES,
                BO_J72_IBEC_STOCK_SOURCE, BO_J72_IBEC_SCATTER_BYTES) ||
            overlaps(chunk->physical_address, BO_J72_STAGE_CHUNK_BYTES,
                BO_J72_IBEC_STOCK_ARENA, BO_J72_IBEC_STOCK_ARENA_BYTES))
            return 0;
    }
    hash_bytes(config->image, config->image_bytes, digest);
    return same_bytes(digest, configured_image_sha256, sizeof(digest));
}

static int verify_chunk(const struct bo_j72_ibec_scatter_config *config,
    const struct bo_j72_stage_payload_ops *ops,
    struct bo_j72_ibec_scatter_result *result, uint32_t index)
{
    struct bo_j72_stage_chunk *chunk = &result->chunks[index];
    uint32_t page, prior;
    uint64_t translated;
    if ((chunk->virtual_address >> 48) != UINT64_C(0xffff) ||
        (chunk->virtual_address & (BO_J72_IBEC_SCATTER_CHUNK_BYTES - 1U)) ||
        (chunk->physical_address & (BO_J72_IBEC_SCATTER_CHUNK_BYTES - 1U)) ||
        !contains(config->physical_base, config->physical_bytes,
            chunk->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
        !ops->region_owns(ops->context, chunk->virtual_address,
            BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
        overlaps(chunk->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            config->plan->patch_page, BO_J72_STAGE_PAGE_BYTES) ||
        overlaps(chunk->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            config->plan->image_physical,
            config->plan->image_end - config->plan->image_physical) ||
        overlaps(chunk->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            BO_J72_IBEC_STOCK_SOURCE, BO_J72_IBEC_SCATTER_BYTES) ||
        overlaps(chunk->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            BO_J72_IBEC_STOCK_ARENA, BO_J72_IBEC_STOCK_ARENA_BYTES)) return 0;
    for (page = 0; page < 16U; ++page) {
        uint64_t offset = (uint64_t)page * BO_J72_STAGE_PAGE_BYTES;
        if (!ops->translate(ops->context, chunk->virtual_address + offset,
                &translated) || translated != chunk->physical_address + offset)
            return 0;
        ++result->pages_translated;
    }
    for (prior = 0; prior < config->plan->allocation_count; ++prior) {
        const struct bo_j72_stage_chunk *old = &config->payload->chunks[prior];
        if (!old->owned || !old->verified || !old->published || old->freed ||
            old->absent ||
            overlaps(chunk->virtual_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->virtual_address, BO_J72_STAGE_CHUNK_BYTES) ||
            overlaps(chunk->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->physical_address, BO_J72_STAGE_CHUNK_BYTES)) return 0;
    }
    for (prior = 0; prior < index; ++prior) {
        const struct bo_j72_stage_chunk *old = &result->chunks[prior];
        if (overlaps(chunk->virtual_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->virtual_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            overlaps(chunk->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES)) return 0;
    }
    chunk->verified = 1;
    ++result->allocations_verified;
    return !ops->fatal_uncertainty(ops->context);
}

struct quarantined_chunk {
    uint64_t va;
    uint64_t pa;
};

static int collides_with_preserved(const struct bo_j72_ibec_scatter_config *config,
    uint64_t pa)
{
    return overlaps(pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            config->plan->image_physical,
            config->plan->image_end - config->plan->image_physical) ||
        overlaps(pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            BO_J72_IBEC_STOCK_SOURCE, BO_J72_IBEC_SCATTER_BYTES) ||
        overlaps(pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            BO_J72_IBEC_STOCK_ARENA, BO_J72_IBEC_STOCK_ARENA_BYTES);
}

static int valid_quarantine(const struct bo_j72_ibec_scatter_config *config,
    const struct bo_j72_stage_payload_ops *ops,
    const struct bo_j72_ibec_scatter_result *result,
    const struct quarantined_chunk quarantine[BO_J72_IBEC_QUARANTINE_CAP], uint32_t qcount,
    uint64_t va, uint64_t pa)
{
    uint32_t page, prior;
    uint64_t translated;
    if (ops->fatal_uncertainty(ops->context) ||
        (va >> 48) != UINT64_C(0xffff) ||
        (va & (BO_J72_IBEC_SCATTER_CHUNK_BYTES - 1U)) != 0 ||
        (pa & (BO_J72_IBEC_SCATTER_CHUNK_BYTES - 1U)) != 0 ||
        !contains(config->physical_base, config->physical_bytes,
            pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
        !ops->region_owns(ops->context, va, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
        overlaps(pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
            config->plan->patch_page, BO_J72_STAGE_PAGE_BYTES)) return 0;
    for (page = 0; page < 16U; ++page) {
        uint64_t offset = (uint64_t)page * BO_J72_STAGE_PAGE_BYTES;
        if (!ops->translate(ops->context, va + offset, &translated) ||
            translated != pa + offset) return 0;
    }
    for (prior = 0; prior < qcount; ++prior)
        if (overlaps(va, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                quarantine[prior].va, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            overlaps(pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                quarantine[prior].pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES)) return 0;
    for (prior = 0; prior < config->plan->allocation_count; ++prior) {
        const struct bo_j72_stage_chunk *old = &config->payload->chunks[prior];
        if (old->owned && (overlaps(va, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->virtual_address, BO_J72_STAGE_CHUNK_BYTES) ||
            overlaps(pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->physical_address, BO_J72_STAGE_CHUNK_BYTES))) return 0;
    }
    for (prior = 0; prior < BO_J72_IBEC_SCATTER_CHUNKS; ++prior) {
        const struct bo_j72_stage_chunk *old = &result->chunks[prior];
        if (old->owned && (overlaps(va, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->virtual_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            overlaps(pa, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                old->physical_address, BO_J72_IBEC_SCATTER_CHUNK_BYTES))) return 0;
    }
    return !ops->fatal_uncertainty(ops->context);
}

static int release_quarantine(const struct bo_j72_stage_payload_ops *ops,
    struct quarantined_chunk quarantine[BO_J72_IBEC_QUARANTINE_CAP], uint32_t qcount,
    uint8_t *scratch)
{
    uint32_t index;
    for (index = qcount; index > 0; --index) {
        uint64_t va = quarantine[index - 1U].va;
        if (ops->fatal_uncertainty(ops->context) ||
            !ops->zero(ops->context, va, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            !ops->read(ops->context, va, scratch,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            !all_zero(scratch, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            !ops->free(ops->context, va, BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            ops->fatal_uncertainty(ops->context) ||
            ops->region_present(ops->context, va)) return 0;
    }
    return 1;
}

int bo_j72_ibec_scatter_cancel(const struct bo_j72_stage_payload_ops *ops,
    struct bo_j72_ibec_scatter_result *result,
    uint8_t *scratch, size_t scratch_bytes)
{
    uint32_t index;
    if (!valid_ops(ops) || !result || !scratch ||
        scratch_bytes != BO_J72_IBEC_SCATTER_CHUNK_BYTES) return 0;
    result->prepared = 0;
    result->cleanup_attempted = result->allocations_owned != 0;
    for (index = BO_J72_IBEC_SCATTER_CHUNKS; index > 0; --index) {
        struct bo_j72_stage_chunk *chunk = &result->chunks[index - 1U];
        if (!chunk->owned) continue;
        if (ops->fatal_uncertainty(ops->context) ||
            !ops->zero(ops->context, chunk->virtual_address,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            !ops->read(ops->context, chunk->virtual_address, scratch,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            !all_zero(scratch, BO_J72_IBEC_SCATTER_CHUNK_BYTES)) break;
        chunk->zeroed = 1;
        if (!ops->free(ops->context, chunk->virtual_address,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES)) break;
        chunk->freed = 1;
        ++result->allocations_freed;
        chunk->absent = !ops->region_present(ops->context,
            chunk->virtual_address);
        if (!chunk->absent || ops->fatal_uncertainty(ops->context)) break;
        ++result->allocations_absent;
        chunk->owned = 0;
    }
    result->allocations_retained = 0;
    for (index = 0; index < BO_J72_IBEC_SCATTER_CHUNKS; ++index)
        if (result->chunks[index].owned) ++result->allocations_retained;
    result->fatal_uncertainty = ops->fatal_uncertainty(ops->context) != 0;
    result->cleanup_complete = result->allocations_retained == 0 &&
        result->allocations_freed == result->allocations_owned &&
        result->allocations_absent == result->allocations_owned &&
        !result->fatal_uncertainty;
    return result->cleanup_complete;
}

int bo_j72_ibec_scatter_prepare(
    const struct bo_j72_ibec_scatter_config *config,
    const struct bo_j72_stage_payload_ops *ops,
    struct bo_j72_ibec_scatter_result *result)
{
    struct bo_sha256 readback;
    uint32_t index;
    uint64_t image_offset = 0;
    struct quarantined_chunk quarantine[BO_J72_IBEC_QUARANTINE_CAP];
    uint32_t qcount = 0;
    int success = 0;
    clear_bytes(quarantine, sizeof(quarantine));
    if (!result) return -1;
    clear_bytes(result, sizeof(*result));
    result->failure_stage = 10;
    if (!valid_config(config, ops) || ops->fatal_uncertainty(ops->context))
        goto finish;
    hash_bytes(config->image, config->image_bytes, result->expected_sha256);
    bo_sha256_init(&readback);
    for (index = 0; index < BO_J72_IBEC_SCATTER_CHUNKS; ++index) {
        struct bo_j72_stage_chunk *chunk = &result->chunks[index];
        uint64_t remaining = BO_J72_IBEC_SCATTER_IMAGE_BYTES - image_offset;
        size_t source_bytes = remaining > BO_J72_IBEC_SCATTER_CHUNK_BYTES ?
            BO_J72_IBEC_SCATTER_CHUNK_BYTES : (size_t)remaining;
        result->failure_index = index;
        result->failure_stage = 20;
        for (;;) {
            chunk->virtual_address = 0;
            chunk->physical_address = 0;
            if (!ops->allocate(ops->context, BO_J72_IBEC_SCATTER_CHUNK_BYTES,
                    BO_J72_IBEC_SCATTER_CHUNK_BYTES, &chunk->virtual_address,
                    &chunk->physical_address)) break;
            if (!collides_with_preserved(config, chunk->physical_address)) break;
            if (qcount == BO_J72_IBEC_QUARANTINE_CAP || !valid_quarantine(config, ops, result,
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
        if (!chunk->virtual_address || !chunk->physical_address) {
            if (chunk->virtual_address || chunk->physical_address) {
                chunk->owned = 1;
                ++result->allocations_owned;
            }
            goto finish;
        }
        chunk->owned = 1;
        ++result->allocations_owned;
        result->failure_stage = 30;
        if (!verify_chunk(config, ops, result, index)) goto finish;
        result->failure_stage = 40;
        if (!ops->zero(ops->context, chunk->virtual_address,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES)) goto finish;
        clear_bytes(config->scratch, BO_J72_IBEC_SCATTER_CHUNK_BYTES);
        for (size_t byte = 0; byte < source_bytes; ++byte)
            config->scratch[byte] = config->image[image_offset + byte];
        if (!ops->write(ops->context, chunk->virtual_address,
                config->scratch, BO_J72_IBEC_SCATTER_CHUNK_BYTES)) goto finish;
        clear_bytes(config->scratch, BO_J72_IBEC_SCATTER_CHUNK_BYTES);
        if (!ops->read(ops->context, chunk->virtual_address, config->scratch,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES) ||
            !same_bytes(config->scratch, config->image + image_offset,
                source_bytes) ||
            !all_zero(config->scratch + source_bytes,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES - source_bytes)) goto finish;
        bo_sha256_update(&readback, config->scratch, source_bytes);
        chunk->source_bytes = (uint32_t)source_bytes;
        ++result->chunks_verified;
        image_offset += source_bytes;
        result->failure_stage = 50;
        if (!ops->publish_data(ops->context, chunk->virtual_address,
                BO_J72_IBEC_SCATTER_CHUNK_BYTES)) goto finish;
        chunk->published = 1;
        ++result->allocations_published;
    }
    bo_sha256_final(&readback, result->readback_sha256);
    if (image_offset != BO_J72_IBEC_SCATTER_IMAGE_BYTES ||
        !same_bytes(result->expected_sha256, result->readback_sha256, 32))
        goto finish;
    result->prepared = result->allocations_owned == BO_J72_IBEC_SCATTER_CHUNKS &&
        result->allocations_verified == BO_J72_IBEC_SCATTER_CHUNKS &&
        result->allocations_published == BO_J72_IBEC_SCATTER_CHUNKS &&
        result->pages_translated == BO_J72_IBEC_SCATTER_CHUNKS * 16U &&
        result->chunks_verified == BO_J72_IBEC_SCATTER_CHUNKS;
    success = result->prepared;
    if (success) {
        result->failure_stage = 0;
        result->failure_index = 0;
    }
finish:
    if (valid_ops(ops) && config && config->scratch &&
        !release_quarantine(ops, quarantine, qcount, config->scratch)) {
        success = 0;
        result->prepared = 0;
    }
    result->fatal_uncertainty = ops && ops->fatal_uncertainty ?
        ops->fatal_uncertainty(ops->context) != 0 : 0;
    if (!success && valid_ops(ops) && config && config->scratch)
        (void)bo_j72_ibec_scatter_cancel(ops, result, config->scratch,
            config->scratch_bytes);
    result->allocations_retained = 0;
    for (index = 0; index < BO_J72_IBEC_SCATTER_CHUNKS; ++index)
        if (result->chunks[index].owned) ++result->allocations_retained;
    return 0;
}

#define main payload_test_main
#include "test_stage_payload_v95.c"
#undef main
#include "stage_ibec_scatter.h"

static void fake_payload(const struct bo_j72_stage_plan *plan,
    struct bo_j72_stage_payload_result *payload)
{
    uint32_t i;
    memset(payload, 0, sizeof(*payload));
    payload->prepared = 1;
    payload->allocations_owned = plan->allocation_count;
    payload->allocations_retained = plan->allocation_count;
    payload->allocations_published = plan->allocation_count;
    for (i = 0; i < plan->allocation_count; ++i) {
        struct bo_j72_stage_chunk *chunk = &payload->chunks[i];
        chunk->virtual_address = UINT64_C(0xffff000200000000) +
            (uint64_t)i * BO_J72_STAGE_CHUNK_BYTES;
        chunk->physical_address = UINT64_C(0x808000000) +
            (uint64_t)i * BO_J72_STAGE_CHUNK_BYTES;
        chunk->owned = chunk->verified = chunk->published = 1;
    }
}

static void all_released(const struct mock *mock)
{
    uint32_t i;
    for (i = 0; i < mock->count; ++i)
        assert(!mock->allocations[i].present && !mock->allocations[i].data);
}

int main(int argc, char **argv)
{
    struct bo_amethyst_metadata metadata;
    struct bo_live_snapshot snapshot;
    struct bo_boot_asset_manifest manifest;
    struct bo_j72_stage_plan plan;
    struct bo_j72_stage_payload_result payload;
    struct bo_j72_ibec_scatter_config config;
    struct bo_j72_ibec_scatter_result result;
    struct mock success = {0}, full = {0}, alloc_error = {0}, release_error = {0};
    struct bo_j72_stage_payload_ops ops;
    uint8_t *asset, *image, *scratch, *manifest_data;
    size_t asset_bytes, image_bytes, manifest_bytes;
    char error[128];
    assert(argc == 4);
    asset = read_file(argv[1], &asset_bytes);
    manifest_data = read_file(argv[2], &manifest_bytes);
    image = read_file(argv[3], &image_bytes);
    assert(manifest_bytes == sizeof(manifest));
    memcpy(&manifest, manifest_data, sizeof(manifest));
    assert(image_bytes == BO_J72_IBEC_SCATTER_IMAGE_BYTES &&
        asset_bytes == manifest.image_bytes);
    snapshot_inputs(&metadata, &snapshot);
    assert(bo_plan_j72_stage(&metadata, &snapshot, &manifest, &plan,
        error, sizeof(error)) == 0);
    fake_payload(&plan, &payload);
    scratch = malloc(BO_J72_IBEC_SCATTER_CHUNK_BYTES);
    assert(scratch);
    config = (struct bo_j72_ibec_scatter_config){
        &plan, &payload, image, image_bytes, scratch,
        BO_J72_IBEC_SCATTER_CHUNK_BYTES, PHYS_BASE, PHYS_BYTES,
    };

    success.collide_first = 2;
    ops = operations(&success);
    assert(bo_j72_ibec_scatter_prepare(&config, &ops, &result) == 0);
    assert(result.prepared && success.count == BO_J72_IBEC_SCATTER_CHUNKS + 2);
    assert(!success.allocations[0].present && !success.allocations[1].present);
    assert(bo_j72_ibec_scatter_cancel(&ops, &result, scratch,
        BO_J72_IBEC_SCATTER_CHUNK_BYTES));
    all_released(&success);

    full.collide_first = 129;
    ops = operations(&full);
    assert(bo_j72_ibec_scatter_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && full.count == 129 && result.cleanup_complete);
    all_released(&full);

    alloc_error.collide_first = 2;
    alloc_error.allocate_fail_at = 3;
    ops = operations(&alloc_error);
    assert(bo_j72_ibec_scatter_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && alloc_error.count == 2);
    all_released(&alloc_error);

    release_error.collide_first = 2;
    release_error.zero_fail_at = BO_J72_IBEC_SCATTER_CHUNKS + 1;
    ops = operations(&release_error);
    assert(bo_j72_ibec_scatter_prepare(&config, &ops, &result) == 0);
    assert(!result.prepared && result.cleanup_complete &&
        release_error.count == BO_J72_IBEC_SCATTER_CHUNKS + 2);
    /* A failed zero retains the quarantined allocation for explicit recovery. */
    assert(release_error.allocations[1].present);
    force_free(&release_error);

    free(asset); free(manifest_data); free(image); free(scratch);
    puts("V100_IBEC_QUARANTINE_TEST_PASS");
    return 0;
}

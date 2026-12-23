#include "owned_entry_terminal_target_replace_v13.h"

#include "../common/sha256.h"
#include "../candidate-route-a-native-main-gate/cold_main_scatter_guard.h"
#include "v43_el1_snapshot.h"

extern const unsigned char bo_j72_v71_vector_blob[2048];

static struct v43_el1_snapshot v43_active_snap;
static uint32_t v43_active_snap_valid;
static uint64_t v43_live_signed_va;

int bo_j72_v43_set_live_signed_va(uint64_t va)
{
    if (va < UINT64_C(0xfffffff0075a5848) ||
        ((va - UINT64_C(0xfffffff0075a5848)) & UINT64_C(0x1fffff))) {
        v43_live_signed_va = 0;
        return 0;
    }
    v43_live_signed_va = va;
    return 1;
}

static int v43_verify_snap(const struct v43_el1_snapshot *snap, uint64_t expected_target_pa)
{
    uint8_t digest[32];
    struct bo_sha256 sha;
    size_t i;
    uint8_t diff = 0;
    if (!snap) return 0;
    if (snap->magic0 != V43_SNAP_MAGIC0 || snap->magic1 != V43_SNAP_MAGIC1 ||
        snap->current_el != V43_CAPTURE_CURRENTEL_EL1 ||
        snap->marker != V43_CAPTURE_MARKER ||
        snap->ttbr1_el1 == 0 || snap->vbar_el1 == 0 ||
        (snap->sctlr_el1 & UINT64_C(1)) == 0 ||
        snap->ttbr1_read_ok != 1U || snap->ttbr1_nonzero_count == 0)
        return 0;
    if (expected_target_pa != 0 && snap->target_pa != expected_target_pa)
        return 0;
    bo_sha256_init(&sha);
    bo_sha256_update(&sha, snap, offsetof(struct v43_el1_snapshot, snap_sha256));
    bo_sha256_final(&sha, digest);
    for (i = 0; i < 32U; ++i) diff |= digest[i] ^ snap->snap_sha256[i];
    return diff == 0;
}

int bo_j72_v43_set_captured_snapshot(const struct v43_el1_snapshot *snap)
{
    const uint8_t *in;
    uint8_t *dst;
    size_t i;
    v43_active_snap_valid = 0;
    if (!v43_verify_snap(snap, 0)) return 0;
    in = (const uint8_t *)snap;
    dst = (uint8_t *)&v43_active_snap;
    for (i = 0; i < sizeof(v43_active_snap); ++i) dst[i] = in[i];
    v43_active_snap_valid = 1U;
    return 1;
}

void bo_j72_v43_clear_captured_snapshot(void)
{
    uint8_t *dst = (uint8_t *)&v43_active_snap;
    size_t i;
    for (i = 0; i < sizeof(v43_active_snap); ++i) dst[i] = 0;
    v43_active_snap_valid = 0;
    v43_live_signed_va = 0;
}

#define PAGE_BYTES UINT64_C(4096)
#define ALLOCATION_BYTES BO_J72_STAGE_BRIDGE_BYTES
#define CHUNK_BYTES BO_J72_IBEC_SCATTER_CHUNK_BYTES
#define CHUNKS BO_J72_IBEC_SCATTER_CHUNKS
#define EXPECTED_IMAGE_PA UINT64_C(0x80c000000)
#define EXPECTED_LOADER_PA UINT64_C(0x80c000800)
/* V24: boot_args_pa is validated dynamically as align_up(image_pa + image_bytes, PAGE_BYTES). */
#define RETIRED_PREFIX_END UINT64_C(0x80d000000)

#define ADT_MAX_DEPTH 24U
#define ADT_MAX_NODES 8192U
#define ADT_MAX_PROPS 65536U
#define ADT_MAX_CHUNKS 32U

/* Pinned V71 signed-XNU target blob (4096 bytes). */
static const uint8_t v13_blob_sha256[32] = {
    0xe2, 0x6c, 0xd9, 0x91, 0x93, 0x27, 0x49, 0xc2, 0xd3, 0x3a, 0x7e, 0xc6, 0x13, 0x4e, 0xc1, 0xf5, 0xb1, 0x63, 0x39, 0x66, 0x97, 0xe4, 0xce, 0x26, 0x60, 0x85, 0x12, 0xf7, 0x78, 0x85, 0x34, 0xbd
};

#define V71_SIGNED_SITE_PA UINT64_C(0x803ba5848)
#define V71_RETURN_OFFSET UINT64_C(0x904)
static const uint8_t v71_site_window[16] = {
    0x00, 0x0a, 0x00, 0xb5, 0x00, 0x06, 0xa0, 0xd2,
    0x40, 0x10, 0x18, 0xd5, 0x64, 0x28, 0x42, 0xf9,
};
static const uint8_t v71_vector_sha256[32] = {
    0x6b, 0xe7, 0x78, 0xfa, 0x53, 0x03, 0x9b, 0x2f,
    0xcc, 0x5e, 0x13, 0x7b, 0x27, 0x4e, 0x0b, 0x9a,
    0xfd, 0x89, 0x83, 0xdd, 0x2c, 0x70, 0x91, 0x65,
    0xb6, 0x89, 0x68, 0xd4, 0x04, 0x66, 0x09, 0x1c,
};

/* Pinned V43-USB iBEC scatter digest (reused by V5 orchestrator; V13 never executes iBEC). */
static const uint8_t current_root_ibec_sha256[32] = {
    0x76, 0x2c, 0xc0, 0x8e, 0xbd, 0x5f, 0xc3, 0x15,
    0xd3, 0x90, 0x98, 0x83, 0x9d, 0x0f, 0x38, 0x20,
    0x2c, 0x2d, 0x83, 0x10, 0x5d, 0x1c, 0x17, 0xe6,
    0x0e, 0x6d, 0x8d, 0xa1, 0x60, 0x27, 0x0d, 0x02,
};

static void clear(void *pointer, size_t count)
{
    uint8_t *bytes = pointer;
    size_t index;
    for (index = 0; index < count; ++index) bytes[index] = 0;
}

static int same(const uint8_t *left, const uint8_t *right, size_t count)
{
    size_t index;
    uint8_t diff = 0;
    for (index = 0; index < count; ++index) diff |= left[index] ^ right[index];
    return diff == 0;
}

static int all_zero(const uint8_t *bytes, size_t count)
{
    size_t index;
    uint8_t value = 0;
    for (index = 0; index < count; ++index) value |= bytes[index];
    return value == 0;
}

static int overlaps(uint64_t a, uint64_t a_bytes, uint64_t b, uint64_t b_bytes)
{
    if (!a_bytes || !b_bytes || a > UINT64_MAX - a_bytes ||
        b > UINT64_MAX - b_bytes) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static void hash_bytes(const uint8_t *data, size_t count, uint8_t digest[32])
{
    struct bo_sha256 state;
    bo_sha256_init(&state);
    bo_sha256_update(&state, data, count);
    bo_sha256_final(&state, digest);
}

static uint32_t load32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8U) |
        ((uint32_t)bytes[2] << 16U) | ((uint32_t)bytes[3] << 24U);
}

static uint64_t load64(const uint8_t *bytes)
{
    uint64_t value = 0;
    unsigned index;
    for (index = 0; index < 8U; ++index)
        value |= (uint64_t)bytes[index] << (index * 8U);
    return value;
}

static void store32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8U);
    bytes[2] = (uint8_t)(value >> 16U);
    bytes[3] = (uint8_t)(value >> 24U);
}

static void store64(uint8_t *bytes, uint64_t value)
{
    unsigned index;
    for (index = 0; index < 8U; ++index)
        bytes[index] = (uint8_t)(value >> (index * 8U));
}

static uint64_t xor64(const uint8_t *bytes, size_t count)
{
    uint64_t value = 0;
    size_t offset;
    for (offset = 0; offset < count; offset += 8U)
        value ^= load64(bytes + offset);
    return value;
}

static int cstr_eq_fixed(const uint8_t *buf, size_t cap, const char *lit)
{
    size_t i = 0;
    while (i < cap) {
        uint8_t c = (uint8_t)lit[i];
        if (buf[i] != c) return 0;
        if (c == 0) return 1;
        ++i;
    }
    return lit[i] == 0;
}

struct adt_reader {
    const struct bo_j72_stage_bridge_ops *ops;
    uint64_t chunk_va[ADT_MAX_CHUNKS];
    uint32_t chunk_len[ADT_MAX_CHUNKS];
    uint32_t chunk_count;
    uint64_t total_bytes;
    uint64_t pos;
};

static int adt_read_bytes(struct adt_reader *r, uint8_t *dst, uint32_t count)
{
    uint32_t done = 0;
    if (count > r->total_bytes || r->pos > r->total_bytes - count)
        return 0;
    while (done < count) {
        uint64_t cur = r->pos;
        uint64_t acc = 0;
        uint32_t ci;
        int found = 0;
        for (ci = 0; ci < r->chunk_count; ++ci) {
            if (cur < acc + r->chunk_len[ci]) {
                uint64_t in_chunk = cur - acc;
                uint32_t avail = r->chunk_len[ci] - (uint32_t)in_chunk;
                uint32_t take = count - done;
                if (take > avail) take = avail;
                if (!r->ops->read(r->ops->context,
                        r->chunk_va[ci] + in_chunk, dst + done, take) ||
                    r->ops->fatal_uncertainty(r->ops->context))
                    return 0;
                r->pos += take;
                done += take;
                found = 1;
                break;
            }
            acc += r->chunk_len[ci];
        }
        if (!found) return 0;
    }
    return 1;
}

static int adt_skip_bytes(struct adt_reader *r, uint32_t count)
{
    if (count > r->total_bytes || r->pos > r->total_bytes - count)
        return 0;
    r->pos += count;
    return 1;
}

int bo_j72_v13_extract_otgphy_tunables(
    const struct bo_j72_stage_payload_result *payload,
    const struct bo_j72_stage_bridge_ops *ops,
    uint32_t *cfg0_out,
    uint32_t *cfg1_out)
{
    struct adt_reader reader;
    uint32_t rem_children[ADT_MAX_DEPTH];
    uint32_t depth = 0;
    uint32_t nodes_seen = 0;
    uint32_t props_seen = 0;
    int arm_io_depth = -1;
    uint32_t i;

    if (!payload || !ops || !ops->read || !ops->region_owns ||
        !ops->fatal_uncertainty || !cfg0_out || !cfg1_out ||
        !payload->prepared || payload->fatal_uncertainty ||
        payload->allocations_requested < 4U ||
        payload->allocations_requested > BO_J72_STAGE_MAX_ALLOCATIONS)
        return 0;

    *cfg0_out = 0;
    *cfg1_out = 0;
    clear(&reader, sizeof(reader));
    reader.ops = ops;

    for (i = 0; i < payload->allocations_requested; ++i) {
        const struct bo_j72_stage_chunk *c = &payload->chunks[i];
        if (c->kind != BO_J72_STAGE_ADT) continue;
        if (!c->owned || !c->verified || !c->published || c->freed ||
            c->absent || c->source_bytes == 0 ||
            c->source_bytes > BO_J72_STAGE_CHUNK_BYTES ||
            reader.chunk_count >= ADT_MAX_CHUNKS ||
            !ops->region_owns(ops->context, c->virtual_address,
                BO_J72_STAGE_CHUNK_BYTES))
            return 0;
        reader.chunk_va[reader.chunk_count] = c->virtual_address;
        reader.chunk_len[reader.chunk_count] = c->source_bytes;
        reader.total_bytes += c->source_bytes;
        reader.chunk_count++;
    }
    if (reader.chunk_count == 0 || reader.total_bytes < 8U)
        return 0;

    /* Iterative pre-order walk of flattened XNU ADT. */
    for (;;) {
        uint8_t hdr[8];
        uint32_t n_props, n_children, p;
        int is_arm_io = 0;
        int is_otgphy = 0;
        int have_cfg0 = 0, have_cfg1 = 0;
        uint32_t cfg0 = 0, cfg1 = 0;

        if (++nodes_seen > ADT_MAX_NODES) return 0;
        if (!adt_read_bytes(&reader, hdr, 8U)) return 0;
        n_props = load32(hdr);
        n_children = load32(hdr + 4U);
        if (n_props > 4096U || n_children > 4096U) return 0;

        for (p = 0; p < n_props; ++p) {
            uint8_t phdr[36];
            uint32_t raw_len, len, padded;
            if (++props_seen > ADT_MAX_PROPS) return 0;
            if (!adt_read_bytes(&reader, phdr, 36U)) return 0;
            raw_len = load32(phdr + 32U);
            len = raw_len & UINT32_C(0x7fffffff);
            if (len > reader.total_bytes || len > UINT32_C(0x10000000))
                return 0;
            padded = (len + 3U) & ~UINT32_C(3);

            if (cstr_eq_fixed(phdr, 32U, "name") && len > 0 && len <= 32U) {
                uint8_t nbuf[32];
                clear(nbuf, sizeof(nbuf));
                if (!adt_read_bytes(&reader, nbuf, len)) return 0;
                if (padded > len && !adt_skip_bytes(&reader, padded - len))
                    return 0;
                if (depth == 1U && cstr_eq_fixed(nbuf, len, "arm-io"))
                    is_arm_io = 1;
                else if (depth == 2U && arm_io_depth == 1 &&
                         cstr_eq_fixed(nbuf, len, "otgphyctrl"))
                    is_otgphy = 1;
            } else if (depth == 2U && arm_io_depth == 1 && len == 4U &&
                       cstr_eq_fixed(phdr, 32U, "cfg0-device")) {
                uint8_t vbuf[4];
                if (!adt_read_bytes(&reader, vbuf, 4U)) return 0;
                cfg0 = load32(vbuf);
                have_cfg0 = 1;
            } else if (depth == 2U && arm_io_depth == 1 && len == 4U &&
                       cstr_eq_fixed(phdr, 32U, "cfg1-device")) {
                uint8_t vbuf[4];
                if (!adt_read_bytes(&reader, vbuf, 4U)) return 0;
                cfg1 = load32(vbuf);
                have_cfg1 = 1;
            } else {
                if (!adt_skip_bytes(&reader, padded)) return 0;
            }
        }

        if (is_otgphy) {
            if (!have_cfg0 || !have_cfg1 || cfg0 == 0)
                return 0;
            *cfg0_out = cfg0;
            *cfg1_out = cfg1;
            return 1;
        }

        if (n_children > 0) {
            if (depth >= ADT_MAX_DEPTH) return 0;
            if (is_arm_io) arm_io_depth = 1;
            rem_children[depth] = n_children;
            depth++;
        } else {
            while (depth > 0) {
                rem_children[depth - 1U]--;
                if (rem_children[depth - 1U] > 0)
                    break;
                depth--;
                if ((int)depth == arm_io_depth)
                    arm_io_depth = -1;
            }
            if (depth == 0)
                break;
        }
    }

    return 0;
}

struct parsed_transition {
    uint64_t transition_pa;
    uint64_t descriptor_table_pa;
    uint32_t descriptor_count;
    uint32_t descriptor_bytes;
    uint64_t descriptor_xor64;
    uint64_t image_pa;
    uint64_t image_end;
    uint64_t image_bytes;
    uint64_t boot_args_pa;
    uint64_t expected_loader_qword;
};

static int read_and_validate_transition(
    const struct bo_j72_v13_target_replace_config *config,
    const struct bo_j72_stage_bridge_ops *ops,
    struct parsed_transition *out)
{
    const struct bo_j72_stage_payload_result *payload = config->payload;
    const struct bo_j72_stage_transition_result *tr = config->transition;
    const struct bo_j72_ibec_scatter_result *ibec = config->ibec;
    uint8_t gcfg[BO_J72_STAGE_GATHER_CONFIG_BYTES];
    uint8_t qbuf[8];
    uint64_t translated, loader_entry, expected_boot_args_pa;
    uint32_t index;

    if (!payload || !tr || !ibec || !payload->prepared ||
        payload->fatal_uncertainty || payload->allocations_requested < 4U ||
        payload->allocations_requested > BO_J72_STAGE_MAX_ALLOCATIONS ||
        payload->allocations_owned != payload->allocations_requested ||
        payload->allocations_verified != payload->allocations_requested ||
        payload->allocations_published != payload->allocations_requested ||
        !tr->prepared || !tr->publication_pass || tr->fatal_uncertainty ||
        tr->descriptor_count == 0 ||
        tr->descriptor_count > BO_J72_STAGE_DESCRIPTOR_MAX ||
        tr->descriptor_bytes != tr->descriptor_count * BO_J72_STAGE_DESCRIPTOR_BYTES ||
        tr->descriptor_bytes > UINT32_C(0x5000))
        return 0;

    if (payload->chunks[0].kind != BO_J72_STAGE_TRANSITION ||
        payload->chunks[1].kind != BO_J72_STAGE_PAYLOAD ||
        !payload->chunks[0].owned || !payload->chunks[0].verified ||
        !payload->chunks[0].published || payload->chunks[0].freed ||
        payload->chunks[0].absent ||
        !payload->chunks[1].owned || !payload->chunks[1].verified ||
        !payload->chunks[1].published || payload->chunks[1].freed ||
        payload->chunks[1].absent ||
        (payload->chunks[0].physical_address & (BO_J72_STAGE_CHUNK_BYTES - 1U)) ||
        !ops->region_owns(ops->context, payload->chunks[0].virtual_address,
            BO_J72_STAGE_CHUNK_BYTES) ||
        !ops->region_owns(ops->context, payload->chunks[1].virtual_address,
            BO_J72_STAGE_CHUNK_BYTES) ||
        !ops->translate(ops->context, payload->chunks[0].virtual_address,
            &translated) ||
        translated != payload->chunks[0].physical_address)
        return 0;

    if (!ops->read(ops->context,
            payload->chunks[0].virtual_address + BO_J72_STAGE_GATHER_CONFIG_OFFSET,
            gcfg, sizeof(gcfg)) || ops->fatal_uncertainty(ops->context))
        return 0;

    if (load32(gcfg + 0xb0) != BO_J72_STAGE_COMMIT_TOKEN ||
        load64(gcfg + 0xb8) != tr->config_xor64 ||
        xor64(gcfg, 23U * 8U) != tr->config_xor64)
        return 0;

    out->transition_pa = load64(gcfg + 0x30);
    out->image_pa = load64(gcfg + 0x40);
    out->image_end = load64(gcfg + 0x48);
    out->image_bytes = load64(gcfg + 0x50);
    loader_entry = load64(gcfg + 0x58);
    out->boot_args_pa = load64(gcfg + 0x60);
    out->descriptor_table_pa = load64(gcfg + 0x88);
    out->descriptor_count = load32(gcfg + 0x90);
    out->descriptor_bytes = load32(gcfg + 0x94);
    out->descriptor_xor64 = load64(gcfg + 0x98);

    if (out->image_pa != EXPECTED_IMAGE_PA ||
        loader_entry != EXPECTED_LOADER_PA ||
        out->image_bytes < UINT64_C(0x808) ||
        out->image_bytes > RETIRED_PREFIX_END - EXPECTED_IMAGE_PA)
        return 0;

    expected_boot_args_pa =
        (out->image_pa + out->image_bytes + (PAGE_BYTES - 1U)) &
        ~(PAGE_BYTES - 1U);

    if (out->transition_pa != payload->chunks[0].physical_address ||
        out->descriptor_table_pa !=
            out->transition_pa + BO_J72_STAGE_DESCRIPTOR_OFFSET ||
        out->descriptor_count != tr->descriptor_count ||
        out->descriptor_bytes != tr->descriptor_bytes ||
        out->descriptor_xor64 != tr->descriptor_xor64 ||
        out->boot_args_pa != expected_boot_args_pa ||
        out->image_pa + out->image_bytes > out->boot_args_pa ||
        out->boot_args_pa >= out->image_end ||
        out->image_end > RETIRED_PREFIX_END ||
        (out->image_end & (PAGE_BYTES - 1U)))
        return 0;

    for (index = 0; index < payload->allocations_requested; ++index) {
        const struct bo_j72_stage_chunk *c = &payload->chunks[index];
        if (!c->owned || !c->verified || !c->published || c->freed || c->absent ||
            overlaps(c->physical_address, BO_J72_STAGE_CHUNK_BYTES,
                out->image_pa, out->image_end - out->image_pa))
            return 0;
    }

    if (!ops->read(ops->context,
            payload->chunks[1].virtual_address + UINT64_C(0x800),
            qbuf, sizeof(qbuf)) || ops->fatal_uncertainty(ops->context))
        return 0;
    out->expected_loader_qword = load64(qbuf);
    if (!out->expected_loader_qword) return 0;

    return 1;
}

static int valid_scatter(
    const struct bo_j72_v13_target_replace_config *config,
    const struct bo_j72_stage_bridge_ops *ops,
    const struct bo_j72_owned_entry_page *target,
    const struct parsed_transition *pt)
{
    const struct bo_j72_ibec_scatter_result *ibec = config->ibec;
    const struct bo_j72_stage_bridge_result *bridge = config->bridge;
    uint32_t index, prior, page;
    uint64_t translated;
    if (!ibec || !bridge || !ibec->prepared || ibec->fatal_uncertainty ||
        ibec->allocations_owned != CHUNKS ||
        ibec->allocations_verified != CHUNKS ||
        ibec->allocations_published != CHUNKS ||
        ibec->chunks_verified != CHUNKS ||
        ibec->pages_translated != CHUNKS * 16U ||
        !same(ibec->expected_sha256, current_root_ibec_sha256, 32) ||
        !same(ibec->readback_sha256, current_root_ibec_sha256, 32)) return 0;
    for (index = 0; index < CHUNKS; ++index) {
        const struct bo_j72_stage_chunk *chunk = &ibec->chunks[index];
        uint32_t source_bytes = index == CHUNKS - 1U ?
            (uint32_t)(BO_J72_IBEC_SCATTER_IMAGE_BYTES -
                (CHUNKS - 1U) * CHUNK_BYTES) : (uint32_t)CHUNK_BYTES;
        if (!chunk->owned || !chunk->verified || !chunk->published ||
            chunk->freed || chunk->absent ||
            chunk->source_bytes != source_bytes ||
            !chunk->virtual_address || !chunk->physical_address ||
            (chunk->virtual_address >> 48) != UINT64_C(0xffff) ||
            (chunk->virtual_address & (CHUNK_BYTES - 1U)) ||
            (chunk->physical_address & (CHUNK_BYTES - 1U)) ||
            chunk->virtual_address > UINT64_MAX - CHUNK_BYTES ||
            chunk->physical_address > UINT64_MAX - CHUNK_BYTES ||
            overlaps(chunk->virtual_address, CHUNK_BYTES,
                target->virtual_address, ALLOCATION_BYTES) ||
            overlaps(chunk->physical_address, CHUNK_BYTES,
                target->physical_address, ALLOCATION_BYTES) ||
            overlaps(chunk->virtual_address, CHUNK_BYTES,
                bridge->virtual_address, ALLOCATION_BYTES) ||
            overlaps(chunk->physical_address, CHUNK_BYTES,
                bridge->physical_address, ALLOCATION_BYTES) ||
            overlaps(chunk->physical_address, CHUNK_BYTES,
                pt->image_pa, pt->image_end - pt->image_pa) ||
            !ops->region_owns(ops->context, chunk->virtual_address,
                CHUNK_BYTES)) return 0;
        for (page = 0; page < 16U; ++page) {
            uint64_t offset = (uint64_t)page * PAGE_BYTES;
            if (!ops->translate(ops->context,
                    chunk->virtual_address + offset, &translated) ||
                translated != chunk->physical_address + offset) return 0;
        }
        for (prior = 0; prior < index; ++prior) {
            const struct bo_j72_stage_chunk *old = &ibec->chunks[prior];
            if (overlaps(chunk->virtual_address, CHUNK_BYTES,
                    old->virtual_address, CHUNK_BYTES) ||
                overlaps(chunk->physical_address, CHUNK_BYTES,
                    old->physical_address, CHUNK_BYTES)) return 0;
        }
    }
    return !ops->fatal_uncertainty(ops->context);
}

int bo_j72_v13_target_replace(
    const struct bo_j72_v13_target_replace_config *config,
    const struct bo_j72_stage_bridge_ops *ops,
    struct bo_j72_owned_entry_page *target,
    struct bo_j72_v13_target_replace_result *result)
{
    struct parsed_transition pt;
    uint64_t translated;
    uint32_t index;
    uint8_t *cfg;
    uint8_t signed_window[16], vector_digest[32];

    if (!result) return 0;
    clear(result, sizeof(*result));
    clear(&pt, sizeof(pt));
    result->failure_stage = 10U;
    if (ops && ops->fatal_uncertainty && target && target->owned &&
        ops->fatal_uncertainty(ops->context)) {
        target->fatal_uncertainty = 1;
        return 0;
    }
    if (!config || !ops || !target || !config->blob || !config->scratch ||
        !ops->region_owns || !ops->translate || !ops->zero ||
        !ops->read || !ops->write || !ops->publish_code ||
        !ops->fatal_uncertainty ||
        config->usb_cfg0_device == 0 ||
        config->blob_bytes != 4096U ||
        config->scratch_bytes != ALLOCATION_BYTES ||
        !all_zero(config->blob + BO_J72_V13_TARGET_CONFIG_OFFSET,
            BO_J72_V13_TARGET_CONFIG_BYTES + BO_J72_V13_TARGET_SCRATCH_BYTES) ||
        !target->prepared || !target->owned || !target->verified ||
        !target->published || target->freed || target->absent ||
        target->fatal_uncertainty ||
        !config->bridge || !config->bridge->prepared ||
        !config->bridge->owned || !config->bridge->published ||
        config->bridge->fatal_uncertainty ||
        !target->virtual_address || !target->physical_address ||
        (target->virtual_address & (PAGE_BYTES - 1U)) ||
        (target->physical_address & (PAGE_BYTES - 1U)) ||
        target->virtual_address > UINT64_MAX - ALLOCATION_BYTES ||
        target->physical_address > UINT64_MAX - ALLOCATION_BYTES ||
        overlaps((uint64_t)(uintptr_t)config->blob, config->blob_bytes,
            (uint64_t)(uintptr_t)config->scratch, config->scratch_bytes) ||
        !config->bridge->verified || !config->bridge->written ||
        config->bridge->freed || config->bridge->absent ||
        !config->bridge->virtual_address ||
        !config->bridge->physical_address ||
        (config->bridge->virtual_address & (PAGE_BYTES - 1U)) ||
        (config->bridge->physical_address & (PAGE_BYTES - 1U)) ||
        overlaps(target->virtual_address, ALLOCATION_BYTES,
            config->bridge->virtual_address, ALLOCATION_BYTES) ||
        overlaps(target->physical_address, ALLOCATION_BYTES,
            config->bridge->physical_address, ALLOCATION_BYTES) ||
        overlaps(target->physical_address, ALLOCATION_BYTES,
            BO_J72_MAIN_CLEAR_BASE, BO_J72_MAIN_CLEAR_BYTES) ||
        overlaps(target->physical_address, ALLOCATION_BYTES,
            BO_J72_IBEC_STOCK_ARENA, BO_J72_IBEC_STOCK_ARENA_BYTES) ||
        ops->fatal_uncertainty(ops->context))
        return 0;

    hash_bytes(config->blob, config->blob_bytes, result->expected_sha256);
    if (!same(result->expected_sha256, v13_blob_sha256, 32)) return 0;
    hash_bytes(bo_j72_v71_vector_blob, 2048, vector_digest);
    if (!same(vector_digest, v71_vector_sha256, 32) ||
        !v43_live_signed_va ||
        !ops->read(ops->context, v43_live_signed_va - 8,
            signed_window, sizeof(signed_window)) ||
        !same(signed_window, v71_site_window, sizeof(signed_window)) ||
        !ops->translate(ops->context, v43_live_signed_va, &translated) ||
        translated != V71_SIGNED_SITE_PA) return 0;
    if (!v43_active_snap_valid ||
        !v43_verify_snap(&v43_active_snap, target->physical_address))
        return 0;

    result->failure_stage = 20U;
    if (!ops->region_owns(ops->context, target->virtual_address,
            ALLOCATION_BYTES) ||
        !ops->region_owns(ops->context, config->bridge->virtual_address,
            ALLOCATION_BYTES) ||
        !ops->translate(ops->context, target->virtual_address,
            &translated) || translated != target->physical_address ||
        !ops->translate(ops->context, target->virtual_address + PAGE_BYTES,
            &translated) || translated != target->physical_address + PAGE_BYTES ||
        !ops->translate(ops->context, config->bridge->virtual_address,
            &translated) || translated != config->bridge->physical_address ||
        !ops->translate(ops->context,
            config->bridge->virtual_address + PAGE_BYTES,
            &translated) ||
        translated != config->bridge->physical_address + PAGE_BYTES ||
        !read_and_validate_transition(config, ops, &pt) ||
        overlaps(target->physical_address, ALLOCATION_BYTES,
            pt.image_pa, pt.image_end - pt.image_pa) ||
        !valid_scatter(config, ops, target, &pt)) {
        if (ops->fatal_uncertainty(ops->context))
            target->fatal_uncertainty = 1;
        return 0;
    }

    /* Stage transition uses +0x1000/+0x1008, result +0x2000,
     * descriptors +0x3000..+0x7fff, stack +0x8000..+0xffff.
     * The 1192-byte snapshot fits disjointly in +0x1800..+0x1ca7. */
    if (sizeof(v43_active_snap) > 0x800U ||
        !ops->region_owns(ops->context,
            config->payload->chunks[0].virtual_address + 0x1800U,
            sizeof(v43_active_snap)) ||
        !ops->read(ops->context,
            config->payload->chunks[0].virtual_address + 0x1800U,
            config->scratch, sizeof(v43_active_snap)) ||
        !all_zero(config->scratch, sizeof(v43_active_snap)) ||
        !ops->write(ops->context,
            config->payload->chunks[0].virtual_address + 0x1800U,
            &v43_active_snap, sizeof(v43_active_snap)) ||
        !ops->read(ops->context,
            config->payload->chunks[0].virtual_address + 0x1800U,
            config->scratch, sizeof(v43_active_snap)) ||
        !same(config->scratch, (const uint8_t *)&v43_active_snap, sizeof(v43_active_snap)) ||
        !ops->publish_code(ops->context,
            config->payload->chunks[0].virtual_address + 0x1000U,
            PAGE_BYTES) || ops->fatal_uncertainty(ops->context)) {
        target->fatal_uncertainty = 1;
        return 0;
    }
    result->transition_pa = pt.transition_pa;
    result->image_pa = pt.image_pa;
    result->image_end = pt.image_end;
    result->expected_loader_qword = pt.expected_loader_qword;
    result->usb_cfg0_device = config->usb_cfg0_device;
    result->usb_cfg1_device = config->usb_cfg1_device;

    result->failure_stage = 30U;
    target->prepared = 0;
    target->published = 0;
    target->verified = 0;
    result->mutated = 1;
    if (!ops->zero(ops->context, target->virtual_address,
            ALLOCATION_BYTES) ||
        !ops->read(ops->context, target->virtual_address,
            config->scratch, ALLOCATION_BYTES) ||
        ops->fatal_uncertainty(ops->context) ||
        !all_zero(config->scratch, ALLOCATION_BYTES))
        goto fail;

    clear(config->scratch, ALLOCATION_BYTES);
    for (index = 0; index < config->blob_bytes; ++index)
        config->scratch[index] = config->blob[index];

    /* Populate V13 direct-m1n1 config; offsets +0x48..+0xb7 remain strictly zero. */
    cfg = config->scratch + BO_J72_V13_TARGET_CONFIG_OFFSET;
    store64(cfg + 0x00, pt.transition_pa);
    store64(cfg + 0x08, pt.descriptor_table_pa);
    store32(cfg + 0x10, pt.descriptor_count);
    store32(cfg + 0x14, pt.descriptor_bytes);
    store64(cfg + 0x18, pt.descriptor_xor64);
    store64(cfg + 0x20, pt.image_pa);
    store64(cfg + 0x28, pt.image_end);
    store64(cfg + 0x30, pt.image_bytes);
    store64(cfg + 0x38, pt.boot_args_pa);
    store64(cfg + 0x40, pt.expected_loader_qword);
    store32(cfg + 0xb8, config->usb_cfg0_device);
    store32(cfg + 0xbc, config->usb_cfg1_device);

    /* Captured XNU EL1 state and an owned 4 KiB TTBR0 L1 identity page. */
    store64(cfg + 0x48, v43_active_snap.mair_el1);
    store64(cfg + 0x50, v43_active_snap.tcr_el1);
    store64(cfg + 0x58, v43_active_snap.ttbr1_el1);
    store64(cfg + 0x60, v43_active_snap.vbar_el1);
    store64(cfg + 0x68, v43_active_snap.sctlr_el1);
    store64(cfg + 0x70, target->physical_address + PAGE_BYTES);
    store64(cfg + 0x78, v43_live_signed_va);
    store64(cfg + 0x88, target->physical_address + PAGE_BYTES + 0x800U);
    store64(config->scratch + PAGE_BYTES + 0x40, UINT64_C(0x006000020000040d));
    store64(config->scratch + PAGE_BYTES + 0x100, UINT64_C(0x0040000800000601));
    for (index = 0; index < 2048U; ++index)
        config->scratch[PAGE_BYTES + 0x800U + index] =
            bo_j72_v71_vector_blob[index];
    store64(config->scratch + PAGE_BYTES + 0x800U + 0x70U,
        v43_live_signed_va + 4U);
    store64(config->scratch + PAGE_BYTES + 0x800U + 0x78U,
        target->physical_address + V71_RETURN_OFFSET);

    hash_bytes(config->scratch, ALLOCATION_BYTES, result->expected_sha256);
    result->failure_stage = 40U;
    if (!ops->write(ops->context, target->virtual_address,
            config->scratch, ALLOCATION_BYTES) ||
        ops->fatal_uncertainty(ops->context))
        goto fail;

    clear(config->scratch, ALLOCATION_BYTES);
    if (!ops->read(ops->context, target->virtual_address,
            config->scratch, ALLOCATION_BYTES) ||
        ops->fatal_uncertainty(ops->context))
        goto fail;

    hash_bytes(config->scratch, ALLOCATION_BYTES, result->readback_sha256);
    if (!same(result->expected_sha256, result->readback_sha256, 32))
        goto fail;

    result->failure_stage = 50U;
    if (!ops->publish_code(ops->context, target->virtual_address,
            ALLOCATION_BYTES) || ops->fatal_uncertainty(ops->context))
        goto fail;

    target->verified = 1;
    target->published = 1;
    target->prepared = 1;
    result->ready = 1;
    result->failure_stage = 0;
    return 1;
fail:
    target->fatal_uncertainty = 1;
    return 0;
}

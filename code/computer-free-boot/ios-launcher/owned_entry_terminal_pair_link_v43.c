#include "owned_entry_terminal_pair_link_v13.h"

#include "route_a_attempt_evidence.h"
#include "cold_main_scatter_guard.h"
#include "owned_target_survival_guard_v6.h"
#include "../common/sha256.h"
#include "../common/stage_privileged_adapter.h"
#include "v43_el1_snapshot.h"

#define BO_J72_TARGET_PA_LOW_PHASE  UINT32_C(0x50414c4f) /* PALO */
#define BO_J72_TARGET_PA_HIGH_PHASE UINT32_C(0x50414849) /* PAHI */
#define BO_J72_BRIDGE_PA_LOW_PHASE  UINT32_C(0x42504c4f) /* BPLO */
#define BO_J72_BRIDGE_PA_HIGH_PHASE UINT32_C(0x42504849) /* BPHI */
#define BO_J72_TRANS_PA_LOW_PHASE   UINT32_C(0x54504c4f) /* TPLO */
#define BO_J72_TRANS_PA_HIGH_PHASE  UINT32_C(0x54504849) /* TPHI */
#define BO_J72_MAIN_GUARD_PHASE     UINT32_C(0x4d41494e) /* MAIN */
#define BO_J72_OWNED_GUARD_PHASE    UINT32_C(0x4f574e44) /* OWND */
#define BO_J72_USB_CFG0_PHASE       UINT32_C(0x43464730) /* CFG0 */
#define BO_J72_USB_CFG1_PHASE       UINT32_C(0x43464731) /* CFG1 */

/* V43 EL1 pre-sleep context capture journal phases */
#define BO_J72_V43_MAIR_LO_PHASE    UINT32_C(0x4d52304c) /* MR0L */
#define BO_J72_V43_MAIR_HI_PHASE    UINT32_C(0x4d523048) /* MR0H */
#define BO_J72_V43_TCR_LO_PHASE     UINT32_C(0x5443524c) /* TCRL */
#define BO_J72_V43_TCR_HI_PHASE     UINT32_C(0x54435248) /* TCRH */
#define BO_J72_V43_TTBR0_LO_PHASE   UINT32_C(0x54304c4f) /* T0LO */
#define BO_J72_V43_TTBR0_HI_PHASE   UINT32_C(0x54304849) /* T0HI */
#define BO_J72_V43_TTBR1_LO_PHASE   UINT32_C(0x54314c4f) /* T1LO */
#define BO_J72_V43_TTBR1_HI_PHASE   UINT32_C(0x54314849) /* T1HI */
#define BO_J72_V43_VBAR_LO_PHASE    UINT32_C(0x5642524c) /* VBRL */
#define BO_J72_V43_VBAR_HI_PHASE    UINT32_C(0x56425248) /* VBRH */
#define BO_J72_V43_SCTLR_LO_PHASE   UINT32_C(0x5343544c) /* SCTL */
#define BO_J72_V43_SCTLR_HI_PHASE   UINT32_C(0x53435448) /* SCTH */
#define BO_J72_V43_CURREL_PHASE     UINT32_C(0x43454c30) /* CEL0 */
#define BO_J72_V43_MARKER_PHASE     UINT32_C(0x434d524b) /* CMRK */
#define BO_J72_V43_T1H0_PHASE       UINT32_C(0x54314830) /* T1H0 */
#define BO_J72_V43_T1H1_PHASE       UINT32_C(0x54314831) /* T1H1 */
#define BO_J72_V43_T1H2_PHASE       UINT32_C(0x54314832) /* T1H2 */
#define BO_J72_V43_T1H3_PHASE       UINT32_C(0x54314833) /* T1H3 */
#define BO_J72_V43_T1H4_PHASE       UINT32_C(0x54314834) /* T1H4 */
#define BO_J72_V43_T1H5_PHASE       UINT32_C(0x54314835) /* T1H5 */
#define BO_J72_V43_T1H6_PHASE       UINT32_C(0x54314836) /* T1H6 */
#define BO_J72_V43_T1H7_PHASE       UINT32_C(0x54314837) /* T1H7 */
#define BO_J72_V43_CAPERR_PHASE     UINT32_C(0x43455252) /* CERR */

#define PAYLOAD_DEST_BASE  UINT64_C(0x80c000000)
#define PAYLOAD_DEST_LIMIT UINT64_C(0x80d000000)
#define TTBR_PA_MASK       UINT64_C(0x0000fffffffff000)

static struct bo_j72_v13_terminal_pair_link *active_v13;

int bo_j72_v133_derive_signed_va(uint64_t trap_gadget,
    uint64_t connect_lookup_route, uint64_t *signed_va_out)
{
    if (!signed_va_out) return 0;
    *signed_va_out = 0;
    if (trap_gadget < UINT64_C(0xa676cc) ||
        connect_lookup_route < UINT64_C(0x71196c)) return 0;
    uint64_t kbase1 = trap_gadget - UINT64_C(0xa676cc);
    uint64_t kbase2 = connect_lookup_route - UINT64_C(0x71196c);
    if (kbase1 != kbase2 ||
        (kbase1 & UINT64_C(0x1fffff)) != UINT64_C(0x4000) ||
        kbase1 < UINT64_C(0xfffffff007004000) ||
        kbase1 > UINT64_MAX - UINT64_C(0x5a1848)) return 0;
    *signed_va_out = kbase1 + UINT64_C(0x5a1848);
    return 1;
}

static void clear_bytes(void *ptr, size_t n)
{
    uint8_t *p = ptr;
    size_t i;
    for (i = 0; i < n; ++i) p[i] = 0;
}

static uint64_t load_le64(const uint8_t *b)
{
    uint64_t v = 0;
    unsigned i;
    for (i = 0; i < 8U; ++i) v |= (uint64_t)b[i] << (i * 8U);
    return v;
}

static uint32_t load_be32(const uint8_t *b)
{
    return ((uint32_t)b[0] << 24U) | ((uint32_t)b[1] << 16U) |
           ((uint32_t)b[2] << 8U) | (uint32_t)b[3];
}

static int overlaps_range(uint64_t a, uint64_t a_bytes,
    uint64_t b, uint64_t b_bytes)
{
    if (!a_bytes || !b_bytes || a > UINT64_MAX - a_bytes ||
        b > UINT64_MAX - b_bytes) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static int record_u64(uint32_t low_phase, uint32_t high_phase, uint64_t val)
{
    return bo_route_a_evidence_orchestrator_record(
            low_phase, BO_ROUTE_A_EVIDENCE_RETURN, (uint32_t)val) == 0 &&
        bo_route_a_evidence_orchestrator_record(
            high_phase, BO_ROUTE_A_EVIDENCE_RETURN, (uint32_t)(val >> 32)) == 0;
}

static int record_guard_results(uint32_t main_result, uint32_t overlap_index,
    uint32_t owned_result)
{
    uint32_t main_detail = (main_result << 24) |
        (overlap_index & UINT32_C(0x00ffffff));
    return bo_route_a_evidence_orchestrator_record(
            BO_J72_MAIN_GUARD_PHASE, BO_ROUTE_A_EVIDENCE_RETURN,
            main_detail) == 0 &&
        bo_route_a_evidence_orchestrator_record(
            BO_J72_OWNED_GUARD_PHASE, BO_ROUTE_A_EVIDENCE_RETURN,
            owned_result) == 0;
}

static int record_usb_tunables(uint32_t cfg0, uint32_t cfg1)
{
    return bo_route_a_evidence_orchestrator_record(
            BO_J72_USB_CFG0_PHASE, BO_ROUTE_A_EVIDENCE_RETURN, cfg0) == 0 &&
        bo_route_a_evidence_orchestrator_record(
            BO_J72_USB_CFG1_PHASE, BO_ROUTE_A_EVIDENCE_RETURN, cfg1) == 0;
}

static int capture_live_el1_context(
    struct bo_j72_stage_privileged_adapter *adapter,
    uint64_t target_pa,
    struct v43_el1_snapshot *snap,
    uint32_t *err_out)
{
    uint8_t zero64[64];
    uint8_t raw[64];
    uint8_t ttbr1_page[4096];
    struct bo_j72_stage_invoke_result inv;
    struct bo_sha256 sha;
    uint64_t wrapper_entry;
    uint32_t idx, pair_count = 0;
    int invoked;

    *err_out = 1U;
    clear_bytes(snap, sizeof(*snap));
    clear_bytes(zero64, sizeof(zero64));
    clear_bytes(raw, sizeof(raw));
    clear_bytes(&inv, sizeof(inv));
    inv.status = UINT32_MAX;

    if (!adapter || !adapter->ready || adapter->fatal_uncertainty ||
        !adapter->transport.write || !adapter->transport.read ||
        !adapter->transport.read_physical ||
        !adapter->transport.invoke_wrapper ||
        !adapter->transport.fatal_uncertainty ||
        adapter->wrapper_page == 0 || adapter->record_page == 0 ||
        adapter->wrapper_page > UINT64_MAX - V43_CAPTURE_WRAPPER_OFFSET ||
        adapter->transport.fatal_uncertainty(adapter->transport.context)) {
        *err_out = 2U;
        return 0;
    }

    if (!adapter->transport.write(adapter->transport.context,
            adapter->record_page, zero64, sizeof(zero64)) ||
        adapter->transport.fatal_uncertainty(adapter->transport.context)) {
        *err_out = 3U;
        return 0;
    }

    wrapper_entry = adapter->wrapper_page + V43_CAPTURE_WRAPPER_OFFSET;
    ++adapter->wrapper_calls;
    invoked = adapter->transport.invoke_wrapper(
        adapter->transport.context, wrapper_entry, adapter->record_page, &inv);
    adapter->last_call_attempted = inv.call_attempted != 0;
    adapter->last_transport_returned = inv.transport_returned != 0;
    adapter->last_trap_restored = inv.trap_restored != 0;
    adapter->last_status = inv.status;
    if (!invoked || !inv.trap_restored ||
        adapter->transport.fatal_uncertainty(adapter->transport.context)) {
        adapter->fatal_uncertainty = 1;
        *err_out = 4U;
        return 0;
    }
    if (!inv.transport_returned || inv.status != 0) {
        *err_out = 5U;
        return 0;
    }

    if (!adapter->transport.read(adapter->transport.context,
            adapter->record_page, raw, sizeof(raw)) ||
        adapter->transport.fatal_uncertainty(adapter->transport.context)) {
        *err_out = 6U;
        return 0;
    }
    /* Clear transport record page immediately after readback. */
    if (!adapter->transport.write(adapter->transport.context,
            adapter->record_page, zero64, sizeof(zero64)) ||
        adapter->transport.fatal_uncertainty(adapter->transport.context)) {
        *err_out = 7U;
        return 0;
    }

    snap->magic0     = V43_SNAP_MAGIC0;
    snap->magic1     = V43_SNAP_MAGIC1;
    snap->target_pa  = target_pa;
    snap->mair_el1   = load_le64(raw + 0U);
    snap->tcr_el1    = load_le64(raw + 8U);
    snap->ttbr0_el1  = load_le64(raw + 16U);
    snap->ttbr1_el1  = load_le64(raw + 24U);
    snap->vbar_el1   = load_le64(raw + 32U);
    snap->sctlr_el1  = load_le64(raw + 40U);
    snap->current_el = load_le64(raw + 48U);
    snap->marker     = load_le64(raw + 56U);

    if (snap->marker != V43_CAPTURE_MARKER) {
        *err_out = 8U;
        return 0;
    }
    if (snap->current_el != V43_CAPTURE_CURRENTEL_EL1) {
        *err_out = 9U;
        return 0;
    }
    if (snap->ttbr1_el1 == 0 || snap->vbar_el1 == 0 ||
        (snap->sctlr_el1 & UINT64_C(1)) == 0) {
        *err_out = 10U;
        return 0;
    }

    snap->ttbr1_pa = snap->ttbr1_el1 & TTBR_PA_MASK;
    clear_bytes(ttbr1_page, sizeof(ttbr1_page));
    if (!adapter->transport.read_physical(adapter->transport.context,
            snap->ttbr1_pa, ttbr1_page, sizeof(ttbr1_page)) ||
        adapter->transport.fatal_uncertainty(adapter->transport.context)) {
        *err_out = 11U;
        return 0;
    }
    snap->ttbr1_read_ok = 1U;

    bo_sha256_init(&sha);
    bo_sha256_update(&sha, ttbr1_page, sizeof(ttbr1_page));
    bo_sha256_final(&sha, snap->ttbr1_root_sha256);

    for (idx = 0; idx < 512U; ++idx) {
        uint64_t desc = load_le64(ttbr1_page + (size_t)idx * 8U);
        if (desc != 0) {
            if (pair_count < V43_TTBR1_PAIR_CAP) {
                snap->ttbr1_entries[pair_count * 2U] = (uint64_t)idx;
                snap->ttbr1_entries[pair_count * 2U + 1U] = desc;
            }
            ++pair_count;
        }
    }
    snap->ttbr1_nonzero_count = pair_count;
    if (pair_count == 0) {
        *err_out = 12U;
        return 0;
    }

    bo_sha256_init(&sha);
    bo_sha256_update(&sha, snap, offsetof(struct v43_el1_snapshot, snap_sha256));
    bo_sha256_final(&sha, snap->snap_sha256);

    *err_out = 0;
    return 1;
}

static int record_v43_el1_snapshot(const struct v43_el1_snapshot *snap)
{
    static const uint32_t hash_phases[8] = {
        BO_J72_V43_T1H0_PHASE, BO_J72_V43_T1H1_PHASE,
        BO_J72_V43_T1H2_PHASE, BO_J72_V43_T1H3_PHASE,
        BO_J72_V43_T1H4_PHASE, BO_J72_V43_T1H5_PHASE,
        BO_J72_V43_T1H6_PHASE, BO_J72_V43_T1H7_PHASE,
    };
    unsigned i;
    if (!record_u64(BO_J72_V43_MAIR_LO_PHASE, BO_J72_V43_MAIR_HI_PHASE, snap->mair_el1) ||
        !record_u64(BO_J72_V43_TCR_LO_PHASE,  BO_J72_V43_TCR_HI_PHASE,  snap->tcr_el1) ||
        !record_u64(BO_J72_V43_TTBR0_LO_PHASE, BO_J72_V43_TTBR0_HI_PHASE, snap->ttbr0_el1) ||
        !record_u64(BO_J72_V43_TTBR1_LO_PHASE, BO_J72_V43_TTBR1_HI_PHASE, snap->ttbr1_el1) ||
        !record_u64(BO_J72_V43_VBAR_LO_PHASE, BO_J72_V43_VBAR_HI_PHASE, snap->vbar_el1) ||
        !record_u64(BO_J72_V43_SCTLR_LO_PHASE, BO_J72_V43_SCTLR_HI_PHASE, snap->sctlr_el1))
        return 0;
    if (bo_route_a_evidence_orchestrator_record(
            BO_J72_V43_CURREL_PHASE, BO_ROUTE_A_EVIDENCE_RETURN,
            (uint32_t)snap->current_el) != 0 ||
        bo_route_a_evidence_orchestrator_record(
            BO_J72_V43_MARKER_PHASE, BO_ROUTE_A_EVIDENCE_RETURN,
            (uint32_t)snap->marker) != 0)
        return 0;
    for (i = 0; i < 8U; ++i) {
        if (bo_route_a_evidence_orchestrator_record(
                hash_phases[i], BO_ROUTE_A_EVIDENCE_RETURN,
                load_be32(snap->ttbr1_root_sha256 + i * 4U)) != 0)
            return 0;
    }
    return 1;
}

int bo_j72_v13_terminal_pair_bind(
    struct bo_j72_v13_terminal_pair_link *link,
    const struct bo_j72_stage_payload_result *payload,
    const struct bo_j72_stage_transition_result *transition,
    struct bo_j72_owned_entry_page *target,
    const struct bo_j72_ibec_scatter_result *ibec,
    const uint8_t *terminal_blob, size_t terminal_blob_bytes,
    uint8_t *scratch, size_t scratch_bytes)
{
    if (!link || link->state || active_v13 || !payload || !transition ||
        !target || !ibec || !terminal_blob ||
        terminal_blob_bytes != 4096U ||
        !scratch || scratch_bytes != BO_J72_STAGE_BRIDGE_BYTES)
        return 0;
    bo_j72_v43_clear_captured_snapshot();
    link->payload = payload;
    link->transition = transition;
    link->target = target;
    link->target_config.blob = terminal_blob;
    link->target_config.blob_bytes = terminal_blob_bytes;
    link->target_config.scratch = scratch;
    link->target_config.scratch_bytes = scratch_bytes;
    link->target_config.payload = payload;
    link->target_config.transition = transition;
    link->target_config.ibec = ibec;
    link->target_config.bridge = 0;
    link->target_config.usb_cfg0_device = 0;
    link->target_config.usb_cfg1_device = 0;
    link->state = 1;
    active_v13 = link;
    return 1;
}

int bo_j72_v13_terminal_pair_bridge_replace(
    const struct bo_j72_owned_entry_bridge_replace_config *config,
    const struct bo_j72_stage_bridge_ops *ops,
    const struct bo_j72_owned_entry_page *target,
    struct bo_j72_stage_bridge_result *bridge)
{
    struct bo_j72_v13_terminal_pair_link *link = active_v13;
    struct bo_j72_stage_privileged_adapter *adapter;
    struct v43_el1_snapshot snap;
    uint32_t overlap_index = UINT32_MAX;
    uint32_t cap_err = 0;
    enum bo_j72_main_scatter_guard_result main_result;
    enum bo_j72_owned_survival_result_v6 owned_result;
    uint64_t transition_pa;
    uint32_t cfg0 = 0, cfg1 = 0;

    if (!link || link->state != 1 || !config || !ops || !target || !bridge ||
        target != link->target)
        return 0;

    if (!link->payload->prepared || link->payload->allocations_requested < 4U) {
        link->state = 3;
        return 0;
    }
    transition_pa = link->payload->chunks[0].physical_address;

    /* Pre-mutation PA & survival guard checks and durable journaling. */
    if (!record_u64(BO_J72_TARGET_PA_LOW_PHASE, BO_J72_TARGET_PA_HIGH_PHASE,
            target->physical_address) ||
        !record_u64(BO_J72_BRIDGE_PA_LOW_PHASE, BO_J72_BRIDGE_PA_HIGH_PHASE,
            bridge->physical_address) ||
        !record_u64(BO_J72_TRANS_PA_LOW_PHASE, BO_J72_TRANS_PA_HIGH_PHASE,
            transition_pa)) {
        link->state = 3;
        return 0;
    }

    main_result = bo_j72_main_scatter_guard(link->payload,
        link->target_config.ibec, bridge, &overlap_index);
    owned_result = bo_j72_owned_survival_guard_v6(target, bridge,
        link->target_config.ibec);

    if (!record_guard_results((uint32_t)main_result, overlap_index,
            (uint32_t)owned_result) ||
        main_result != BO_J72_MAIN_SCATTER_PASS ||
        owned_result != BO_J72_OWNED_SURVIVAL_PASS ||
        overlaps_range(target->physical_address, BO_J72_STAGE_BRIDGE_BYTES,
            PAYLOAD_DEST_BASE, PAYLOAD_DEST_LIMIT - PAYLOAD_DEST_BASE) ||
        overlaps_range(bridge->physical_address, BO_J72_STAGE_BRIDGE_BYTES,
            PAYLOAD_DEST_BASE, PAYLOAD_DEST_LIMIT - PAYLOAD_DEST_BASE)) {
        link->state = 3;
        return 0;
    }

    /* Extract live J72 /arm-io/otgphyctrl USB PHY tunables BEFORE mutation. */
    if (!bo_j72_v13_extract_otgphy_tunables(link->payload, ops, &cfg0, &cfg1) ||
        !record_usb_tunables(cfg0, cfg1) ||
        cfg0 == 0) {
        link->state = 3;
        return 0;
    }

    /* V43: Capture live pre-sleep EL1 translation/vector registers via
     * restore-first wrapper at offset 496 BEFORE any bridge/target mutation
     * or sleep. Fail closed if capture or verification fails. */
    adapter = (struct bo_j72_stage_privileged_adapter *)ops->context;
    uint64_t live_signed_va;
    if (!adapter ||
        !bo_j72_v133_derive_signed_va(adapter->kernel.trap_gadget,
            adapter->kernel.connect_lookup_route, &live_signed_va) ||
        !bo_j72_v43_set_live_signed_va(live_signed_va)) {
        link->state = 3;
        return 0;
    }
    if (!capture_live_el1_context(adapter, target->physical_address,
            &snap, &cap_err)) {
        (void)bo_route_a_evidence_orchestrator_record(
            BO_J72_V43_CAPERR_PHASE, BO_ROUTE_A_EVIDENCE_RETURN, cap_err);
        link->state = 3;
        return 0;
    }
    if (!record_v43_el1_snapshot(&snap) ||
        !bo_j72_v43_set_captured_snapshot(&snap)) {
        (void)bo_route_a_evidence_orchestrator_record(
            BO_J72_V43_CAPERR_PHASE, BO_ROUTE_A_EVIDENCE_RETURN, 0x100U);
        bo_j72_v43_clear_captured_snapshot();
        link->state = 3;
        return 0;
    }

    link->target_config.usb_cfg0_device = cfg0;
    link->target_config.usb_cfg1_device = cfg1;

    link->state = 3;
    if (!bo_j72_owned_entry_bridge_replace(config, ops, target, bridge)) {
        bo_j72_v43_clear_captured_snapshot();
        return 0;
    }

    link->target_config.bridge = bridge;
    if (!bo_j72_v13_target_replace(&link->target_config, ops, link->target,
            &link->target_result)) {
        bo_j72_v43_clear_captured_snapshot();
        bridge->fatal_uncertainty = 1;
        link->target->fatal_uncertainty = 1;
        return 0;
    }
    bo_j72_v43_clear_captured_snapshot();
    link->state = 2;
    return 1;
}

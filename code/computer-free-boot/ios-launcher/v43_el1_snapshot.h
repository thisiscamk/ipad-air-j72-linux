#ifndef BOOT_OMARCHY_V43_EL1_SNAPSHOT_H
#define BOOT_OMARCHY_V43_EL1_SNAPSHOT_H

#include <stddef.h>
#include <stdint.h>

#define V43_SNAP_MAGIC0 UINT64_C(0x454c315634334341) /* "AC34V1LE" */
#define V43_SNAP_MAGIC1 UINT64_C(0x3334562d50414e53) /* "SNAP-V43" */
#define V43_SNAP_OFFSET UINT64_C(0x1000)
#define V43_CAPTURE_WRAPPER_OFFSET UINT64_C(496)
#define V43_CAPTURE_WRAPPER_BYTES 576U
#define V43_CAPTURE_MARKER UINT64_C(0x5643)
#define V43_CAPTURE_CURRENTEL_EL1 UINT64_C(0x4)
#define V43_TTBR1_PAIR_CAP 64U

struct v43_el1_snapshot {
    uint64_t magic0;
    uint64_t magic1;
    uint64_t target_pa;
    uint64_t mair_el1;
    uint64_t tcr_el1;
    uint64_t ttbr0_el1;
    uint64_t ttbr1_el1;
    uint64_t vbar_el1;
    uint64_t sctlr_el1;
    uint64_t current_el;
    uint64_t marker;
    uint64_t ttbr1_pa;
    uint32_t ttbr1_read_ok;
    uint32_t ttbr1_nonzero_count;
    uint8_t  ttbr1_root_sha256[32];
    uint64_t ttbr1_entries[V43_TTBR1_PAIR_CAP * 2U]; /* (index, descriptor) pairs */
    uint8_t  snap_sha256[32]; /* SHA-256 of bytes [0 .. offsetof(snap_sha256)) */
};

int bo_j72_v43_set_captured_snapshot(const struct v43_el1_snapshot *snap);
void bo_j72_v43_clear_captured_snapshot(void);
int bo_j72_v43_set_live_signed_va(uint64_t va);
int bo_j72_v133_derive_signed_va(uint64_t trap_gadget,
    uint64_t connect_lookup_route, uint64_t *signed_va_out);

#endif

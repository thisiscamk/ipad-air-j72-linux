/* SPDX-License-Identifier: MIT */

#include "../build/build_cfg.h"

#include "j72_cstar_autoboot.h"

#if defined(WARM_ENTRY) && defined(WARM_PLATFORM_J72) && defined(CHAINLOADING)

#include "adt.h"
#include "cpufreq.h"
#include "cstar_loader.h"
#include "cstar_plan.h"
#include "j72_entry_record.h"
#include "j72_sha256.h"
#include "kboot.h"
#include "libfdt/libfdt.h"
#include "memory.h"
#include "pmgr.h"
#include "smp.h"
#include "string.h"
#include "tinf/tinf.h"
#include "utils.h"
#include "wdt.h"

#define ARM64_MAGIC      0x644d5241U /* "ARM\x64" */
#define FDT_MAGIC_BE     0xd00dfeedU
#define J72_FDT_MAX      0x40000ULL  /* 256 KiB */
#define J72_SEARCH_BASE  0x820000000ULL
#define J72_ROOT_ARG_MAX 96U

#ifdef CSTAR_J72_HOOK_RESTORE_HEADER
#include CSTAR_J72_HOOK_RESTORE_HEADER
#define J72_POST_SMP_RESTORE_COUNT \
    (sizeof(j72_post_smp_restore_sites) / sizeof(j72_post_smp_restore_sites[0]))
#else
static const struct warm_post_smp_restore_site *const j72_post_smp_restore_sites = NULL;
#define J72_POST_SMP_RESTORE_COUNT 0U
#endif

static const char j72_cstar_bootargs_prefix[] =
    "console=tty0 loglevel=7 rdinit=/init "
    "apple_wdt.cold_restart=0 apple_pmgr.kexec_keep_on=1 "
    "apple_boot.deferred_async=1 linux_a9.entry=ios-warm nokaslr ";
static const char j72_cstar_bootargs_suffix[] = " rootfstype=ext4 rw";

static const u8 initramfs_tag[14] = {
    'm', '1', 'n', '1', '_', 'i', 'n', 'i', 't', 'r', 'a', 'm', 'f', 's',
};
static const u8 j72_ans1_fw_tag[12] = {
    'j', '7', '2', '_', 'a', 'n', 's', '1', '_', 'f', 'w', '\0',
};

struct j72_bls_entry_sizes {
    size_t kernel;
    size_t initrd;
    size_t devicetree;
    size_t head;
};

struct j72_bls_dest {
    void *ptr;
    size_t cap;
};

struct j72_bls_files {
    void *kernel;
    size_t kernel_size;
    void *initrd;
    size_t initrd_size;
    void *devicetree;
    size_t devicetree_size;
    char *options;
};

int rust_boot_entry_pick(const char *devicetree, char *id, size_t cap);
int rust_boot_entry_probe(const char *id, const char *devicetree, u8 *head, size_t head_cap,
                          struct j72_bls_entry_sizes *sizes);
int rust_boot_entry_load_into(const char *id, const char *devicetree,
                              const struct j72_bls_dest *dests, struct j72_bls_files *files);

extern struct cstar_plan_report cstar_plan_report;

static u8 gz_hdr_peek[SZ_16K];
static char j72_autoboot_cmdline[512];

struct j72_staged_payload {
    const u8 *dtb;
    size_t dtb_len;
    const u8 *kernel_gz;
    size_t kernel_gz_len;
    const u8 *initrd;
    size_t initrd_len;
    u64 image_size;
    u64 kernel_alloc_size;
    char root_arg[J72_ROOT_ARG_MAX];
};

static inline u32 get_be32(const u8 *p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

static inline u32 get_le32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static inline bool spans_overlap(u64 a, u64 alen, u64 b, u64 blen)
{
    return alen && blen && a < b + blen && b < a + alen;
}

static bool is_safe_root_char(u8 c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '=' || c == '-' || c == '_' || c == '.' || c == '/' || c == ':';
}

/* Extract the whitespace-delimited `root=...` token from a staged
 * `chosen.bootargs=...` line so no device-specific PARTUUID is hardcoded. */
static bool extract_root_arg(const u8 *line, size_t len, char *out, size_t out_cap)
{
    size_t i = 0;

    if (!line || !out || out_cap < 8)
        return false;
    while (i < len) {
        while (i < len && (line[i] == ' ' || line[i] == '\t'))
            i++;
        size_t start = i;
        while (i < len && line[i] != ' ' && line[i] != '\t' && line[i] != '\r' &&
               line[i] != '\n' && line[i] != '\0')
            i++;
        size_t tok_len = i - start;
        if (tok_len > 5 && tok_len < out_cap && memcmp(line + start, "root=", 5) == 0) {
            for (size_t j = 0; j < tok_len; j++) {
                if (!is_safe_root_char(line[start + j]))
                    return false;
            }
            memcpy(out, line + start, tok_len);
            out[tok_len] = '\0';
            return true;
        }
    }
    return false;
}

static int peek_gz_kernel_header(const u8 *gz, size_t len, struct kernel_header *hdr)
{
    if (len < 18 || gz[0] != 0x1f || gz[1] != 0x8b || gz[2] != 8) {
        printf("J72-AUTO: kernel is not a deflate gzip stream\n");
        return -1;
    }
    size_t at = 10;
    u8 flags = gz[3];
    if (flags & 4) {
        if (at + 2 > len)
            return -1;
        at += 2 + ((size_t)gz[at] | ((size_t)gz[at + 1] << 8));
    }
    for (u8 bit = 8; bit <= 16; bit <<= 1) {
        if (!(flags & bit))
            continue;
        while (at < len && gz[at])
            at++;
        at++;
    }
    if (flags & 2)
        at += 2;
    if (at + 64 > len) {
        printf("J72-AUTO: gzip header truncated\n");
        return -1;
    }

    unsigned int out_len = sizeof(gz_hdr_peek);
    unsigned int in_len = (unsigned int)(len - at > SZ_16K ? SZ_16K : len - at);
    memset(gz_hdr_peek, 0, sizeof(gz_hdr_peek));
    tinf_uncompress(gz_hdr_peek, &out_len, gz + at, &in_len);
    memcpy(hdr, gz_hdr_peek, sizeof(*hdr));
    if (hdr->magic != ARM64_MAGIC || hdr->text_offset != 0 || hdr->image_size < len) {
        printf("J72-AUTO: bad ARM64 kernel header magic=%#x text_off=%#lx image_size=%#lx\n",
               hdr->magic, hdr->text_offset, hdr->image_size);
        return -1;
    }
    return 0;
}

static int locate_staged_payload(const struct j72_entry_header *rec,
                                 struct j72_staged_payload *out)
{
    const u8 *base = (const u8 *)_base;
    const u8 *p = (const u8 *)_payload_start;
    size_t loader_bytes = (size_t)(p - base);

    memset(out, 0, sizeof(*out));
    if (!rec || rec->asset_bytes <= loader_bytes) {
        printf("J72-AUTO: no appended payload (asset=%lu loader=%zu)\n",
               rec ? rec->asset_bytes : 0UL, loader_bytes);
        return -1;
    }

    const u8 *end = base + rec->asset_bytes;

    /* Skip zero padding (e.g. 64-byte empty logo placeholder). */
    while (p + 4 <= end && get_le32(p) == 0)
        p += 4;

    /* Read staged bootargs text block ("chosen.bootargs=...\n") for root=... */
    if (p + 16 <= end && memcmp(p, "chosen.bootargs=", 16) == 0) {
        const u8 *line_start = p + 16;
        p = line_start;
        while (p < end && *p != '\n' && *p != '\0')
            p++;
        size_t line_len = (size_t)(p - line_start);
        extract_root_arg(line_start, line_len, out->root_arg, sizeof(out->root_arg));
        if (p < end && (*p == '\n' || *p == '\0'))
            p++;
        while (p + 4 <= end && get_le32(p) == 0)
            p += 4;
    }

    if (!out->root_arg[0]) {
        printf("J72-AUTO: staged bootargs missing valid root=... token\n");
        return -1;
    }

    /* Walk concatenated DTBs and pick the apple,j72 FDT. */
    while (p + 8 <= end && get_be32(p) == FDT_MAGIC_BE) {
        u32 dsz = get_be32(p + 4);
        if (dsz < 40 || dsz > (size_t)(end - p)) {
            printf("J72-AUTO: malformed FDT size=%u\n", dsz);
            return -1;
        }
        if (!out->dtb && fdt_node_check_compatible(p, 0, "apple,j72") == 0) {
            out->dtb = p;
            out->dtb_len = dsz;
        }
        p += dsz;
    }

    if (!out->dtb) {
        printf("J72-AUTO: apple,j72 DTB not found in staged asset\n");
        return -1;
    }

    if (p + 32 > end || p[0] != 0x1f || p[1] != 0x8b) {
        printf("J72-AUTO: gzip kernel missing after DTBs\n");
        return -1;
    }
    out->kernel_gz = p;

    /* Find the unique m1n1_initramfs header whose length lands exactly on end. */
    const u8 *tag = NULL;
    u32 initrd_len = 0;
    for (const u8 *scan = p + 32; scan + 18 + 32 <= end; scan++) {
        if (scan[0] != 'm' || scan[1] != '1')
            continue;
        if (memcmp(scan, initramfs_tag, sizeof(initramfs_tag)) != 0)
            continue;
        u32 cand_len = get_le32(scan + sizeof(initramfs_tag));
        if (cand_len >= 32 && (size_t)(end - (scan + 18)) == (size_t)cand_len &&
            scan[18] == 0x1f && scan[19] == 0x8b) {
            tag = scan;
            initrd_len = cand_len;
            break;
        }
    }
    if (!tag) {
        printf("J72-AUTO: m1n1_initramfs trailer not found\n");
        return -1;
    }

    out->kernel_gz_len = (size_t)(tag - out->kernel_gz);
    out->initrd = tag + 18;
    out->initrd_len = initrd_len;

    struct kernel_header hdr;
    if (peek_gz_kernel_header(out->kernel_gz, out->kernel_gz_len, &hdr) < 0)
        return -1;

    out->image_size = hdr.image_size;
    out->kernel_alloc_size = ALIGN_UP(hdr.image_size, CSTAR_SZ_2M);
    printf("J72-AUTO: located %s dtb=%zu gz=%zu (image=%#lx alloc=%#lx) initrd=%zu\n",
           out->root_arg, out->dtb_len, out->kernel_gz_len, out->image_size,
           out->kernel_alloc_size, out->initrd_len);
    return 0;
}

static bool plan_regions_safe(const struct j72_entry_header *rec,
                              const struct cstar_plan_report *plan)
{
    const u64 phys_base = rec->phys_base;
    const u64 phys_end = rec->phys_base + rec->mem_size;
    const u64 asset_lo = (u64)_base;
    const u64 asset_len = rec->asset_bytes;
    const u8 *bitmap = (const u8 *)(uintptr_t)plan->bitmap_pa;

    for (int i = 0; i < CSTAR_R_COUNT; i++) {
        u64 pa = plan->region[i][0];
        u64 sz = plan->region[i][1];
        if (!sz)
            continue;
        if (pa < phys_base || sz > phys_end - pa) {
            printf("J72-AUTO: region %d out of DRAM bounds (%#lx+%#lx)\n", i, pa, sz);
            return false;
        }
        if (spans_overlap(pa, sz, asset_lo, asset_len) ||
            spans_overlap(pa, sz, rec->stage_table_pa, rec->stage_table_len) ||
            spans_overlap(pa, sz, rec->record_pa, J72_ENTRY_BYTES) ||
            spans_overlap(pa, sz, rec->bootargs_pa, J72_ENTRY_BOOTARGS_BYTES) ||
            spans_overlap(pa, sz, rec->root_pa, CSTAR_PAGE) ||
            spans_overlap(pa, sz, rec->bitmap_pa, rec->bitmap_len)) {
            printf("J72-AUTO: region %d overlaps live handover/asset (%#lx+%#lx)\n", i, pa, sz);
            return false;
        }
        u64 cur = ALIGN_DOWN(pa, CSTAR_PAGE);
        u64 end = ALIGN_UP(pa + sz, CSTAR_PAGE);
        while (cur < end) {
            u64 page = (cur - phys_base) >> 12;
            u64 byte_idx = page >> 3;
            if (byte_idx >= plan->bitmap_len || (bitmap[byte_idx] & (1U << (page & 7)))) {
                printf("J72-AUTO: region %d hits keep bitmap at %#lx\n", i, cur);
                return false;
            }
            cur += CSTAR_PAGE;
        }
    }
    return true;
}

/* ---------- Proven J72 warm display / eDP / ADBE bring-up (Stages 1-5) ---------- */

#define J72_DP     0x206500000ULL
#define J72_TG     0x206300000ULL
#define J72_ADBE   0x206200000ULL
#define J72_DITHER 0x2063c0000ULL

static inline void disp_or32(u64 addr, u32 bits)
{
    write32(addr, read32(addr) | bits);
}

static inline void disp_and32(u64 addr, u32 mask)
{
    write32(addr, read32(addr) & mask);
}

static bool disp_poll(u64 addr, u32 mask, u32 want, int count, u32 delay_us)
{
    for (int i = 0; i < count; i++) {
        if ((read32(addr) & mask) == want)
            return true;
        if (delay_us)
            udelay(delay_us);
    }
    return false;
}

static bool j72_dp_aux(u32 addr, u8 *data, size_t n, bool is_write)
{
    if (n < 1 || n > 16)
        return false;
    for (int attempt = 0; attempt < 5; attempt++) {
        if (attempt)
            mdelay(5);
        disp_or32(J72_DP + 0x3dc, 3);
        disp_or32(J72_DP + 0x3f8, 3);
        write32(J72_DP + 0x790, 0x80);
        write32(J72_DP + 0x798, addr & 0xff);
        write32(J72_DP + 0x79c, (addr >> 8) & 0xff);
        write32(J72_DP + 0x7a0, (addr >> 16) & 0x0f);
        if (is_write) {
            for (size_t i = 0; i < n; i++)
                write32(J72_DP + 0x7c0 + 4 * i, data[i]);
        }
        write32(J72_DP + 0x794, ((u32)(n - 1) << 4) | (is_write ? 8U : 9U));
        disp_or32(J72_DP + 0x7a4, 1);

        u32 sta = 0;
        for (int i = 0; i < 500; i++) {
            sta = read32(J72_DP + 0x3dc);
            if (sta & 3)
                break;
            udelay(100);
        }
        if (sta & 3) {
            write32(J72_DP + 0x3dc, sta & 3);
        } else {
            disp_and32(J72_DP + 0x7a4, ~1U);
            break;
        }

        bool done = false;
        for (int i = 0; i < 500; i++) {
            if (!(read32(J72_DP + 0x7a4) & 1)) {
                done = true;
                break;
            }
            udelay(100);
        }
        if (!done) {
            disp_and32(J72_DP + 0x7a4, ~1U);
            break;
        }

        u32 aux_sta = read32(J72_DP + 0x780) & 0x0f;
        if (!(sta & 1) && (sta & 2)) {
            if (!is_write) {
                for (size_t j = 0; j < n; j++)
                    data[j] = (u8)(read32(J72_DP + 0x7c0 + 4 * j) & 0xff);
            }
            disp_or32(J72_DP + 0x3dc, 3);
            disp_and32(J72_DP + 0x3f8, ~3U);
            return true;
        }
        if ((sta & 1) && aux_sta == 4)
            continue;
        break;
    }
    disp_or32(J72_DP + 0x3dc, 3);
    disp_and32(J72_DP + 0x3f8, ~3U);
    return false;
}

static int j72_warm_display_init(void)
{
    /* Stage 1: Power on DISP0/DP PMGR domains and configure display bridges */
    static const u64 ps_addrs[4] = {0x20e0201a8ULL, 0x20e0201b0ULL, 0x20e0201c0ULL, 0x20e020038ULL};
    static const u64 br_addrs[4] = {0x206000008ULL, 0x20600001cULL, 0x206100014ULL, 0x206101000ULL};
    static const u32 br_vals[4] = {0x1e18U, 0x80010c04U, 0x80010004U, 0xc00f000fU};

    for (int i = 0; i < 4; i++) {
        u32 v = read32(ps_addrs[i]);
        if (((v >> 4) & 0xf) != 0xf) {
            write32(ps_addrs[i], (v & ~0xfU) | 0xfU);
            disp_poll(ps_addrs[i], 0xf0, 0xf0, 10, 1000);
        }
        write32(br_addrs[i], br_vals[i]);
    }

    /* Stage 2: Enable panel_ldo (AP GPIO 23) */
    u32 g23 = read32(0x20e30005cULL);
    write32(0x20e30005cULL, (g23 & ~0xfU) | 3U);
    mdelay(100);

    /* Stage 3: DP PHY + PLL + HPD + AUX DPCD read */
    static const u32 phy_init[4] = {0x30, 0x0d, 0x80, 0x7b};
    for (int i = 0; i < 4; i++)
        write32(J72_DP + 0x370 + 4 * i, phy_init[i]);
    for (int i = 0; i < 4; i++) {
        udelay(10);
        write32(J72_DP + 0x68c + 4 * i, 0);
    }
    disp_and32(J72_DP + 0x370, ~8U);
    write32(J72_DP + 0x3e0, 0);
    write32(J72_DP + 0x3ec, 0);
    write32(J72_DP + 0x3f8, 0);
    write32(J72_DP + 0x3c4, 0xff);
    write32(J72_DP + 0x3d0, 0xff);
    write32(J72_DP + 0x3dc, 0xff);
    write32(J72_DP + 0x904, 0);
    disp_and32(J72_DP + 0x18, ~1U);
    write32(J72_DP + 0x720, 0);
    write32(J72_DP + 0x720, 0x4f);
    write32(J72_DP + 0x3c4, 0x40);
    disp_and32(J72_DP + 0x6c0, ~12U);
    bool pll1 = disp_poll(J72_DP + 0x6c0, 0x10, 0x10, 50, 1000);
    disp_and32(J72_DP + 0x71c, ~0x80U);
    bool pll2 = pll1 && disp_poll(J72_DP + 0x6c0, 0x10, 0x10, 50, 1000);
    disp_and32(J72_DP + 0x1c, ~7U);
    disp_or32(J72_DP + 0x1c, 4);
    write32(J72_DP + 0x788, 0x80);
    write32(J72_DP + 0x390, 0x507);
    disp_and32(J72_DP + 0x1c, ~4U);
    bool hpd = disp_poll(J72_DP + 0x608, 0x40, 0x40, 50, 10000);
    u8 cap[16];
    memset(cap, 0, sizeof(cap));
    bool aux_ok = (pll2 && hpd) && j72_dp_aux(0x000, cap, sizeof(cap), false);
    if (!aux_ok) {
        printf("J72-AUTO: display Stage 3 failed (pll=%d hpd=%d aux=%d)\n", pll2, hpd, aux_ok);
        return -1;
    }

    /* Stage 4: 4-lane eDP link training */
    write32(J72_DP + 0x680, 6);
    write32(J72_DP + 0x3c4, 0x40);
    disp_and32(J72_DP + 0x6c0, ~12U);
    write32(J72_DP + 0x71c, 0x1d);
    disp_poll(J72_DP + 0x6c0, 0x10, 0x10, 50, 1000);
    disp_or32(J72_DP + 0x1c, 3);
    disp_or32(J72_DP + 0x724, 0x20);
    write32(J72_DP + 0x720, 0x40);
    write32(J72_DP + 0x684, 4);
    udelay(100);
    disp_and32(J72_DP + 0x724, ~0x20U);
    disp_and32(J72_DP + 0x1c, ~0x83U);
    for (int i = 0; i < 4; i++)
        write32(J72_DP + 0x68c + 4 * i, 0x3c);
    write32(J72_DP + 0x69c, 1);
    disp_or32(J72_DP + 0x60c, 8);
    {
        u8 b1 = 1, b0 = 0, bcfg[2] = {6, 0x84};
        j72_dp_aux(0x600, &b1, 1, true);
        j72_dp_aux(0x10a, &b1, 1, true);
        j72_dp_aux(0x107, &b0, 1, true);
        j72_dp_aux(0x100, bcfg, 2, true);
    }
    bool trained = false;
    u8 st[6];
    static const u32 delays_us[2] = {1500, 5000};
    for (int attempt = 0; attempt < 2; attempt++) {
        u8 pat1[5] = {0x21, 0, 0, 0, 0};
        u8 pat2[5] = {0x22, 0, 0, 0, 0};
        u8 pat0 = 0;
        write32(J72_DP + 0x688, 0x221);
        j72_dp_aux(0x102, pat1, 5, true);
        udelay(delays_us[attempt]);
        write32(J72_DP + 0x688, 0x222);
        j72_dp_aux(0x102, pat2, 5, true);
        udelay(delays_us[attempt]);
        write32(J72_DP + 0x688, 0x200);
        j72_dp_aux(0x102, &pat0, 1, true);
        memset(st, 0, sizeof(st));
        j72_dp_aux(0x202, st, 6, false);
        trained = ((st[0] & 0x77) == 0x77) && ((st[1] & 0x77) == 0x77) && ((st[2] & 1) != 0);
        if (trained)
            break;
    }
    if (!trained) {
        printf("J72-AUTO: display Stage 4 link training failed (%02x %02x %02x)\n",
               st[0], st[1], st[2]);
        return -1;
    }

    /* Stage 5: TG + Dither + Gamma/CSC + ADBE/ADP pipe pointing at 0x83d200000 + DP stream */
    static const u32 tvals[7] = {
        (2048U << 16) | 1536U, (7U << 16) | 14U, (1U << 16) | 15U,
        (3U << 16) | 54U, 0xf0000U, (6U << 16) | 1U, 0U,
    };
    u32 frame0 = read32(J72_ADBE + 0x1034);
    for (int i = 0; i < 7; i++)
        write32(J72_TG + 0x0c + 4 * i, tvals[i]);
    disp_or32(J72_TG + 4, 0x08000000U);
    disp_or32(J72_TG + 4, 0x04000000U);
    disp_or32(J72_TG + 4, 0x01000000U);
    write32(J72_DITHER + 0x84, 0x20000000U);
    write32(J72_DITHER + 4, 0x2042U);
    disp_or32(J72_TG + 4, 0x70000000U);
    for (u32 i = 0; i < 65; i++) {
        u32 v0 = (i * 2U) * 65535U / 128U;
        u32 v1 = (i < 64) ? ((i * 2U + 1U) * 65535U / 128U) : 65535U;
        u32 w = (v0 & 0xffffU) | ((v1 & 0xffffU) << 16);
        write32(J72_TG + 0x400 + 4 * i, w);
        write32(J72_TG + 0x800 + 4 * i, w);
        write32(J72_TG + 0xc00 + 4 * i, w);
    }
    for (u32 i = 0; i < 15; i++)
        write32(J72_TG + 0x1000 + 4 * i, (i == 0 || i == 6 || i == 12) ? 0x1000U : 0U);
    for (u32 i = 0; i < 257; i++) {
        u32 v0 = (i * 2U) * 1023U / 512U;
        u32 v1 = (i < 256) ? ((i * 2U + 1U) * 1023U / 512U) : 1023U;
        u32 w = (v0 & 0x3ffU) | ((v1 & 0x3ffU) << 16);
        write32(J72_TG + 0x1200 + 4 * i, w);
        write32(J72_TG + 0x2200 + 4 * i, w);
        write32(J72_TG + 0x3200 + 4 * i, w);
    }
    write32(J72_TG + 0x103c, 0x00ccccccU);
    disp_or32(J72_TG + 4, 0x00f00000U);
    disp_or32(J72_TG + 4, 0x0000c000U);

    write32(J72_ADBE + 0x104c, 1);
    write32(J72_ADBE + 0x1030, (1536U << 16) | 2048U);
    write32(J72_ADBE + 0x205c, 0x070807f8U);
    write32(J72_ADBE + 0x2060, 0x03e805dcU);
    write32(J72_ADBE + 0x105c, 0x57800007U);
    write32(J72_ADBE + 0x2068, 0x1000U);
    write32(J72_ADBE + 0x2078, 0x1000U);
    write32(J72_ADBE + 0x2088, 0x1000U);
    write32(J72_ADBE + 0x4048, 2);
    write32(J72_ADBE + 0x403c, (read32(J72_ADBE + 0x403c) & 0x700U) | 0x73U);
    write32(J72_ADBE + 0x5048, 2);
    write32(J72_ADBE + 0x503c, (read32(J72_ADBE + 0x503c) & 0x700U) | 0x73U);
    write32(J72_ADBE + 0x1068, 2);
    write32(J72_ADBE + 0x106c, 2);
    for (int i = 0; i < 3; i++) {
        u64 q = J72_ADBE + 0x3050 + 4 * i;
        write32(q, (read32(q) & 0x700U) | 0x39U);
        write32(J72_ADBE + 0x3088 + 4 * i, 1);
    }
    write32(J72_ADBE + 0x1054, 0x00200101U);
    write32(J72_ADBE + 0x2064, 0xbff00000U);
    write32(J72_ADBE + 0x203c, 0);
    write32(J72_ADBE + 0x4040, 0x001U);
    write32(J72_ADBE + 0x4044, 0x3d200000U);
    write32(J72_ADBE + 0x4048, (read32(J72_ADBE + 0x4048) & 0x3fU) | 6144U);
    write32(J72_ADBE + 0x404c, 0);
    write32(J72_ADBE + 0x4050, (1536U << 16) | 2048U);
    write32(J72_ADBE + 0x4054, 0);
    write32(J72_ADBE + 0x4058, (1536U << 16) | 2048U);
    write32(J72_ADBE + 0x405c, 1);
    write32(J72_ADBE + 0x4060, 0);
    write32(J72_ADBE + 0x4070, (1536U << 16) | 2048U);
    write32(J72_ADBE + 0x4080, 0);
    write32(J72_ADBE + 0x4084, 0);
    write32(J72_ADBE + 0x4088, 0x100000U);
    write32(J72_ADBE + 0x408c, 0x100000U);
    write32(J72_ADBE + 0x4090, 0x80U);
    write32(J72_ADBE + 0x2040, 0xffff0202U);
    disp_or32(J72_ADBE + 0x1038, 0x100U);
    disp_or32(J72_ADBE + 0x1038, 1U);
    disp_or32(J72_TG + 4, 0x80000000U);
    bool tg_ok = disp_poll(J72_TG + 4, 1, 1, 100, 1000);
    write32(J72_DP + 0x600, 0);
    write32(J72_DP + 0x3c, 0x20);
    write32(J72_DP + 0x604, 0xf0);
    write32(J72_DP + 0x44, 0);
    disp_and32(J72_DP + 0x608, ~3U);
    write32(J72_DP + 0x18, 0x9e);
    write32(J72_DP + 0x24, 0x10);
    disp_and32(J72_DP + 0x28, ~0x80U);
    disp_and32(J72_DP + 0x2c, ~8U);
    bool pll_ok = disp_poll(J72_DP + 0x6c0, 0x10, 0x10, 50, 1000);
    disp_and32(J72_DP + 0x60c, ~4U);
    write32(J72_DP + 0x70c, 0);
    write32(J72_DP + 0x710, 0x80);
    write32(J72_DP + 0x714, 0);
    disp_and32(J72_DP + 0x20, ~0x40U);
    write32(J72_DP + 0x800, 0x109);
    write32(J72_DP + 0x1d0, 0x12);
    write32(J72_DP + 0x1d4, 8);
    write32(J72_DP + 0x1d8, 8);
    write32(J72_DP + 0x1e0, 0x40);
    disp_or32(J72_DP + 0x640, 0x44);
    disp_or32(J72_DP + 0x20, 0x80);
    write32(J72_ADBE + 0x102c, 0xffffffffU);
    mdelay(100);
    u32 frame1 = read32(J72_ADBE + 0x1034);
    printf("J72-AUTO: display Stage 5 tg_ok=%d pll_ok=%d frame=%u->%u\n",
           tg_ok, pll_ok, frame0, frame1);
    return (tg_ok && pll_ok) ? 0 : -1;
}

#define J72_I2C_MTXFIFO        0x00U
#define J72_I2C_MRXFIFO        0x04U
#define J72_I2C_SMSTA          0x14U
#define J72_I2C_IMASK          0x18U
#define J72_I2C_CTL            0x1cU
#define J72_I2C_REV            0x28U
#define J72_I2C_MTX_READ       BIT(10)
#define J72_I2C_MTX_STOP       BIT(9)
#define J72_I2C_MTX_START      BIT(8)
#define J72_I2C_MRX_EMPTY      BIT(8)
#define J72_I2C_SMSTA_XEN      BIT(27)
#define J72_I2C_SMSTA_ERR      (BIT(6) | BIT(21) | BIT(22) | BIT(23))
#define J72_I2C_CTL_EN         BIT(11)
#define J72_I2C_CTL_MTR        BIT(9)
#define J72_I2C_CTL_LEGACY_100 (0x700U | 15U)

static int j72_i2c_open(const char *adt_node, u64 *base_out, u32 *ctl_out)
{
    int path[8];
    if (adt_path_offset_trace(adt, adt_node, path) < 0)
        return -1;
    u64 base = 0;
    if (adt_get_reg(adt, path, "reg", 0, &base, NULL) < 0 || !base)
        return -1;
    if (pmgr_adt_power_enable(adt_node) < 0)
        return -1;

    u32 rev = read32(base + J72_I2C_REV);
    u32 ctl = J72_I2C_CTL_LEGACY_100 | ((rev >= 6U) ? J72_I2C_CTL_EN : 0U);
    write32(base + J72_I2C_IMASK, 0);
    write32(base + J72_I2C_CTL, ctl | J72_I2C_CTL_MTR);
    for (int i = 0; i < 64; i++) {
        if (read32(base + J72_I2C_MRXFIFO) & J72_I2C_MRX_EMPTY)
            break;
    }
    write32(base + J72_I2C_SMSTA, 0xffffffffU);
    write32(base + J72_I2C_CTL, ctl);
    *base_out = base;
    *ctl_out = ctl;
    return 0;
}

static int j72_i2c_wait(u64 base, u32 ctl)
{
    if (poll32(base + J72_I2C_SMSTA, J72_I2C_SMSTA_XEN, J72_I2C_SMSTA_XEN, 25000)) {
        write32(base + J72_I2C_CTL, ctl | J72_I2C_CTL_MTR);
        write32(base + J72_I2C_SMSTA, 0xffffffffU);
        return -1;
    }
    u32 st = read32(base + J72_I2C_SMSTA);
    write32(base + J72_I2C_SMSTA, st);
    if (st & J72_I2C_SMSTA_ERR) {
        write32(base + J72_I2C_CTL, ctl | J72_I2C_CTL_MTR);
        return -1;
    }
    return 0;
}

static int j72_i2c_rd1(u64 base, u32 ctl, u8 addr, u16 reg, bool reg16, u8 *out)
{
    write32(base + J72_I2C_SMSTA, 0xffffffffU);
    write32(base + J72_I2C_CTL, ctl);
    write32(base + J72_I2C_MTXFIFO, J72_I2C_MTX_START | ((u32)addr << 1));
    if (reg16)
        write32(base + J72_I2C_MTXFIFO, (reg >> 8) & 0xffU);
    write32(base + J72_I2C_MTXFIFO, reg & 0xffU);
    write32(base + J72_I2C_MTXFIFO, J72_I2C_MTX_START | ((u32)addr << 1) | 1U);
    write32(base + J72_I2C_MTXFIFO, J72_I2C_MTX_READ | J72_I2C_MTX_STOP | 1U);
    if (j72_i2c_wait(base, ctl) < 0)
        return -1;
    u32 rx = read32(base + J72_I2C_MRXFIFO);
    if (rx & J72_I2C_MRX_EMPTY)
        return -1;
    *out = (u8)(rx & 0xffU);
    return 0;
}

static int j72_i2c_wr1(u64 base, u32 ctl, u8 addr, u16 reg, bool reg16, u8 val)
{
    write32(base + J72_I2C_SMSTA, 0xffffffffU);
    write32(base + J72_I2C_CTL, ctl);
    write32(base + J72_I2C_MTXFIFO, J72_I2C_MTX_START | ((u32)addr << 1));
    if (reg16)
        write32(base + J72_I2C_MTXFIFO, (reg >> 8) & 0xffU);
    write32(base + J72_I2C_MTXFIFO, reg & 0xffU);
    write32(base + J72_I2C_MTXFIFO, J72_I2C_MTX_STOP | (u32)val);
    return j72_i2c_wait(base, ctl);
}

/*
 * Clear iOS warm-boot charger state so Linux's apple-tristar-charger probes
 * cleanly just as it does after a cold iBoot boot:
 *  - D2089 PMIC (i2c0 0x3c) reg 0x0010 bit 2 (INPUT_SUSPEND), left set by iOS
 *    on unplugged warm boots (never touch bit 0 standby).
 *  - CBTL1610 Tristar (i2c2 0x1a) regs 0x01 (CBTL_MUX_ROUTE) & 0x03
 *    (CBTL_MUX_STATE), left non-zero (0x01/0x00) by iOS on plugged-in boots.
 * Non-fatal: never block Linux boot if an I2C transfer fails.
 */
static void j72_warm_charger_prep(void)
{
    u64 base = 0;
    u32 ctl = 0;
    u8 v = 0, v2 = 0;

    if (j72_i2c_open("/arm-io/i2c0", &base, &ctl) == 0 &&
        j72_i2c_rd1(base, ctl, 0x3c, 0x0010, true, &v) == 0) {
        if (v & 0x04U) {
            u8 next = (u8)(v & ~0x04U);
            if (j72_i2c_wr1(base, ctl, 0x3c, 0x0010, true, next) == 0 &&
                j72_i2c_rd1(base, ctl, 0x3c, 0x0010, true, &v2) == 0)
                printf("J72-AUTO: PMIC 0x0010 cleared INPUT_SUSPEND %#02x->%#02x\n", v, v2);
        } else {
            printf("J72-AUTO: PMIC 0x0010=%#02x (ok)\n", v);
        }
    } else {
        printf("J72-AUTO: PMIC 0x0010 prep skipped (i2c0 unavailable)\n");
    }

    if (j72_i2c_open("/arm-io/i2c2", &base, &ctl) == 0) {
        for (u8 reg = 0x01; reg <= 0x03; reg += 2) {
            if (j72_i2c_rd1(base, ctl, 0x1a, reg, false, &v) == 0 && v != 0) {
                if (j72_i2c_wr1(base, ctl, 0x1a, reg, false, 0x00) == 0 &&
                    j72_i2c_rd1(base, ctl, 0x1a, reg, false, &v2) == 0)
                    printf("J72-AUTO: Tristar %#02x cleared %#02x->%#02x\n", reg, v, v2);
            }
        }
    } else {
        printf("J72-AUTO: Tristar mux prep skipped (i2c2 unavailable)\n");
    }
}

static int j72_restore_post_smp_sites(const struct j72_entry_header *rec)
{
    if (J72_POST_SMP_RESTORE_COUNT == 0U) {
        if (rec->flags & J72_ENTRY_FLAG_HOOK_RESTORE_NEEDED) {
            printf("J72-AUTO: hook restore required but no restore sites configured\n");
            return -1;
        }
        return 0;
    }

    for (size_t i = 0; i < J72_POST_SMP_RESTORE_COUNT; i++) {
        const struct warm_post_smp_restore_site *s = &j72_post_smp_restore_sites[i];
        if ((s->page_pa & (CSTAR_PAGE - 1)) ||
            s->page_pa < rec->phys_base ||
            s->page_pa + CSTAR_PAGE > rec->phys_base + rec->mem_size ||
            (s->word_offset & 3U) || s->word_offset > CSTAR_PAGE - 4U ||
            (s->guard_offset & 3U) || s->guard_offset > CSTAR_PAGE - 8U) {
            printf("J72-AUTO: invalid post-SMP restore site %zu\n", i);
            return -1;
        }

        volatile u32 *page = (volatile u32 *)(uintptr_t)s->page_pa;
        u32 g0 = page[s->guard_offset >> 2];
        u32 g1 = page[(s->guard_offset >> 2) + 1U];
        u32 cur = page[s->word_offset >> 2];

        if (g0 == s->guard_w0 && g1 == s->guard_w1 && cur != s->orig_word) {
            page[s->word_offset >> 2] = s->orig_word;
            dc_civac_range((void *)(uintptr_t)s->page_pa, CSTAR_PAGE);
            ic_ivau_range((void *)(uintptr_t)s->page_pa, CSTAR_PAGE);
            sysop("dsb sy");
            sysop("isb");
            printf("J72-AUTO: restored site %zu at %#lx+%#x: %#x -> %#x\n",
                   i, s->page_pa, s->word_offset, cur, s->orig_word);
        }

        struct j72_sha256 ctx;
        u8 digest[32];
        j72_sha256_init(&ctx);
        j72_sha256_update(&ctx, (const void *)(uintptr_t)s->page_pa, CSTAR_PAGE);
        j72_sha256_final(&ctx, digest);
        if (memcmp(digest, s->expected_page_sha256, 32) != 0) {
            printf("J72-AUTO: post-SMP restore site %zu SHA-256 mismatch; refusing boot\n", i);
            return -1;
        }
        printf("J72-AUTO: post-SMP restore site %zu SHA-256 verified clean\n", i);
    }
    return 0;
}

static int peek_kernel_header_any(const u8 *head, size_t len, bool *is_gz,
                                  struct kernel_header *hdr)
{
    *is_gz = (len >= 2 && head[0] == 0x1f && head[1] == 0x8b);
    if (!*is_gz) {
        if (len < sizeof(*hdr)) {
            printf("J72-AUTO: uncompressed kernel header too short (%zu)\n", len);
            return -1;
        }
        memcpy(hdr, head, sizeof(*hdr));
        if (hdr->magic != ARM64_MAGIC || hdr->text_offset != 0 || !hdr->image_size) {
            printf("J72-AUTO: bad ARM64 kernel header magic=%#x text_off=%#lx image_size=%#lx\n",
                   hdr->magic, hdr->text_offset, hdr->image_size);
            return -1;
        }
        return 0;
    }
    return peek_gz_kernel_header(head, len, hdr);
}

static bool locate_staged_ans1_fw(const struct j72_entry_header *rec,
                                  const u8 **fw_out, size_t *len_out)
{
    const u8 *base = (const u8 *)_base;
    const u8 *p = (const u8 *)_payload_start;
    size_t loader_bytes = (size_t)(p - base);

    if (!rec || rec->asset_bytes <= loader_bytes + 16U)
        return false;
    const u8 *end = base + rec->asset_bytes;

    for (const u8 *scan = p; scan + 16U <= end; scan += 4) {
        if (scan[0] != 'j' || scan[1] != '7')
            continue;
        if (memcmp(scan, j72_ans1_fw_tag, sizeof(j72_ans1_fw_tag)) != 0)
            continue;
        u32 fw_len = get_le32(scan + sizeof(j72_ans1_fw_tag));
        if (fw_len >= 0x4b000U && fw_len <= 0x100000U &&
            (size_t)(end - (scan + 16U)) == (size_t)fw_len) {
            *fw_out = scan + 16U;
            *len_out = fw_len;
            return true;
        }
    }
    return false;
}

/* Restore the 8 Bridge 10 fabric registers cleared by iOS S2R and reload
 * clean ANS1 cold-boot firmware into 0x83f800000 (8 MiB), preserving the
 * live 208-byte per-device STKG TLV at +0x4a000 and zeroing .bss. */
static int j72_ans1_prep_from_buf(const u8 *fw, size_t fw_len)
{
    static const struct {
        u64 pa;
        u32 val;
    } bridge10_writes[] = {
        { 0x208000014ULL, 0x80010004U },
        { 0x208001000ULL, 0xc00f000fU },
        { 0x208020008ULL, 0x00000909U },
        { 0x20802000cULL, 0x00000909U },
        { 0x208030008ULL, 0x00000505U },
        { 0x20803000cULL, 0x00000505U },
        { 0x208031008ULL, 0x00000505U },
        { 0x20803100cULL, 0x00000505U },
    };
    const u64 ans_pa = 0x83f800000ULL;
    const size_t ans_len = 0x800000UL;
    const size_t text_sz = 0x4a000UL;
    const size_t tlv_sz = 0xd0UL;

    if (!fw || fw_len < text_sz + tlv_sz || fw_len > ans_len) {
        printf("J72-AUTO: invalid staged ANS1 firmware length %zu\n", fw_len);
        return -1;
    }

    for (size_t i = 0; i < ARRAY_SIZE(bridge10_writes); i++)
        write32(bridge10_writes[i].pa, bridge10_writes[i].val);
    sysop("dsb sy");

    u8 *ram = (u8 *)(uintptr_t)ans_pa;
    dc_civac_range(ram + text_sz, tlv_sz);
    u32 saved_tlv[0xd0 / 4];
    memcpy(saved_tlv, ram + text_sz, tlv_sz);
    if (saved_tlv[0] != 0x53544b47U) {
        printf("J72-AUTO: ANS1 live TLV magic=%#x != STKG; aborting\n", saved_tlv[0]);
        return -1;
    }

    memcpy(ram, fw, text_sz);
    memcpy(ram + text_sz, saved_tlv, tlv_sz);
    if (fw_len > text_sz + tlv_sz)
        memcpy(ram + text_sz + tlv_sz, fw + text_sz + tlv_sz, fw_len - (text_sz + tlv_sz));
    if (ans_len > fw_len)
        memset(ram + fw_len, 0, ans_len - fw_len);
    dc_civac_range(ram, ans_len);
    sysop("dsb sy");
    printf("J72-AUTO: ANS1 cold prep OK (fw=%zu stkg=%#x)\n", fw_len, saved_tlv[0]);
    return 0;
}

static int j72_cstar_finish_boot(const struct j72_entry_header *rec, bool is_gz,
                                 u64 expected_image_size, size_t kernel_file_len,
                                 size_t initrd_len, const char *cmdline)
{
    u64 kernel_pa = cstar_plan_report.region[CSTAR_R_KERNEL][0];
    u64 kernel_cap = cstar_plan_report.region[CSTAR_R_KERNEL][1];
    u64 initrd_pa = cstar_plan_report.region[CSTAR_R_INITRD][0];
    u64 fdt_pa = cstar_plan_report.region[CSTAR_R_FDT][0];
    u64 bitmap_pa = cstar_plan_report.region[CSTAR_R_BITMAP][0];
    u64 gz_pa = cstar_plan_report.region[CSTAR_R_GZ][0];
    u64 dtb_pa = cstar_plan_report.region[CSTAR_R_DTB][0];

    /* 1. Copy keep bitmap and verify readback */
    memcpy((void *)(uintptr_t)bitmap_pa, (const void *)(uintptr_t)cstar_plan_report.bitmap_pa,
           cstar_plan_report.bitmap_len);
    if (memcmp((const void *)(uintptr_t)bitmap_pa,
               (const void *)(uintptr_t)cstar_plan_report.bitmap_pa,
               cstar_plan_report.bitmap_len) != 0) {
        printf("J72-AUTO: keep bitmap readback mismatch\n");
        return -1;
    }

    /* 2. Decompress kernel if gzip, verify ARM64 header, flush I/D cache */
    u64 image_len = kernel_file_len;
    if (is_gz) {
        unsigned int dest_len = (unsigned int)kernel_cap;
        unsigned int src_len = (unsigned int)kernel_file_len;
        int tinf_rc = tinf_gzip_uncompress((void *)(uintptr_t)kernel_pa, &dest_len,
                                           (const void *)(uintptr_t)gz_pa, &src_len);
        if (tinf_rc != TINF_OK) {
            printf("J72-AUTO: kernel gzip decompress failed (%d)\n", tinf_rc);
            return -1;
        }
        image_len = dest_len;
    }
    const struct kernel_header *live = (const struct kernel_header *)(uintptr_t)kernel_pa;
    if (image_len < sizeof(*live) || live->magic != ARM64_MAGIC || live->text_offset != 0 ||
        live->image_size != expected_image_size || live->image_size < image_len) {
        printf("J72-AUTO: unpacked kernel header mismatch\n");
        return -1;
    }
    dc_cvau_range((void *)(uintptr_t)kernel_pa, image_len);
    ic_ivau_range((void *)(uintptr_t)kernel_pa, image_len);
    printf("J72-AUTO: kernel ready %lu bytes at %#lx\n", image_len, kernel_pa);

    /* 3. Set /chosen bootargs + warm markers + initrd */
    if (kboot_set_chosen("bootargs", cmdline) < 0 ||
        kboot_set_chosen("linux,booted-from-kexec", "") < 0 ||
        kboot_set_chosen("linux,booted-from-ios", "") < 0) {
        printf("J72-AUTO: kboot_set_chosen failed\n");
        return -1;
    }
    if (initrd_len)
        kboot_set_initrd((void *)(uintptr_t)initrd_pa, initrd_len);

    /* 4. Wake CPU1 via WFE spin-table mode BEFORE kboot_prepare_dt & hook restore */
    if (!wdt_j72_arm_checked(60))
        return -1;
    smp_set_wfe_mode(true);
    smp_start_secondaries();
    if (!smp_is_alive(1)) {
        printf("J72-AUTO: CPU1 did not check in to spin_table[1]\n");
        return -1;
    }
    printf("J72-AUTO: CPU1 alive in spin_table[1]\n");

    /* 5. Prepare and finalize C* K2 FDT */
    if (kboot_prepare_dt((void *)(uintptr_t)dtb_pa) != 0) {
        printf("J72-AUTO: kboot_prepare_dt failed\n");
        return -1;
    }
    u64 k2_rc = kboot_cstar_k2_finalize(fdt_pa, J72_FDT_MAX, bitmap_pa,
                                        cstar_plan_report.bitmap_len);
    if (k2_rc != 0) {
        printf("J72-AUTO: kboot_cstar_k2_finalize failed (%lu)\n", k2_rc);
        return -1;
    }
    if (get_be32((const u8 *)(uintptr_t)fdt_pa) != FDT_MAGIC_BE ||
        get_be32((const u8 *)(uintptr_t)fdt_pa + 4) != (u32)J72_FDT_MAX) {
        printf("J72-AUTO: finalized FDT header invalid\n");
        return -1;
    }

    /* 6. Init cpufreq, J72 eDP/ADBE display, and warm PMIC/Tristar charger state */
    if (!wdt_j72_arm_checked(60))
        return -1;
    cpufreq_init();
    if (j72_warm_display_init() < 0)
        return -1;
    j72_warm_charger_prep();

    /* 7. Restore post-SMP XNU sites AFTER CPU1 is awake so WatchTower stays happy */
    if (j72_restore_post_smp_sites(rec) < 0)
        return -1;

    /* 8. Fresh 60s safety watchdog into Linux boot */
    if (!wdt_j72_arm_checked(60))
        return -1;

    printf("J72-AUTO: handing off to C* Linux kernel=%#lx fdt=%#lx\n", kernel_pa, fdt_pa);
    return kboot_boot((void *)(uintptr_t)kernel_pa);
}

static int j72_cstar_bls_autoboot(const struct j72_entry_header *rec,
                                  const u8 *ans1_fw, size_t ans1_len)
{
    static char entry_id[256];
    static u8 probe_head[4096];
    struct j72_bls_entry_sizes sz;
    struct kernel_header hdr;
    struct j72_bls_files files;
    bool is_gz = false;

    if (!wdt_j72_arm_checked(60))
        return -1;

    if (j72_ans1_prep_from_buf(ans1_fw, ans1_len) < 0)
        return -1;

    if (!main_storage_init()) {
        printf("J72-AUTO: BLS main_storage_init failed\n");
        return -1;
    }

    int picked = rust_boot_entry_pick(NULL, entry_id, sizeof(entry_id));
    if (picked != 1) {
        printf("J72-AUTO: BLS rust_boot_entry_pick returned %d\n", picked);
        main_storage_shutdown();
        return -1;
    }
    printf("J72-AUTO: BLS picked entry '%s'\n", entry_id);

    memset(&sz, 0, sizeof(sz));
    if (rust_boot_entry_probe(entry_id, NULL, probe_head, sizeof(probe_head), &sz) != 0) {
        printf("J72-AUTO: BLS rust_boot_entry_probe failed\n");
        main_storage_shutdown();
        return -1;
    }
    if (!sz.devicetree || peek_kernel_header_any(probe_head, sz.head, &is_gz, &hdr) < 0) {
        printf("J72-AUTO: BLS invalid kernel/dtb sizes (k=%zu i=%zu dtb=%zu)\n",
               sz.kernel, sz.initrd, sz.devicetree);
        main_storage_shutdown();
        return -1;
    }

    u64 kernel_alloc_size = ALIGN_UP(hdr.image_size, CSTAR_SZ_2M);
    u64 plan_rc = cstar_plan_only(kernel_alloc_size, sz.initrd, J72_FDT_MAX,
                                  is_gz ? sz.kernel : 0, sz.devicetree, J72_SEARCH_BASE);
    if (plan_rc != 0 || cstar_plan_report.status != 0 ||
        !plan_regions_safe(rec, &cstar_plan_report)) {
        printf("J72-AUTO: BLS cstar_plan_only failed rc=%lu status=%lu\n",
               plan_rc, cstar_plan_report.status);
        main_storage_shutdown();
        return -1;
    }

    int kernel_region = is_gz ? CSTAR_R_GZ : CSTAR_R_KERNEL;
    struct j72_bls_dest dests[3] = {
        { (void *)(uintptr_t)cstar_plan_report.region[kernel_region][0],
          (size_t)cstar_plan_report.region[kernel_region][1] },
        { (void *)(uintptr_t)cstar_plan_report.region[CSTAR_R_INITRD][0],
          (size_t)cstar_plan_report.region[CSTAR_R_INITRD][1] },
        { (void *)(uintptr_t)cstar_plan_report.region[CSTAR_R_DTB][0],
          (size_t)cstar_plan_report.region[CSTAR_R_DTB][1] },
    };

    if (!wdt_j72_arm_checked(60)) {
        main_storage_shutdown();
        return -1;
    }

    memset(&files, 0, sizeof(files));
    u64 t0 = get_ticks();
    int load_rc = rust_boot_entry_load_into(entry_id, NULL, dests, &files);
    u64 load_ms = ticks_to_msecs(get_ticks() - t0);

    /* Park ANS1 cleanly via IOP-only sleep (~7 ms, zero NAND writes). */
    main_storage_shutdown();

    if (load_rc < 0 || files.kernel_size != sz.kernel || files.initrd_size != sz.initrd ||
        files.devicetree_size != sz.devicetree || !files.options || !files.options[0]) {
        printf("J72-AUTO: BLS load failed rc=%d (k=%zu/%zu i=%zu/%zu dtb=%zu/%zu)\n",
               load_rc, files.kernel_size, sz.kernel, files.initrd_size, sz.initrd,
               files.devicetree_size, sz.devicetree);
        return -1;
    }

    size_t opt_len = strlen(files.options);
    if (opt_len >= sizeof(j72_autoboot_cmdline)) {
        printf("J72-AUTO: BLS options too long (%zu)\n", opt_len);
        return -1;
    }
    memcpy(j72_autoboot_cmdline, files.options, opt_len + 1);
    printf("J72-AUTO: BLS loaded k=%zu i=%zu dtb=%zu in %lu ms\n",
           sz.kernel, sz.initrd, sz.devicetree, load_ms);

    /* Re-stage clean cold ANS1 firmware while ANS1 CPU is stopped & powered off,
     * clearing the 0xcafe4b0b sleep marker so Linux boots ANS1 cold cleanly. */
    if (j72_ans1_prep_from_buf(ans1_fw, ans1_len) < 0)
        return -1;

    return j72_cstar_finish_boot(rec, is_gz, hdr.image_size, sz.kernel, sz.initrd,
                                 j72_autoboot_cmdline);
}

int j72_cstar_autoboot(void)
{
    const struct j72_entry_header *rec = j72_entry_current();
    const u8 *ans1_fw = NULL;
    size_t ans1_len = 0;
    struct j72_staged_payload pay;

    if (!rec) {
        printf("J72-AUTO: no validated j72_entry_header\n");
        return -1;
    }

    /* Native XBOOTLDR BLS path when staged asset carries j72_ans1_fw trailer. */
    if (locate_staged_ans1_fw(rec, &ans1_fw, &ans1_len)) {
        printf("J72-AUTO: staged ANS1 fw found (%zu B); using native XBOOTLDR BLS path\n",
               ans1_len);
        return j72_cstar_bls_autoboot(rec, ans1_fw, ans1_len);
    }

    /* Fallback: V196/V197 packed-RAM staged asset path. */
    if (locate_staged_payload(rec, &pay) < 0)
        return -1;

    int cmd_n = snprintf(j72_autoboot_cmdline, sizeof(j72_autoboot_cmdline), "%s%s%s",
                         j72_cstar_bootargs_prefix, pay.root_arg, j72_cstar_bootargs_suffix);
    if (cmd_n <= 0 || (size_t)cmd_n >= sizeof(j72_autoboot_cmdline)) {
        printf("J72-AUTO: bootargs assembly overflow\n");
        return -1;
    }

    if (!wdt_j72_arm_checked(60))
        return -1;

    u64 plan_rc = cstar_plan_only(pay.kernel_alloc_size, pay.initrd_len, J72_FDT_MAX,
                                  pay.kernel_gz_len, pay.dtb_len, J72_SEARCH_BASE);
    if (plan_rc != 0 || cstar_plan_report.status != 0) {
        printf("J72-AUTO: cstar_plan_only failed rc=%lu status=%lu\n",
               plan_rc, cstar_plan_report.status);
        return -1;
    }

    if (!plan_regions_safe(rec, &cstar_plan_report))
        return -1;

    memcpy((void *)(uintptr_t)cstar_plan_report.region[CSTAR_R_DTB][0], pay.dtb, pay.dtb_len);
    memcpy((void *)(uintptr_t)cstar_plan_report.region[CSTAR_R_INITRD][0], pay.initrd,
           pay.initrd_len);
    memcpy((void *)(uintptr_t)cstar_plan_report.region[CSTAR_R_GZ][0], pay.kernel_gz,
           pay.kernel_gz_len);

    return j72_cstar_finish_boot(rec, true, pay.image_size, pay.kernel_gz_len, pay.initrd_len,
                                 j72_autoboot_cmdline);
}

#else

int j72_cstar_autoboot(void)
{
    return -1;
}

#endif

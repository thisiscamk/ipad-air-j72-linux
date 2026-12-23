// SPDX-License-Identifier: GPL-2.0
/* J72 V116 pre-allocated repeatable signed-XNU CPACR check-in. */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/gfp.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/printk.h>
#include <linux/io.h>
#include <linux/preempt.h>
#include <linux/spinlock.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/smp.h>
#include <linux/delay.h>
#include <linux/rcupdate.h>
#include <linux/srcu.h>
#include <linux/sched/signal.h>
#include <linux/interrupt.h>
#include <linux/vmalloc.h>
#include <asm/fpsimd.h>
#include <asm/arch_timer.h>
#include <asm/cacheflush.h>
#include <asm/sysreg.h>
#include "v116_context.h"

/* Hooks exported by the deployed J72 kernel build. */
extern int (*j72_fp_trap_hook)(struct pt_regs *regs);
extern void (*j72_fiq_slice_hook)(void);
extern void (*j72_slice_exit_hook)(unsigned int reason);
extern struct srcu_struct j72_fp_hook_srcu;

#define V116_ADDR_MASK 0x0000fffffffff000ULL
#define V116_TABLE 0x3ULL
#define V116_AF (1ULL << 10)
#define V116_INNER (3ULL << 8)
#define V116_AP_RO (1ULL << 7)
#define V116_PXN (1ULL << 53)
#define V116_UXN (1ULL << 54)
#define V116_RAM_LO 0x800400000ULL
#define V116_RAM_HI 0x83d200000ULL
#define V116_XNU_ROOT 0x80544d000ULL
#define V116_SIGNED_PA 0x803ba5848ULL
#define V116_OPCODE 0xd5181040U
#define V116_WD1_PA 0x20e027000ULL
#define V116_WD1_BITE_TICKS 1440000000U
#define V116_RESUME_OFFSET 0x280
#define V116_ABORT_OFFSET 0x680
#define V116_AIC_PA 0x20e100000ULL
#define V116_AIC_SIZE 0x8000
#define V116_AIC_IPI_PAGE_PA 0x20e102000ULL
#define V116_AIC_HW_PAGE_PA 0x20e104000ULL
#define V116_AIC_IPI_SELF 0x80000000U
#define V116_VECTOR_ELR_OFFSET 0x880
#define V116_VECTOR_RESUME_OFFSET 0x888
#define V116_VECTOR_ABORT_OFFSET 0x890
#define V116_VECTOR_CTX_OFFSET 0x898
#define V116_MAX_CPUS 2

extern const u8 v116_low_blob[], v116_low_blob_end[];
extern const u8 v116_vector_blob[], v116_vector_blob_end[];
extern int v116_high_enter(struct v116_context *context, phys_addr_t root_pa,
			  phys_addr_t code_pa, phys_addr_t context_pa);

static bool run;
static unsigned long xnu_mair, xnu_tcr, xnu_ttbr1, signed_va, xnu_sctlr;
static bool use_xnu_sctlr;
static bool use_xnu_vbar;
static bool use_xnu_mdscr = true;
static bool use_xnu_hid3 = true;
static bool use_xnu_cntkctl = true;
static bool use_ttbr0_asid1 = true;
static unsigned int max_kpp_retries = 0;
static unsigned int window_iters = 1;
static unsigned int op_mode;
static unsigned int spin_ticks = 1200000;
static unsigned int tock_method = 1;
static unsigned int slice_budget_us = 2000;
static unsigned int slice_cooldown_us = 500;
static bool transparent;
module_param(run, bool, 0400);
module_param(xnu_mair, ulong, 0400);
module_param(xnu_tcr, ulong, 0400);
module_param(xnu_ttbr1, ulong, 0400);
module_param(signed_va, ulong, 0400);
module_param(xnu_sctlr, ulong, 0400);
module_param(use_xnu_sctlr, bool, 0600);
module_param(use_xnu_vbar, bool, 0600);
module_param(use_xnu_mdscr, bool, 0600);
module_param(use_xnu_hid3, bool, 0600);
module_param(use_xnu_cntkctl, bool, 0600);
module_param(use_ttbr0_asid1, bool, 0600);
module_param(max_kpp_retries, uint, 0600);
module_param(window_iters, uint, 0600);
module_param(op_mode, uint, 0600);
module_param(spin_ticks, uint, 0600);
module_param(tock_method, uint, 0600);
module_param(slice_budget_us, uint, 0600);
module_param(slice_cooldown_us, uint, 0600);

struct v116_pages {
	struct page *root, *l2, *l3, *aic_l2, *aic_l3, *payload, *ab_page;
	u64 *root_va, *l2_va, *l3_va, *aic_l2_va, *aic_l3_va;
	phys_addr_t code_pa;
	phys_addr_t fake_page_pa;
	struct v116_context *ctx;
};

static u64 v116_index(u64 va, unsigned shift, bool xnu_root)
{
	u64 mask = (shift == 30 && xnu_root) ? 0xff : 0x1ff;

	return (va >> shift) & mask;
}

static phys_addr_t v116_walk(struct v116_pages *p, bool xnu_root,
                                    phys_addr_t va)
{
    u64 entry, *l2, *l3;
    phys_addr_t next;

    if (!xnu_root) {
        entry = p->root_va[v116_index(va, 39, false)];
        if ((entry & 3) != V116_TABLE ||
            (entry & V116_ADDR_MASK) != page_to_phys(p->root))
            return 0;
    }
    entry = p->root_va[v116_index(va, 30, true)];
    next = entry & V116_ADDR_MASK;
    if ((entry & 3) != V116_TABLE)
        return 0;
    if (next == page_to_phys(p->l2))
        l2 = p->l2_va;
    else if (next == page_to_phys(p->aic_l2))
        l2 = p->aic_l2_va;
    else
        return 0;
    entry = l2[v116_index(va, 21, true)];
    next = entry & V116_ADDR_MASK;
    if ((entry & 3) != V116_TABLE)
        return 0;
    if (next == page_to_phys(p->l3))
        l3 = p->l3_va;
    else if (next == page_to_phys(p->aic_l3))
        l3 = p->aic_l3_va;
    else
        return 0;
    entry = l3[v116_index(va, 12, true)];
    if ((entry & 3) != V116_TABLE)
        return 0;
    return (entry & V116_ADDR_MASK) | (va & 0xfff);
}

static void v116_free(struct v116_pages *p)
{
	if (p->payload)
		__free_pages(p->payload, 2);
	if (p->ab_page)
		__free_page(p->ab_page);
	if (p->aic_l3)
		__free_page(p->aic_l3);
	if (p->aic_l2)
		__free_page(p->aic_l2);
	if (p->l3)
		__free_page(p->l3);
	if (p->l2)
		__free_page(p->l2);
	if (p->root)
		__free_page(p->root);
}

static bool v116_read_phys64(phys_addr_t pa, u64 *value)
{
	void *mapping;

	if (pa < V116_RAM_LO || pa > V116_RAM_HI - sizeof(*value))
		return false;
	mapping = memremap(pa, sizeof(*value), MEMREMAP_WB);
	if (!mapping)
		return false;
	*value = READ_ONCE(*(u64 *)mapping);
	memunmap(mapping);
	return true;
}

static bool v116_read_phys32(phys_addr_t pa, u32 *value)
{
	void *mapping;

	if (pa < V116_RAM_LO || pa > V116_RAM_HI - sizeof(*value))
		return false;
	mapping = memremap(pa, sizeof(*value), MEMREMAP_WB);
	if (!mapping)
		return false;
	*value = READ_ONCE(*(u32 *)mapping);
	memunmap(mapping);
	return true;
}

static bool v116_find_xnu_l3(u64 va, phys_addr_t *l3_pa_out)
{
	static const unsigned shifts[] = { 30, 21 };
	static const u64 masks[] = { 0xff, 0x1ff };
	phys_addr_t table = V116_XNU_ROOT;
	u64 pte = 0;
	unsigned i;

	*l3_pa_out = 0;
	for (i = 0; i < 2; ++i) {
		if (table < V116_RAM_LO || table > V116_RAM_HI - PAGE_SIZE ||
		    !v116_read_phys64(table + (((va >> shifts[i]) & masks[i]) * 8), &pte))
			return false;
		if ((pte & 3) != V116_TABLE)
			return false;
		table = pte & V116_ADDR_MASK;
	}
	if (table < V116_RAM_LO || table > V116_RAM_HI - PAGE_SIZE)
		return false;
	*l3_pa_out = table;
	return true;
}

static u64 v116_fnv_page(const u8 *bytes)
{
	u64 fnv = 14695981039346656037ULL;
	unsigned i;

	for (i = 0; i < PAGE_SIZE; ++i) {
		fnv ^= READ_ONCE(bytes[i]);
		fnv *= 1099511628211ULL;
	}
	return fnv;
}

#define V116_SCAN_LO_PA 0x800600000ULL
#define V116_SCAN_LO_PAGES 20008U
#define V116_SCAN_BAND0_PAGES 12282U
#define V116_SCAN_FL_PA 0x805428000ULL
#define V116_SCAN_FL_PAGES 28U
#define V116_SCAN_HI_PA 0x805444000ULL
#define V116_SCAN_HI_PAGES 956U
#define V116_SCAN_PAGES (V116_SCAN_LO_PAGES + V116_SCAN_FL_PAGES + V116_SCAN_HI_PAGES)

static u64 v116_hash_page64(const void *page)
{
	const u64 *q = page;
	u64 h = 14695981039346656037ULL;
	unsigned i;

	for (i = 0; i < PAGE_SIZE / sizeof(u64); ++i) {
		h ^= READ_ONCE(q[i]);
		h *= 1099511628211ULL;
	}
	return h;
}

static bool v116_xnu_walk(void)
{
	phys_addr_t table = V116_XNU_ROOT, entry_pa, next;
	u64 entry;
	u32 opcode;
	unsigned shifts[] = { 30, 21, 12 };
	unsigned i;

	if (xnu_ttbr1 != V116_XNU_ROOT ||
	    xnu_mair != 0x0000044f00bb44ffULL ||
	    xnu_tcr != 0x00000022a51a251aULL ||
	    (signed_va >> 48) != 0xffff ||
	    (signed_va & 0xfff) != (V116_SIGNED_PA & 0xfff))
		return false;
	for (i = 0; i < 3; ++i) {
		u64 mask = (i == 0) ? 0xff : 0x1ff;

		entry_pa = table + (((signed_va >> shifts[i]) & mask) * 8);
		if (!v116_read_phys64(entry_pa, &entry) ||
		    (entry & 3) != V116_TABLE)
			return false;
		next = entry & V116_ADDR_MASK;
		if (i < 2) {
			if (next < V116_RAM_LO || next > V116_RAM_HI - PAGE_SIZE)
				return false;
			table = next;
		} else if ((next | (signed_va & 0xfff)) != V116_SIGNED_PA) {
			return false;
		}
	}
	return v116_read_phys32(0x803ba5848ULL, &opcode) && opcode == 0xd5181040U &&
		v116_read_phys32(0x803ba5878ULL, &opcode) && opcode == 0x37100161U &&
		v116_read_phys32(0x803ba5954ULL, &opcode) && opcode == 0x37100152U &&
		v116_read_phys32(0x803ba597cULL, &opcode) && opcode == 0xd69f03e0U;
}

struct v116_cpu_state {
	struct v116_pages p;
	bool slice_active;
	u32 saved_target_bits[32];
	u64 slice_start_ticks, last_slice_end_ticks;
	u64 calls, ok, fail, slices_begun, slices_ended;
};
static struct v116_cpu_state *v116_cpus;
static u8 *v116_va_5a0000;
static u64 *v116_va_l3_5a6000;
static u8 *v116_va_lo, *v116_va_fl, *v116_va_hi;
static u64 *v116_scan_init;
static u64 *v116_va_l1_5a6000, *v116_va_l2_5a6000;
static unsigned int v116_l1_idx_5a6000, v116_l2_idx_5a6000;
static u64 v116_l1_init, v116_l2_init;
static unsigned int v116_l3_idx_5a6000;
static u64 v116_blk_init[16], v116_pte6_init;
static void __iomem *v116_wd;
static void __iomem *v116_aic;
static unsigned int v116_nr_irq;
static unsigned int v116_nr_words;
static unsigned int v116_sw_irq = UINT_MAX;
static DEFINE_RAW_SPINLOCK(v116_lock);
static unsigned int v116_aic_mask_refcount;

static inline unsigned long v116_lock_daif(void)
{
	unsigned long daif;

	asm volatile("mrs %0, daif\n\tmsr daifset, #3\n\tisb"
		     : "=r"(daif) :: "memory");
	raw_spin_lock(&v116_lock);
	return daif;
}

static inline void v116_unlock_daif(unsigned long daif)
{
	raw_spin_unlock(&v116_lock);
	asm volatile("msr daif, %0\n\tisb" :: "r"(daif) : "memory");
}

static void v116_inc_stat(u64 *value)
{
	unsigned long daif = v116_lock_daif();

	++*value;
	v116_unlock_daif(daif);
}
static struct {
	u64 calls, ok, fail, kpp_hits, kpp_recovered, kpp_exhausted;
	u64 other_fail, first_kpp_call, last_kpp_dt_us, last_call_ticks;
	u64 drain_retries, isr_nz, last_phase, last_isr_pre, last_isr_post, last_loop_done;
	u64 uvec, uesr, ufar, uelr, uspsr, ux0, ux1, ux2, ux3, utpidr;
	u64 usctlr, utcr, uttbr0, uttbr1, uvbar, umair;
	u64 umdscr, uhid3, ucntkctl, xflags;
	u64 tocks, tock_mid, tock_after, tock_sm, tock_cm;
	u64 tock_evt;
	u64 slices_begun, slices_ended;
	u64 slice_end_retries, trap_yields, eio_retries;
	u64 traps, fiq_exits, svc_exits, fault_exits, switch_exits;
	u64 cooldown_sleeps, sig_bails;
	u32 last_op_mode, last_fail_mask;
	bool first_recorded, first_logged, wt_latched, wt_logged;
	u32 first_cpu, wt_cpu;
	u64 first_call, first_phase, first_uvec, first_uesr, first_ufar;
	u64 first_uelr, first_uspsr, first_usctlr, first_utcr;
	u64 first_utpidr, first_linux_tpidr, first_ux0, first_ux1, first_ux2, first_ux3;
	u64 first_uttbr0, first_uttbr1, first_uvbar, first_umair;
	u64 first_umdscr, first_uhid3, first_ucntkctl;
	u64 first_isr_pre, first_isr_post, untocked_rescues, wt_last_log_ticks;
	u32 first_mode;
	u64 wt_call, wt_phase, wt_uvec, wt_uesr, wt_ufar, wt_uelr;
	u64 wt_utpidr, wt_ux0, wt_ux1, wt_ux2, wt_ux3;
	u32 wt_mode;
} v116_stats = { .uvec = ~0ULL };

/* Call only after restoring DAIF and dropping v116_lock. */
static void v116_log_first_vec_once(void)
{
	unsigned long flags;
	bool log = false;
	u64 pte5 = 0, pte6, hash, first_pa = 0, last_pa = 0, pa;
	u16 diff_mask = 0;
	u32 d0 = 0, d1 = 0, d2 = 0, d3 = 0;
	unsigned int pte_eq, f5_eq = 0, f6_eq = 0, l1_eq, l2_eq, i;

	if (!smp_load_acquire(&v116_stats.first_recorded))
		return;
	flags = v116_lock_daif();
	if (!v116_stats.first_logged) {
		v116_stats.first_logged = true;
		log = true;
	}
	v116_unlock_daif(flags);
	if (!log)
		return;
	preempt_disable();
	/* Complete the bounded scan before any fault diagnostic is printed. */
	for (i = 0; i < ARRAY_SIZE(v116_blk_init); ++i) {
		hash = v116_fnv_page(v116_va_5a0000 + i * PAGE_SIZE);
		if (hash != v116_blk_init[i])
			diff_mask |= (u16)BIT(i);
		if (i == 5)
			f5_eq = (hash == v116_blk_init[i]);
		if (i == 6)
			f6_eq = (hash == v116_blk_init[i]);
	}
	pte6 = READ_ONCE(v116_va_l3_5a6000[v116_l3_idx_5a6000]);
	if (v116_l3_idx_5a6000 > 0)
		pte5 = READ_ONCE(v116_va_l3_5a6000[v116_l3_idx_5a6000 - 1]);
	pte_eq = (pte6 == v116_pte6_init);
	for (i = 0; i < V116_SCAN_PAGES; ++i) {
		const u8 *base;
		unsigned int page;
		u32 *count;

		if (i < V116_SCAN_LO_PAGES) {
			base = v116_va_lo;
			page = i;
			pa = V116_SCAN_LO_PA + (u64)page * PAGE_SIZE;
			count = i < V116_SCAN_BAND0_PAGES ? &d0 : &d1;
		} else if (i < V116_SCAN_LO_PAGES + V116_SCAN_FL_PAGES) {
			base = v116_va_fl;
			page = i - V116_SCAN_LO_PAGES;
			pa = V116_SCAN_FL_PA + (u64)page * PAGE_SIZE;
			count = &d2;
		} else {
			base = v116_va_hi;
			page = i - V116_SCAN_LO_PAGES - V116_SCAN_FL_PAGES;
			pa = V116_SCAN_HI_PA + (u64)page * PAGE_SIZE;
			count = &d3;
		}
		if (v116_hash_page64(base + (size_t)page * PAGE_SIZE) !=
		    READ_ONCE(v116_scan_init[i])) {
			++*count;
			if (!first_pa)
				first_pa = pa;
			last_pa = pa;
		}
	}
	l1_eq = READ_ONCE(v116_va_l1_5a6000[v116_l1_idx_5a6000]) == v116_l1_init;
	l2_eq = READ_ONCE(v116_va_l2_5a6000[v116_l2_idx_5a6000]) == v116_l2_init;
	pr_emerg("v116-FV: first_cpu=%u c=%llu m=%u uv=%llu esr=%llx far=%llx elr=%llx\n",
		v116_stats.first_cpu, v116_stats.first_call, v116_stats.first_mode,
		v116_stats.first_uvec, v116_stats.first_uesr,
		v116_stats.first_ufar, v116_stats.first_uelr);
	pr_emerg("v116-PG: blk_diff=%04x pte_eq=%u f5_eq=%u f6_eq=%u pte=%llx\n",
		diff_mask, pte_eq, f5_eq, f6_eq, pte6);
	pr_emerg("v116-SCAN: d0=%u d1=%u d2=%u d3=%u p0=%llx p1=%llx\n",
		d0, d1, d2, d3, first_pa, last_pa);
	pr_emerg("v116-ST: spsr=%llx pre=%llx post=%llx l12=%u%u pte5=%llx\n",
		v116_stats.first_uspsr, v116_stats.first_isr_pre,
		v116_stats.first_isr_post, l1_eq, l2_eq, pte5);
	preempt_enable();
}

/* Call only after restoring DAIF and dropping v116_lock. */
static void v116_log_wt_first_once(void)
{
	unsigned long flags;
	bool log = false;

	v116_log_first_vec_once();
	if (!smp_load_acquire(&v116_stats.wt_latched))
		return;
	flags = v116_lock_daif();
	if (!v116_stats.wt_logged) {
		v116_stats.wt_logged = true;
		log = true;
	}
	v116_unlock_daif(flags);
	if (!log)
		return;
	pr_emerg("v116-WT1: first_cpu=%u call=%llu mode=%u uv=%llu uesr=%llx\n",
		v116_stats.wt_cpu, v116_stats.wt_call, v116_stats.wt_mode,
		v116_stats.wt_uvec, v116_stats.wt_uesr);
	pr_emerg("v116-WT2: ufar=%llx uelr=%llx tpidr=%llx\n",
		v116_stats.wt_ufar, v116_stats.wt_uelr,
		v116_stats.wt_utpidr);
	pr_emerg("v116-WT3: sctlr=%llx tcr=%llx ttbr1=%llx\n",
		v116_stats.first_usctlr, v116_stats.first_utcr,
		v116_stats.first_uttbr1);
	pr_emerg("v116-WT4: vbar=%llx mair=%llx mdscr=%llx cntk=%llx\n",
		v116_stats.first_uvbar, v116_stats.first_umair,
		v116_stats.first_umdscr, v116_stats.first_ucntkctl);
}

/* Call only after restoring DAIF and dropping v116_lock. */
static void v116_log_wt_latched(void)
{
	u64 now = __arch_counter_get_cntvct();
	unsigned long flags;
	bool log = false;

	v116_log_wt_first_once();
	flags = v116_lock_daif();
	if (!v116_stats.wt_last_log_ticks ||
	    now - v116_stats.wt_last_log_ticks >= 240000000ULL) {
		v116_stats.wt_last_log_ticks = now;
		log = true;
	}
	v116_unlock_daif(flags);
	if (log)
		pr_err("v116-WT-LATCHED: first_uesr=%llx first_ufar=%llx first_call=%llu comm=%s/%d\n",
			v116_stats.first_uesr, v116_stats.first_ufar,
			v116_stats.first_call, current->comm, task_pid_nr(current));
}

/* Call only after restoring DAIF and dropping v116_lock. */
static void v116_log_fail(const char *where, int rc, bool is_kpp, unsigned int drains)
{
	static atomic64_t log_count = ATOMIC64_INIT(0);
	char msg[256];

	scnprintf(msg, sizeof(msg),
		"v116-fail: %s rc=%d kpp=%u mask=%x ph=%llu isr=%llx pre=%llx post=%llx "
		"uv=%llu uesr=%llx ufar=%llx uelr=%llx fuesr=%llx fufar=%llx tevt=%llx wd=%x dr=%u %s/%d\n",
		where, rc, is_kpp ? 1U : 0U, v116_stats.last_fail_mask,
		v116_stats.last_phase, (u64)read_sysreg(isr_el1),
		v116_stats.last_isr_pre, v116_stats.last_isr_post,
		v116_stats.uvec, v116_stats.uesr, v116_stats.ufar,
		v116_stats.uelr, v116_stats.first_uesr, v116_stats.first_ufar,
		v116_stats.tock_evt, v116_wd ? readl(v116_wd + 0x1c) : 0xffffffffU,
		drains, current->comm, task_pid_nr(current));
	if (atomic64_inc_return(&log_count) <= 8)
		pr_err("%s", msg);
	else
		pr_err_ratelimited("%s", msg);
}

/* Callers hold v116_lock and have local IRQs disabled. */
static void v116_hw_mask_save(u32 saved[32])
{
	unsigned int i;

	for (i = 0; i < v116_nr_words; ++i)
		saved[i] = readl(v116_aic + 0x4100 + i * 4);
	for (i = 0; i < v116_nr_words; ++i)
		writel(0xffffffffU, v116_aic + 0x4100 + i * 4);
	writel(0xffffffffU, v116_aic + 0x2024);
	(void)readl(v116_aic + 0x2000);
	dsb(sy);
	asm volatile("isb" ::: "memory");
}

static void v116_hw_mask_restore(const u32 saved[32])
{
	unsigned int i;

	for (i = 0; i < v116_nr_words; ++i)
		writel(~saved[i], v116_aic + 0x4180 + i * 4);
	writel(BIT(0), v116_aic + 0x2028);
	(void)readl(v116_aic + 0x2000);
	dsb(sy);
	asm volatile("isb" ::: "memory");
}

/*
 * Per-CPU AIC_TARGET_CPU (0x3000 + irq * 4) steering:
 * Never touch global AIC_MASK_SET/CLR (0x4100/0x4180) during SMP FP slices,
 * avoiding the SMP race with AIC auto-mask on AIC_EVENT read and aic_irq_eoi()
 * unmask, and allowing the other CPU to service HW IRQs (ASP, Wi-Fi, USB) live.
 */
static void v116_cpu_target_restore_locked(struct v116_cpu_state *state, u32 me)
{
	unsigned int irq;

	for (irq = 0; irq < v116_nr_irq; ++irq) {
		if (state->saved_target_bits[irq >> 5] & BIT(irq & 31)) {
			u32 cur = readl_relaxed(v116_aic + 0x3000 + irq * 4);

			if (cur == 0)
				writel_relaxed(me, v116_aic + 0x3000 + irq * 4);
		}
	}
	memset(state->saved_target_bits, 0, sizeof(state->saved_target_bits));
	writel(BIT(0), v116_aic + 0x2028);
	(void)readl(v116_aic + 0x2000);
	dsb(sy);
	asm volatile("isb" ::: "memory");
}

static bool v116_aic_acquire_locked(void)
{
	unsigned int cpu = raw_smp_processor_id();
	struct v116_cpu_state *state;
	u32 me;
	unsigned int irq;

	if (cpu >= V116_MAX_CPUS)
		return false;
	state = &v116_cpus[cpu];
	me = BIT(readl(v116_aic + 0x2000));
	memset(state->saved_target_bits, 0, sizeof(state->saved_target_bits));
	for (irq = 0; irq < v116_nr_irq; ++irq) {
		u32 tgt = readl_relaxed(v116_aic + 0x3000 + irq * 4);

		if (tgt & me) {
			state->saved_target_bits[irq >> 5] |= BIT(irq & 31);
			writel_relaxed(tgt & ~me, v116_aic + 0x3000 + irq * 4);
		}
	}
	writel(0xffffffffU, v116_aic + 0x2024);
	(void)readl(v116_aic + 0x2000);
	dsb(sy);
	asm volatile("isb" ::: "memory");
	if (read_sysreg(isr_el1) & BIT(7)) {
		v116_cpu_target_restore_locked(state, me);
		return false;
	}
	v116_aic_mask_refcount++;
	return true;
}

static void v116_aic_release_locked(void)
{
	unsigned int cpu = raw_smp_processor_id();
	u32 me;

	if (WARN_ON_ONCE(!v116_aic_mask_refcount))
		return;
	if (cpu < V116_MAX_CPUS) {
		me = BIT(readl(v116_aic + 0x2000));
		v116_cpu_target_restore_locked(&v116_cpus[cpu], me);
	}
	v116_aic_mask_refcount--;
}

static unsigned int v116_poll_irq(bool asserted, u64 *last)
{
	unsigned int spins;

	for (spins = 0; spins < 4096; ++spins) {
		*last = read_sysreg(isr_el1);
		if (!!(*last & BIT(7)) == asserted)
			break;
	}
	return spins;
}

/* Caller holds v116_lock with local IRQs disabled and AIC HW IRQs masked. */
static int v116_attempt_once_locked(u32 mode, u32 iters, bool *is_kpp)
{
	int rc;
	unsigned int cpu = raw_smp_processor_id();
	struct v116_cpu_state *state;
	struct v116_context *ctx;

	if (cpu >= V116_MAX_CPUS)
		return -EINVAL;
	state = &v116_cpus[cpu];
	ctx = state->p.ctx;

	*is_kpp = false;
	if (!ctx || !v116_wd || !v116_aic)
		return -ENODEV;
	if (mode && tock_method == 1 && v116_sw_irq == UINT_MAX) {
		rc = -ENODEV;
		goto out;
	}
	if (readl(v116_wd + 0x1c) != 0) {
		rc = -EBUSY;
		goto out;
	}
	writel(V116_WD1_BITE_TICKS, v116_wd + 0x14);
	writel(0, v116_wd + 0x10);
	writel(4, v116_wd + 0x1c);
	if (readl(v116_wd + 0x14) != V116_WD1_BITE_TICKS ||
	    readl(v116_wd + 0x1c) != 4) {
		rc = -EIO;
		goto disarm;
	}
	ctx->phase = 0;
	ctx->observed_opcode = 0;
	ctx->isr_pre = 0;
	ctx->isr_post = 0;
	ctx->op_mode = mode;
	ctx->aic_ipi_pa = V116_AIC_IPI_PAGE_PA;
	ctx->aic_hw_pa = V116_AIC_HW_PAGE_PA;
	ctx->tock_method = clamp(tock_method, 1U, 3U);
	ctx->sw_reg_off = 4U * (v116_sw_irq >> 5);
	ctx->sw_bit = BIT(v116_sw_irq & 31);
	ctx->tock_last_evt = 0;
	ctx->spin_ticks = min(spin_ticks, 2400000U);
	ctx->loop_target = mode == 1 ? 1 : clamp(iters, 1U, 30U);
	ctx->tock_count = 0;
	ctx->tock_isr_mid = 0;
	ctx->tock_isr_after = 0;
	ctx->tock_set_miss = 0;
	ctx->tock_clr_miss = 0;
	ctx->loop_done = 0;
	ctx->unexpected_vec = ~0ULL;
	ctx->unexpected_esr = 0;
	ctx->unexpected_far = 0;
	ctx->unexpected_elr = 0;
	ctx->unexpected_spsr = 0;
	ctx->unexpected_x0 = 0;
	ctx->unexpected_x1 = 0;
	ctx->unexpected_x2 = 0;
	ctx->unexpected_x3 = 0;
	ctx->unexpected_tpidr = 0;
	ctx->unexpected_sctlr = 0;
	ctx->unexpected_tcr = 0;
	ctx->unexpected_ttbr0 = 0;
	ctx->unexpected_ttbr1 = 0;
	ctx->unexpected_vbar = 0;
	ctx->unexpected_mair = 0;
	ctx->unexpected_mdscr = 0;
	ctx->unexpected_hid3 = 0;
	ctx->unexpected_cntkctl = 0;
	ctx->extra_flags = (use_xnu_mdscr ? 1ULL : 0) |
		(use_xnu_hid3 ? 2ULL : 0) | (use_xnu_cntkctl ? 4ULL : 0);
	v116_stats.xflags = ctx->extra_flags;
	ctx->xnu_sctlr = use_xnu_sctlr ? xnu_sctlr : 0;
	ctx->active_vbar = use_xnu_vbar ? 0xffffffe000000000ULL : ctx->owned_vbar;
	dsb(sy);
	rc = v116_high_enter(ctx, page_to_phys(state->p.root) |
			(use_ttbr0_asid1 ? (1ULL << 48) : 0ULL), state->p.code_pa,
			    state->p.code_pa + PAGE_SIZE);
	state->calls++;
	v116_stats.last_phase = ctx->phase;
	v116_stats.last_isr_pre = ctx->isr_pre;
	v116_stats.last_isr_post = ctx->isr_post;
	v116_stats.last_loop_done = ctx->loop_done;
	v116_stats.last_op_mode = ctx->op_mode;
	v116_stats.tocks = ctx->tock_count;
	v116_stats.tock_mid = ctx->tock_isr_mid;
	v116_stats.tock_after = ctx->tock_isr_after;
	v116_stats.tock_sm = ctx->tock_set_miss;
	v116_stats.tock_cm = ctx->tock_clr_miss;
	v116_stats.tock_evt = ctx->tock_last_evt;
	if ((ctx->isr_pre | ctx->isr_post) & (1ULL << 7))
		v116_stats.isr_nz++;
	if (ctx->unexpected_vec != ~0ULL) {
		if (!v116_stats.first_recorded) {
			v116_stats.first_cpu = cpu;
			v116_stats.first_call = v116_stats.calls + 1;
			v116_stats.first_phase = ctx->phase;
			v116_stats.first_mode = ctx->op_mode;
			v116_stats.first_uvec = ctx->unexpected_vec;
			v116_stats.first_uesr = ctx->unexpected_esr;
			v116_stats.first_ufar = ctx->unexpected_far;
			v116_stats.first_uelr = ctx->unexpected_elr;
			v116_stats.first_uspsr = ctx->unexpected_spsr;
			v116_stats.first_utpidr = ctx->unexpected_tpidr;
			v116_stats.first_linux_tpidr = ctx->linux_tpidr;
			v116_stats.first_ux0 = ctx->unexpected_x0;
			v116_stats.first_ux1 = ctx->unexpected_x1;
			v116_stats.first_ux2 = ctx->unexpected_x2;
			v116_stats.first_ux3 = ctx->unexpected_x3;
			v116_stats.first_usctlr = ctx->unexpected_sctlr;
			v116_stats.first_utcr = ctx->unexpected_tcr;
			v116_stats.first_uttbr0 = ctx->unexpected_ttbr0;
			v116_stats.first_uttbr1 = ctx->unexpected_ttbr1;
			v116_stats.first_uvbar = ctx->unexpected_vbar;
			v116_stats.first_umair = ctx->unexpected_mair;
			v116_stats.first_umdscr = ctx->unexpected_mdscr;
			v116_stats.first_uhid3 = ctx->unexpected_hid3;
			v116_stats.first_ucntkctl = ctx->unexpected_cntkctl;
			v116_stats.first_isr_pre = ctx->isr_pre;
			v116_stats.first_isr_post = ctx->isr_post;
			smp_store_release(&v116_stats.first_recorded, true);
		}
		if ((ctx->unexpected_esr & 0xffffff00ULL) == 0xbf575400ULL &&
		    !v116_stats.wt_latched) {
			v116_stats.wt_call = v116_stats.calls + 1;
			v116_stats.wt_cpu = cpu;
			v116_stats.wt_mode = ctx->op_mode;
			v116_stats.wt_phase = ctx->phase;
			v116_stats.wt_uvec = ctx->unexpected_vec;
			v116_stats.wt_uesr = ctx->unexpected_esr;
			v116_stats.wt_ufar = ctx->unexpected_far;
			v116_stats.wt_uelr = ctx->unexpected_elr;
			v116_stats.wt_utpidr = ctx->unexpected_tpidr;
			v116_stats.wt_ux0 = ctx->unexpected_x0;
			v116_stats.wt_ux1 = ctx->unexpected_x1;
			v116_stats.wt_ux2 = ctx->unexpected_x2;
			v116_stats.wt_ux3 = ctx->unexpected_x3;
			smp_store_release(&v116_stats.wt_latched, true);
		}
		v116_stats.uvec = ctx->unexpected_vec;
		v116_stats.uesr = ctx->unexpected_esr;
		v116_stats.ufar = ctx->unexpected_far;
		v116_stats.uelr = ctx->unexpected_elr;
		v116_stats.uspsr = ctx->unexpected_spsr;
		v116_stats.ux0 = ctx->unexpected_x0;
		v116_stats.ux1 = ctx->unexpected_x1;
		v116_stats.ux2 = ctx->unexpected_x2;
		v116_stats.ux3 = ctx->unexpected_x3;
		v116_stats.utpidr = ctx->unexpected_tpidr;
		v116_stats.usctlr = ctx->unexpected_sctlr;
		v116_stats.utcr = ctx->unexpected_tcr;
		v116_stats.uttbr0 = ctx->unexpected_ttbr0;
		v116_stats.uttbr1 = ctx->unexpected_ttbr1;
		v116_stats.uvbar = ctx->unexpected_vbar;
		v116_stats.umair = ctx->unexpected_mair;
		v116_stats.umdscr = ctx->unexpected_mdscr;
		v116_stats.uhid3 = ctx->unexpected_hid3;
		v116_stats.ucntkctl = ctx->unexpected_cntkctl;
	}
	v116_stats.last_fail_mask = (!!rc) |
		((ctx->phase != 6) << 1) |
		((ctx->loop_done != ctx->loop_target) << 2) |
		((ctx->op_mode != 0 && ctx->tock_count != ctx->loop_target) << 3) |
		((ctx->observed_opcode != V116_OPCODE) << 4) |
		(((ctx->identity_ttbr0 & V116_ADDR_MASK) != page_to_phys(state->p.root)) << 5) |
		((ctx->tock_set_miss || ctx->tock_clr_miss) << 6);
	if (v116_stats.last_fail_mask)
		rc = -EIO;
	else
		rc = 0;
	if (rc)
		state->fail++;
	else
		state->ok++;
	*is_kpp = rc && ctx->unexpected_vec == 4 &&
		ctx->unexpected_esr == 0x02000000ULL &&
		ctx->unexpected_elr == 0xffffffe000000180ULL;
disarm:
	writel(0, v116_wd + 0x1c);
	(void)readl(v116_wd + 0x1c);
out:
	return rc;
}

static int v116_attempt_once(bool *is_kpp)
{
	unsigned long flags;
	unsigned drain;
	bool masked = false;
	unsigned int cpu;
	int rc;

	*is_kpp = false;
	flags = v116_lock_daif();
	cpu = smp_processor_id();
	if (cpu >= V116_MAX_CPUS || v116_cpus[cpu].slice_active) {
		rc = -EBUSY;
		goto unlock;
	}
	for (drain = 0; drain < 32; ++drain) {
		if (v116_aic_acquire_locked()) {
			masked = true;
			break;
		}
		v116_unlock_daif(flags);
		cpu_relax();
		flags = v116_lock_daif();
		v116_stats.drain_retries++;
		cpu = smp_processor_id();
		if (cpu >= V116_MAX_CPUS || v116_cpus[cpu].slice_active) {
			rc = -EBUSY;
			goto unlock;
		}
	}
	if (!masked) {
		rc = -EBUSY;
		goto unlock;
	}
	rc = v116_attempt_once_locked(min(op_mode, 2U), window_iters, is_kpp);
	v116_aic_release_locked();
unlock:
	v116_unlock_daif(flags);
	return rc;
}

static int v116_do_rearm(void)
{
	unsigned long flags;
	u64 now_ticks = read_sysreg(cntvct_el0), dt_us;
	unsigned int attempt, retries;
	int rc;
	bool is_kpp;

	flags = v116_lock_daif();
	v116_stats.calls++;
	dt_us = v116_stats.last_call_ticks ?
		(now_ticks - v116_stats.last_call_ticks) / 24ULL : 0;
	retries = min(max_kpp_retries, 8U);
	v116_unlock_daif(flags);
	for (attempt = 0; attempt <= retries; ++attempt) {
		rc = v116_attempt_once(&is_kpp);
		flags = v116_lock_daif();
		if (rc == -EBUSY && v116_cpus[smp_processor_id()].slice_active) {
			v116_unlock_daif(flags);
			return -EBUSY;
		}
		if (!rc) {
			if (attempt)
				v116_stats.kpp_recovered++;
			v116_stats.ok++;
			v116_stats.last_call_ticks = now_ticks;
			v116_unlock_daif(flags);
			return 0;
		}
		if (is_kpp) {
			v116_stats.kpp_hits++;
			if (!v116_stats.first_kpp_call)
				v116_stats.first_kpp_call = v116_stats.calls;
			v116_stats.last_kpp_dt_us = dt_us;
			v116_unlock_daif(flags);
			cpu_relax();
			continue;
		}
		v116_stats.other_fail++;
		v116_stats.fail++;
		v116_unlock_daif(flags);
		return -EIO;
	}
	flags = v116_lock_daif();
	v116_stats.kpp_exhausted++;
	v116_stats.fail++;
	v116_unlock_daif(flags);
	return -EIO;
}

static int v116_rearm_set(const char *val, const struct kernel_param *kp)
{
	(void)kp;
	if (val[0] != '1' || (val[1] != '\0' && val[1] != '\n'))
		return -EINVAL;
	return v116_do_rearm();
}

/* Caller holds v116_lock with DAIF and AIC masked after a successful TICK. */
static int v116_force_tock_locked(void)
{
	bool is_kpp;
	unsigned int attempt;
	int rc = -EIO;

	v116_stats.untocked_rescues++;
	for (attempt = 0; attempt < 4; ++attempt) {
		rc = v116_attempt_once_locked(1, 1, &is_kpp);
		v116_stats.calls++;
		if (!rc) {
			v116_stats.ok++;
			break;
		}
		if (is_kpp)
			v116_stats.kpp_hits++;
		v116_stats.slice_end_retries++;
		writel(V116_AIC_IPI_SELF, v116_aic + 0x200c);
		writel(V116_AIC_IPI_SELF, v116_aic + 0x2024);
		(void)readl(v116_aic + 0x2000);
		cpu_relax();
	}
	return rc;
}

static int v116_slice_begin_set(const char *val, const struct kernel_param *kp)
{
	unsigned long flags;
	unsigned drain;
	bool masked = false;
	bool is_kpp;
	unsigned int cpu;
	struct v116_cpu_state *state;
	int rc;

	(void)kp;
	if (val[0] != '1' || (val[1] != '\0' && val[1] != '\n'))
		return -EINVAL;
	flags = v116_lock_daif();
	cpu = smp_processor_id();
	if (cpu >= V116_MAX_CPUS) { rc = -EINVAL; goto unlock; }
	state = &v116_cpus[cpu];
	if (state->slice_active) {
		rc = -EBUSY;
		goto unlock;
	}
	if (!state->p.ctx || !v116_aic || !v116_wd) {
		rc = -ENODEV;
		goto unlock;
	}
	for (drain = 0; drain < 32; ++drain) {
		if (v116_aic_acquire_locked()) {
			masked = true;
			break;
		}
		v116_unlock_daif(flags);
		cpu_relax();
		flags = v116_lock_daif();
		v116_stats.drain_retries++;
		cpu = smp_processor_id();
		if (cpu >= V116_MAX_CPUS || v116_cpus[cpu].slice_active) {
			rc = -EBUSY;
			goto unlock;
		}
		state = &v116_cpus[cpu];
	}
	if (!masked) {
		rc = -EBUSY;
		goto unlock;
	}
	rc = v116_attempt_once_locked(0, 1, &is_kpp);
	if (!rc && ((state->p.ctx->isr_pre | state->p.ctx->isr_post) & BIT(7))) {
		int tock_rc = v116_force_tock_locked();
		rc = tock_rc ? tock_rc : -EAGAIN;
	}
	v116_stats.calls++;
	if (!rc) {
		state->slice_active = true;
		state->slice_start_ticks = __arch_counter_get_cntvct();
		state->slices_begun++;
		v116_stats.ok++;
		v116_stats.slices_begun++;
	} else {
		v116_stats.fail++;
		v116_stats.other_fail++;
	}
unlock:
	v116_unlock_daif(flags);
	v116_log_wt_first_once();
	return rc;
}

/* Caller holds v116_lock with DAIF.I and DAIF.F masked. */
static int v116_slice_end_locked(unsigned int reason)
{
	bool is_kpp;
	int rc;
	unsigned int attempt;
	unsigned int cpu = smp_processor_id();
	struct v116_cpu_state *state;

	if (cpu >= V116_MAX_CPUS) return -EINVAL;
	state = &v116_cpus[cpu];
	if (!state->slice_active)
		return -EINVAL;
	for (attempt = 0; attempt < 4; ++attempt) {
		rc = v116_attempt_once_locked(1, 1, &is_kpp);
		v116_stats.calls++;
		if (!rc)
			break;
		if (is_kpp)
			v116_stats.kpp_hits++;
		v116_stats.slice_end_retries++;
		writel(V116_AIC_IPI_SELF, v116_aic + 0x200c);
		writel(V116_AIC_IPI_SELF, v116_aic + 0x2024);
		(void)readl(v116_aic + 0x2000);
		cpu_relax();
	}
	v116_aic_release_locked();
	WRITE_ONCE(state->last_slice_end_ticks, __arch_counter_get_cntvct());
	WRITE_ONCE(state->slice_active, false);
	if (!rc) {
		v116_stats.ok++;
		v116_stats.slices_ended++;
		state->slices_ended++;
		if (attempt > 0)
			v116_stats.kpp_recovered++;
	} else {
		v116_stats.fail++;
		v116_stats.other_fail++;
	}
	switch (reason) {
	case 1: v116_stats.svc_exits++; break;
	case 2: v116_stats.switch_exits++; break;
	case 3: v116_stats.fault_exits++; break;
	case 5: v116_stats.fiq_exits++; break;
	default: break;
	}
	return rc;
}

static int v116_slice_end_internal(void)
{
	unsigned long daif = v116_lock_daif();
	int rc = v116_slice_end_locked(0);

	v116_unlock_daif(daif);
	return rc;
}

static void v116_slice_exit_cb(unsigned int reason)
{
	unsigned long daif;
	int rc = 0;
	unsigned int cpu;

	cpu = raw_smp_processor_id();
	if (cpu >= V116_MAX_CPUS || !READ_ONCE(v116_cpus[cpu].slice_active))
		return;
	daif = v116_lock_daif();
	cpu = smp_processor_id();
	if (cpu < V116_MAX_CPUS && v116_cpus[cpu].slice_active)
		rc = v116_slice_end_locked(reason);
	v116_unlock_daif(daif);
	if (!in_hardirq())
		v116_log_wt_first_once();
	if (rc && !in_hardirq())
		v116_log_fail("slice_end", rc, false, 0);
	else if (rc)
		pr_err_ratelimited("v116-fail: slice_end rc=%d (hardirq)\n", rc);
}

static void v116_fiq_slice_cb(void)
{
	u64 now, budget;
	unsigned long daif;
	int rc = 0;
	unsigned int cpu;

	cpu = raw_smp_processor_id();
	if (cpu >= V116_MAX_CPUS || !READ_ONCE(v116_cpus[cpu].slice_active))
		return;
	now = __arch_counter_get_cntvct();
	budget = (u64)READ_ONCE(slice_budget_us) * 24ULL;
	if (budget && !need_resched() &&
	    now - READ_ONCE(v116_cpus[cpu].slice_start_ticks) < budget)
		return;
	daif = v116_lock_daif();
	cpu = smp_processor_id();
	if (cpu < V116_MAX_CPUS && v116_cpus[cpu].slice_active)
		rc = v116_slice_end_locked(5);
	v116_unlock_daif(daif);
	if (rc)
		pr_err_ratelimited("v116-fail: slice_end rc=%d (fiq)\n", rc);
}

static int v116_fp_trap_cb(struct pt_regs *regs)
{
	u64 last_end, cooldown_ticks, elapsed;
	unsigned int drain, retry;
	unsigned long daif;
	bool is_kpp;
	int rc;
	unsigned int cpu;
	struct v116_cpu_state *state;

	if (!user_mode(regs) || raw_smp_processor_id() >= V116_MAX_CPUS)
		return -EINVAL;
	v116_inc_stat(&v116_stats.traps);
	if (smp_load_acquire(&v116_stats.wt_latched)) {
		v116_log_wt_latched();
		return -EIO;
	}
	last_end = READ_ONCE(v116_cpus[raw_smp_processor_id()].last_slice_end_ticks);
	cooldown_ticks = (u64)READ_ONCE(slice_cooldown_us) * 24ULL;
	if (cooldown_ticks && last_end) {
		elapsed = __arch_counter_get_cntvct() - last_end;
		if (elapsed < cooldown_ticks) {
			u64 rem_us = DIV_ROUND_UP_ULL(cooldown_ticks - elapsed, 24);

			rem_us = clamp_val(rem_us, 1, 5000);
			v116_inc_stat(&v116_stats.cooldown_sleeps);
			usleep_range((unsigned long)rem_us, (unsigned long)rem_us + 200);
		}
	}
	cond_resched();
	if (signal_pending(current)) {
		v116_inc_stat(&v116_stats.sig_bails);
		return 0;
	}
	for (retry = 0; retry < 4; ++retry) {
		rc = -EAGAIN;
		is_kpp = false;
		for (drain = 0; drain < 64; ++drain) {
			daif = v116_lock_daif();
			cpu = smp_processor_id();
			if (cpu >= V116_MAX_CPUS) {
				v116_unlock_daif(daif);
				return -EINVAL;
			}
			state = &v116_cpus[cpu];
			if (state->slice_active)
				(void)v116_slice_end_locked(0);
			if (!v116_aic_acquire_locked()) {
				v116_stats.drain_retries++;
				v116_unlock_daif(daif);
				cond_resched();
				continue;
			}
			rc = v116_attempt_once_locked(0, 1, &is_kpp);
			if (!rc && ((state->p.ctx->isr_pre | state->p.ctx->isr_post) & BIT(7))) {
				int tock_rc = v116_force_tock_locked();
				rc = tock_rc ? tock_rc : -EAGAIN;
			}
			v116_stats.calls++;
			if (!rc) {
				WRITE_ONCE(state->slice_start_ticks, __arch_counter_get_cntvct());
				WRITE_ONCE(state->slice_active, true);
				v116_stats.ok++;
				v116_stats.slices_begun++;
				state->slices_begun++;
				v116_unlock_daif(daif);
				return 0;
			}
			v116_aic_release_locked();
			if (is_kpp)
				v116_stats.kpp_hits++;
			else if (rc != -EAGAIN) {
				v116_stats.fail++;
				v116_stats.other_fail++;
			}
			v116_unlock_daif(daif);
			v116_log_first_vec_once();
			if (smp_load_acquire(&v116_stats.wt_latched)) {
				v116_log_wt_first_once();
				return -EIO;
			}
			if (is_kpp || rc == -EAGAIN) {
				v116_log_fail("fp_trap_retry", rc, is_kpp, drain);
				usleep_range(500, 1000);
				cond_resched();
				break;
			}
			v116_inc_stat(&v116_stats.eio_retries);
			v116_log_fail("fp_trap_eio_retry", rc, is_kpp, drain);
			if (retry < 3) {
				usleep_range(500, 1000);
				cond_resched();
				break;
			}
			v116_log_fail("fp_trap_eio_final", rc, is_kpp, drain);
			return -EIO;
		}
		if (drain == 64) {
			v116_log_fail("fp_trap_retry", -EAGAIN, false, drain);
			usleep_range(500, 1000);
			cond_resched();
		}
	}
	v116_inc_stat(&v116_stats.trap_yields);
	v116_log_fail("fp_trap_yield", rc, is_kpp, drain);
	usleep_range(1000, 2000);
	cond_resched();
	return 0;
}

static int v116_slice_end_set(const char *val, const struct kernel_param *kp)
{
	(void)kp;
	if (val[0] != '1' || (val[1] != '\0' && val[1] != '\n'))
		return -EINVAL;
	return v116_slice_end_internal();
}

static int v116_stats_get(char *buf, const struct kernel_param *kp)
{
	(void)kp;
	return scnprintf(buf, PAGE_SIZE,
		"calls=%llu ok=%llu fail=%llu fail_mask=%x kpp_hits=%llu kpp_rec=%llu kpp_exh=%llu other_fail=%llu first_kpp=%llu kpp_dt_us=%llu drain=%llu isr_nz=%llu phase=%llu uvec=%llu uesr=%llx ufar=%llx uelr=%llx uspsr=%llx ux0=%llx ux1=%llx ux2=%llx ux3=%llx utpidr=%llx usctlr=%llx utcr=%llx uttbr0=%llx uttbr1=%llx uvbar=%llx umair=%llx umdscr=%llx uhid3=%llx ucntkctl=%llx xflags=%llx sctlr=%u vbar=%u asid1=%u loop_done=%llu isr_pre=%llx isr_post=%llx op_mode=%u tocks=%llu tock_mid=%llx tock_after=%llx tock_sm=%llu tock_cm=%llu tock_method=%u tock_evt=%llx slice_active=%u slices_begun=%llu slices_ended=%llu transparent=%u traps=%llu fiq_exits=%llu svc_exits=%llu fault_exits=%llu switch_exits=%llu cooldown_sleeps=%llu sig_bails=%llu slice_budget_us=%u slice_cooldown_us=%u end_ret=%llu trap_yields=%llu eio_ret=%llu wt_latched=%u first_call=%llu first_mode=%u first_uvec=%llu first_uesr=%llx first_ufar=%llx first_uelr=%llx untock_resc=%llu ltpidr=%llx first_tpidr=%llx wt_call=%llu wt_uvec=%llu wt_uesr=%llx wt_ufar=%llx wt_uelr=%llx c0_calls=%llu c0_ok=%llu c0_fail=%llu c1_calls=%llu c1_ok=%llu c1_fail=%llu aic_ref=%u\n",
		v116_stats.calls, v116_stats.ok, v116_stats.fail, v116_stats.last_fail_mask,
		v116_stats.kpp_hits, v116_stats.kpp_recovered,
		v116_stats.kpp_exhausted, v116_stats.other_fail,
		v116_stats.first_kpp_call, v116_stats.last_kpp_dt_us,
		v116_stats.drain_retries, v116_stats.isr_nz,
		v116_stats.last_phase, v116_stats.uvec, v116_stats.uesr,
		v116_stats.ufar, v116_stats.uelr, v116_stats.uspsr,
		v116_stats.ux0, v116_stats.ux1, v116_stats.ux2, v116_stats.ux3, v116_stats.utpidr,
		v116_stats.usctlr, v116_stats.utcr, v116_stats.uttbr0,
		v116_stats.uttbr1, v116_stats.uvbar, v116_stats.umair,
		v116_stats.umdscr, v116_stats.uhid3, v116_stats.ucntkctl, v116_stats.xflags,
		use_xnu_sctlr ? 1U : 0U, use_xnu_vbar ? 1U : 0U,
		use_ttbr0_asid1 ? 1U : 0U, v116_stats.last_loop_done,
		v116_stats.last_isr_pre, v116_stats.last_isr_post,
		v116_stats.last_op_mode, v116_stats.tocks, v116_stats.tock_mid,
		v116_stats.tock_after, v116_stats.tock_sm, v116_stats.tock_cm,
		clamp(tock_method, 1U, 3U), v116_stats.tock_evt,
		(v116_cpus[0].slice_active || v116_cpus[1].slice_active) ? 1U : 0U, v116_stats.slices_begun,
		v116_stats.slices_ended, transparent ? 1U : 0U,
		v116_stats.traps, v116_stats.fiq_exits,
		v116_stats.svc_exits, v116_stats.fault_exits,
		v116_stats.switch_exits, v116_stats.cooldown_sleeps,
		v116_stats.sig_bails, slice_budget_us, slice_cooldown_us,
		v116_stats.slice_end_retries, v116_stats.trap_yields,
		v116_stats.eio_retries, v116_stats.wt_latched ? 1U : 0U,
		v116_stats.first_call, v116_stats.first_mode,
		v116_stats.first_uvec, v116_stats.first_uesr,
		v116_stats.first_ufar, v116_stats.first_uelr,
		v116_stats.untocked_rescues,
		v116_stats.first_linux_tpidr, v116_stats.first_utpidr,
		v116_stats.wt_call, v116_stats.wt_uvec, v116_stats.wt_uesr,
		v116_stats.wt_ufar, v116_stats.wt_uelr,
		v116_cpus[0].calls, v116_cpus[0].ok, v116_cpus[0].fail,
		v116_cpus[1].calls, v116_cpus[1].ok, v116_cpus[1].fail,
		v116_aic_mask_refcount);
}

static void v116_end_slice_on_this_cpu(void *unused)
{
	unsigned long daif;
	unsigned int cpu;

	(void)unused;
	daif = v116_lock_daif();
	cpu = smp_processor_id();
	if (cpu < V116_MAX_CPUS && v116_cpus[cpu].slice_active)
		(void)v116_slice_end_locked(0);
	v116_unlock_daif(daif);
}

static void v116_unregister_hooks(void)
{

	WRITE_ONCE(j72_fp_trap_hook, NULL);
	WRITE_ONCE(j72_fiq_slice_hook, NULL);
	WRITE_ONCE(j72_slice_exit_hook, NULL);
	WRITE_ONCE(transparent, false);
	synchronize_rcu();
	synchronize_srcu(&j72_fp_hook_srcu);
	on_each_cpu(v116_end_slice_on_this_cpu, NULL, 1);
}

static int v116_transparent_set(const char *val, const struct kernel_param *kp)
{
	(void)kp;
	if (val[0] == '0' && (val[1] == '\0' || val[1] == '\n')) {
		v116_unregister_hooks();
		return 0;
	}
	if (val[0] != '1' || (val[1] != '\0' && val[1] != '\n'))
		return -EINVAL;
	if (!v116_cpus[0].p.ctx || !v116_cpus[1].p.ctx || !v116_aic || !v116_wd ||
	    clamp(tock_method, 1U, 3U) != 3)
		return -EINVAL;
	WRITE_ONCE(j72_slice_exit_hook, v116_slice_exit_cb);
	WRITE_ONCE(j72_fiq_slice_hook, v116_fiq_slice_cb);
	smp_wmb();
	WRITE_ONCE(j72_fp_trap_hook, v116_fp_trap_cb);
	WRITE_ONCE(transparent, true);
	return 0;
}

static int v116_transparent_get(char *buf, const struct kernel_param *kp)
{
	(void)kp;
	return scnprintf(buf, PAGE_SIZE, "%u\n", READ_ONCE(transparent) ? 1U : 0U);
}

static int v116_aic_probe_get(char *buf, const struct kernel_param *kp)
{
	unsigned long flags;
	u32 saved[32] = { 0 }, info, whoami, nr_irq, sw_irq = UINT_MAX;
	u32 sw_ss = 4096, sw_cs = 4096, ipi_ss = 4096, ipi_cs = 4096;
	u32 ipi_cs2 = 4096, sw_evt = 0, ipi_evt = 0, best_method = 0;
	u32 bit = 0, off = 0, target;
	u64 isr_clean, sw_mid = 0, sw_post = 0, sw_post2 = 0;
	u64 ipi_mid = 0, ipi_post = 0, ipi_post2 = 0;
	bool ipi_start_clean;
	int irq;

	(void)kp;
	if (!v116_aic || !v116_nr_words)
		return -ENODEV;
	flags = v116_lock_daif();
	if (v116_aic_mask_refcount) {
		v116_unlock_daif(flags);
		return -EBUSY;
	}
	info = readl(v116_aic + 0x0004);
	nr_irq = info & 0xffff;
	whoami = readl(v116_aic + 0x2000);
	v116_hw_mask_save(saved);
	isr_clean = read_sysreg(isr_el1);
	for (irq = (int)nr_irq - 1; irq >= 0; --irq) {
		bit = BIT(irq & 31);
		off = 4 * (irq >> 5);
		if ((saved[irq >> 5] & bit) &&
		    !(readl(v116_aic + 0x4200 + off) & bit)) {
			target = readl(v116_aic + 0x3000 + irq * 4);
			if (target != 1) {
				writel(1, v116_aic + 0x3000 + irq * 4);
				target = readl(v116_aic + 0x3000 + irq * 4);
			}
			if (target == 1) {
				sw_irq = irq;
				break;
			}
		}
	}
	v116_sw_irq = sw_irq;
	if (sw_irq != UINT_MAX) {
		/* SW_SET is a level source; open only its one mask bit. */
		writel(bit, v116_aic + 0x4000 + off);
		writel(bit, v116_aic + 0x4180 + off);
		(void)readl(v116_aic + 0x2000);
		dsb(sy);
		asm volatile("isb" ::: "memory");
		sw_ss = v116_poll_irq(true, &sw_mid);
		writel(bit, v116_aic + 0x4080 + off);
		writel(bit, v116_aic + 0x4100 + off);
		(void)readl(v116_aic + 0x2000);
		dsb(sy);
		asm volatile("isb" ::: "memory");
		sw_cs = v116_poll_irq(false, &sw_post);
		sw_post2 = sw_post;
		if (sw_post & BIT(7)) {
			sw_evt = readl(v116_aic + 0x2004);
			writel(bit, v116_aic + 0x4080 + off);
			writel(bit, v116_aic + 0x4100 + off);
			(void)readl(v116_aic + 0x2000);
			dsb(sy);
			asm volatile("isb" ::: "memory");
			(void)v116_poll_irq(false, &sw_post2);
		}
	}
	ipi_start_clean = !(read_sysreg(isr_el1) & BIT(7));
	/* Method 2: IPI without consuming AIC_EVENT. */
	writel(V116_AIC_IPI_SELF, v116_aic + 0x2028);
	writel(V116_AIC_IPI_SELF, v116_aic + 0x2008);
	(void)readl(v116_aic + 0x2000);
	dsb(sy);
	asm volatile("isb" ::: "memory");
	ipi_ss = v116_poll_irq(true, &ipi_mid);
	writel(V116_AIC_IPI_SELF, v116_aic + 0x200c);
	writel(V116_AIC_IPI_SELF, v116_aic + 0x2024);
	(void)readl(v116_aic + 0x2000);
	dsb(sy);
	asm volatile("isb" ::: "memory");
	ipi_cs = v116_poll_irq(false, &ipi_post);
	/* Method 3: drain the pending event, or send a fresh IPI if clear. */
	if (!(ipi_post & BIT(7))) {
		writel(V116_AIC_IPI_SELF, v116_aic + 0x2028);
		writel(V116_AIC_IPI_SELF, v116_aic + 0x2008);
		(void)readl(v116_aic + 0x2000);
		dsb(sy);
		asm volatile("isb" ::: "memory");
		(void)v116_poll_irq(true, &ipi_mid);
	}
	ipi_evt = readl(v116_aic + 0x2004);
	writel(V116_AIC_IPI_SELF, v116_aic + 0x200c);
	writel(V116_AIC_IPI_SELF, v116_aic + 0x2024);
	(void)readl(v116_aic + 0x2000);
	dsb(sy);
	asm volatile("isb" ::: "memory");
	ipi_cs2 = v116_poll_irq(false, &ipi_post2);
	if (!(isr_clean & BIT(7)) && sw_irq != UINT_MAX &&
	    (sw_mid & BIT(7)) && !(sw_post & BIT(7)))
		best_method = 1;
	else if (!(isr_clean & BIT(7)) && ipi_start_clean &&
		 (ipi_mid & BIT(7)) && !(ipi_post & BIT(7)))
		best_method = 2;
	else if (!(isr_clean & BIT(7)) && ipi_start_clean &&
		 (ipi_mid & BIT(7)) && !(ipi_post2 & BIT(7)))
		best_method = 3;
	if (read_sysreg(isr_el1) & BIT(7))
		best_method = 0;
	v116_hw_mask_restore(saved);
	v116_unlock_daif(flags);
	return scnprintf(buf, PAGE_SIZE,
		"aic_info=%x whoami=%u nr_irq=%u isr_clean=%llx sw_irq=%u sw_mid=%llx sw_post=%llx sw_ss=%u sw_cs=%u sw_evt=%x sw_post2=%llx ipi_mid=%llx ipi_post=%llx ipi_ss=%u ipi_cs=%u ipi_evt=%x ipi_post2=%llx ipi_cs2=%u best_method=%u m0=%x m1=%x m2=%x m3=%x m4=%x m5=%x\n",
		info, whoami, nr_irq, isr_clean, sw_irq, sw_mid, sw_post,
		sw_ss, sw_cs, sw_evt, sw_post2, ipi_mid, ipi_post,
		ipi_ss, ipi_cs, ipi_evt, ipi_post2, ipi_cs2, best_method,
		saved[0], saved[1], saved[2], saved[3], saved[4], saved[5]);
}

#define V116_READ_REG(value, reg) asm volatile("mrs %0, " #reg : "=r"(value))
static int v116_sysregs_get(char *buf, const struct kernel_param *kp)
{
	u64 sctlr, actlr, tcr, ttbr0, ttbr1, mair, amair, vbar;
	u64 mdscr, cntkctl, oslsr, contextidr, hid0, hid1, hid3, hid4, hid5, hid8;
	unsigned int cpu = raw_smp_processor_id();
	struct v116_pages *p = &v116_cpus[cpu < V116_MAX_CPUS ? cpu : 0].p;
	u64 root_pa = p->root ? page_to_phys(p->root) : 0;
	u64 code_pa = p->code_pa;
	u64 fake_page_pa = code_pa ? code_pa + 3 * PAGE_SIZE : 0;
	(void)kp;
	V116_READ_REG(sctlr, sctlr_el1);
	V116_READ_REG(actlr, actlr_el1);
	V116_READ_REG(tcr, tcr_el1);
	V116_READ_REG(ttbr0, ttbr0_el1);
	V116_READ_REG(ttbr1, ttbr1_el1);
	V116_READ_REG(mair, mair_el1);
	V116_READ_REG(amair, amair_el1);
	V116_READ_REG(vbar, vbar_el1);
	V116_READ_REG(mdscr, mdscr_el1);
	V116_READ_REG(cntkctl, cntkctl_el1);
	V116_READ_REG(oslsr, oslsr_el1);
	V116_READ_REG(contextidr, contextidr_el1);
	V116_READ_REG(hid0, s3_0_c15_c0_0);
	V116_READ_REG(hid1, s3_0_c15_c1_0);
	V116_READ_REG(hid3, s3_0_c15_c3_0);
	V116_READ_REG(hid4, s3_0_c15_c4_0);
	V116_READ_REG(hid5, s3_0_c15_c5_0);
	V116_READ_REG(hid8, s3_0_c15_c8_0);
	return scnprintf(buf, PAGE_SIZE,
		"sctlr=%016llx actlr=%016llx tcr=%016llx ttbr0=%016llx ttbr1=%016llx mair=%016llx amair=%016llx vbar=%016llx mdscr=%016llx cntkctl=%016llx oslsr=%016llx contextidr=%016llx hid0=%016llx hid1=%016llx hid3=%016llx hid4=%016llx hid5=%016llx hid8=%016llx root_pa=%016llx code_pa=%016llx fake_page_pa=%016llx\n",
		sctlr, actlr, tcr, ttbr0, ttbr1, mair, amair, vbar,
		mdscr, cntkctl, oslsr, contextidr, hid0, hid1, hid3,
		hid4, hid5, hid8, root_pa, code_pa, fake_page_pa);
}

static const struct kernel_param_ops v116_rearm_ops = { .set = v116_rearm_set };
static const struct kernel_param_ops v116_slice_begin_ops = { .set = v116_slice_begin_set };
static const struct kernel_param_ops v116_slice_end_ops = { .set = v116_slice_end_set };
static const struct kernel_param_ops v116_stats_ops = { .get = v116_stats_get };
static const struct kernel_param_ops v116_aic_probe_ops = { .get = v116_aic_probe_get };
static const struct kernel_param_ops v116_sysregs_ops = { .get = v116_sysregs_get };
static const struct kernel_param_ops v116_transparent_ops = {
	.set = v116_transparent_set, .get = v116_transparent_get,
};
module_param_cb(rearm, &v116_rearm_ops, NULL, 0200);
module_param_cb(slice_begin, &v116_slice_begin_ops, NULL, 0200);
module_param_cb(slice_end, &v116_slice_end_ops, NULL, 0200);
module_param_cb(stats, &v116_stats_ops, NULL, 0400);
module_param_cb(aic_probe, &v116_aic_probe_ops, NULL, 0400);
module_param_cb(sysregs, &v116_sysregs_ops, NULL, 0400);
module_param_cb(transparent, &v116_transparent_ops, NULL, 0600);

static void v116_scan_release(void)
{
	vfree(v116_scan_init);
	v116_scan_init = NULL;
	if (v116_va_hi) {
		memunmap(v116_va_hi);
		v116_va_hi = NULL;
	}
	if (v116_va_fl) {
		memunmap(v116_va_fl);
		v116_va_fl = NULL;
	}
	if (v116_va_lo) {
		memunmap(v116_va_lo);
		v116_va_lo = NULL;
	}
	v116_va_l1_5a6000 = NULL;
	v116_va_l2_5a6000 = NULL;
}

static int v116_scan_setup(u64 va_5a6000, phys_addr_t l3_pa)
{
	phys_addr_t l2_pa;
	unsigned int i;

	BUILD_BUG_ON(PAGE_SIZE != 4096);
	BUILD_BUG_ON(V116_SCAN_PAGES != 20992U);
	v116_va_lo = memremap(V116_SCAN_LO_PA, (size_t)V116_SCAN_LO_PAGES * PAGE_SIZE,
			       MEMREMAP_WB);
	if (!v116_va_lo)
		return -ENOMEM;
	v116_va_fl = memremap(V116_SCAN_FL_PA, (size_t)V116_SCAN_FL_PAGES * PAGE_SIZE,
			       MEMREMAP_WB);
	if (!v116_va_fl)
		return -ENOMEM;
	v116_va_hi = memremap(V116_SCAN_HI_PA, (size_t)V116_SCAN_HI_PAGES * PAGE_SIZE,
			       MEMREMAP_WB);
	if (!v116_va_hi)
		return -ENOMEM;
	v116_scan_init = vzalloc((size_t)V116_SCAN_PAGES * sizeof(*v116_scan_init));
	if (!v116_scan_init)
		return -ENOMEM;
	v116_va_l1_5a6000 = (u64 *)(v116_va_hi + V116_XNU_ROOT - V116_SCAN_HI_PA);
	v116_l1_idx_5a6000 = (va_5a6000 >> 30) & 0xff;
	v116_l2_idx_5a6000 = (va_5a6000 >> 21) & 0x1ff;
	v116_l1_init = READ_ONCE(v116_va_l1_5a6000[v116_l1_idx_5a6000]);
	if ((v116_l1_init & 3) != V116_TABLE)
		return -EINVAL;
	l2_pa = v116_l1_init & V116_ADDR_MASK;
	if (l2_pa < V116_SCAN_HI_PA ||
	    l2_pa > V116_SCAN_HI_PA + (u64)V116_SCAN_HI_PAGES * PAGE_SIZE - PAGE_SIZE)
		return -ERANGE;
	v116_va_l2_5a6000 = (u64 *)(v116_va_hi + l2_pa - V116_SCAN_HI_PA);
	v116_l2_init = READ_ONCE(v116_va_l2_5a6000[v116_l2_idx_5a6000]);
	if ((v116_l2_init & 3) != V116_TABLE ||
	    (v116_l2_init & V116_ADDR_MASK) != l3_pa)
		return -EINVAL;
	for (i = 0; i < V116_SCAN_PAGES; ++i) {
		const u8 *base;
		unsigned int page;

		if (i < V116_SCAN_LO_PAGES) {
			base = v116_va_lo;
			page = i;
		} else if (i < V116_SCAN_LO_PAGES + V116_SCAN_FL_PAGES) {
			base = v116_va_fl;
			page = i - V116_SCAN_LO_PAGES;
		} else {
			base = v116_va_hi;
			page = i - V116_SCAN_LO_PAGES - V116_SCAN_FL_PAGES;
		}
		v116_scan_init[i] = v116_hash_page64(base + (size_t)page * PAGE_SIZE);
	}
	return 0;
}

static int v116_setup_cpu(unsigned int cpu)
{
	struct v116_pages *p = &v116_cpus[cpu].p;
	struct v116_context *ctx;
	phys_addr_t code, data, vector, fake_page;
	u64 flags;
	unsigned int i;
	int rc = -ENOMEM;
	void *payload_va;

	p->root = alloc_page(GFP_KERNEL | __GFP_ZERO);
	p->l2 = alloc_page(GFP_KERNEL | __GFP_ZERO);
	p->l3 = alloc_page(GFP_KERNEL | __GFP_ZERO);
	p->aic_l2 = alloc_page(GFP_KERNEL | __GFP_ZERO);
	p->aic_l3 = alloc_page(GFP_KERNEL | __GFP_ZERO);
	p->payload = alloc_pages(GFP_KERNEL | __GFP_ZERO, 2);
	p->ab_page = alloc_page(GFP_KERNEL | __GFP_ZERO);
	if (!p->root || !p->l2 || !p->l3 || !p->aic_l2 || !p->aic_l3 || !p->payload || !p->ab_page)
		goto out;
	p->root_va = page_address(p->root);
	p->l2_va = page_address(p->l2);
	p->l3_va = page_address(p->l3);
	p->aic_l2_va = page_address(p->aic_l2);
	p->aic_l3_va = page_address(p->aic_l3);
	if (page_to_phys(p->root) < V116_RAM_LO ||
	    page_to_phys(p->root) > V116_RAM_HI - PAGE_SIZE ||
	    page_to_phys(p->l2) < V116_RAM_LO ||
	    page_to_phys(p->l2) > V116_RAM_HI - PAGE_SIZE ||
	    page_to_phys(p->l3) < V116_RAM_LO ||
	    page_to_phys(p->l3) > V116_RAM_HI - PAGE_SIZE ||
	    page_to_phys(p->aic_l2) < V116_RAM_LO ||
	    page_to_phys(p->aic_l2) > V116_RAM_HI - PAGE_SIZE ||
	    page_to_phys(p->aic_l3) < V116_RAM_LO ||
	    page_to_phys(p->aic_l3) > V116_RAM_HI - PAGE_SIZE ||
	    page_to_phys(p->ab_page) < V116_RAM_LO ||
	    page_to_phys(p->ab_page) > V116_RAM_HI - PAGE_SIZE) {
		rc = -ERANGE;
		goto out;
	}
	code = page_to_phys(p->payload);
	data = code + PAGE_SIZE;
	vector = data + PAGE_SIZE;
	fake_page = vector + PAGE_SIZE;
	p->code_pa = code;
	p->fake_page_pa = fake_page;
	if (code < V116_RAM_LO || fake_page + PAGE_SIZE > V116_RAM_HI ||
	    code & (PAGE_SIZE - 1) || v116_index(code, 39, false) != 0 ||
	    v116_index(code, 30, true) == 0 ||
	    v116_index(code, 30, true) == 0xab ||
	    v116_index(V116_AIC_IPI_PAGE_PA, 30, true) == 0xab) {
		rc = -ERANGE;
		goto out;
	}
	p->root_va[0] = page_to_phys(p->root) | V116_TABLE;
	{
		u64 *ab_va = page_address(p->ab_page);
		for (i = 0; i < PAGE_SIZE / sizeof(u64); ++i)
			WRITE_ONCE(ab_va[i], fake_page + 0xc00);
	}
	p->root_va[0xab] = page_to_phys(p->ab_page) | V116_TABLE |
		V116_AF | V116_INNER | V116_PXN | V116_UXN;
	if ((p->root_va[0] & 3) != V116_TABLE ||
	    (p->root_va[0] & V116_ADDR_MASK) != page_to_phys(p->root) ||
	    (p->root_va[0xab] & 3) != V116_TABLE ||
	    (p->root_va[0xab] & V116_ADDR_MASK) != page_to_phys(p->ab_page) ||
	    READ_ONCE(((u64 *)page_address(p->ab_page))[0]) != fake_page + 0xc00 ||
	    READ_ONCE(*(u64 *)(page_address(p->ab_page) + 0x250)) != fake_page + 0xc00 ||
	    READ_ONCE(((u64 *)page_address(p->ab_page))[511]) != fake_page + 0xc00) {
		rc = -EINVAL;
		goto out;
	}
	p->root_va[v116_index(code, 30, true)] = page_to_phys(p->l2) | V116_TABLE;
	p->l2_va[v116_index(code, 21, true)] = page_to_phys(p->l3) | V116_TABLE;
	p->root_va[v116_index(V116_AIC_IPI_PAGE_PA, 30, true)] =
		page_to_phys(p->aic_l2) | V116_TABLE;
	p->aic_l2_va[v116_index(V116_AIC_IPI_PAGE_PA, 21, true)] =
		page_to_phys(p->aic_l3) | V116_TABLE;
	p->aic_l3_va[v116_index(V116_AIC_IPI_PAGE_PA, 12, true)] =
		V116_AIC_IPI_PAGE_PA | V116_TABLE | V116_AF |
		(3ULL << 2) | V116_PXN | V116_UXN;
	p->aic_l3_va[v116_index(V116_AIC_HW_PAGE_PA, 12, true)] =
		V116_AIC_HW_PAGE_PA | V116_TABLE | V116_AF |
		(3ULL << 2) | V116_PXN | V116_UXN;
	for (i = 0; i < 4; ++i) {
		phys_addr_t pa = code + i * PAGE_SIZE;
		flags = V116_TABLE | V116_AF | V116_INNER | V116_UXN;
		flags |= (i == 1 || i == 3) ? V116_PXN : V116_AP_RO;
		p->l3_va[v116_index(pa, 12, true)] = pa | flags;
	}
	if (v116_walk(p, false, V116_AIC_IPI_PAGE_PA) != V116_AIC_IPI_PAGE_PA ||
	    v116_walk(p, true, V116_AIC_IPI_PAGE_PA) != V116_AIC_IPI_PAGE_PA ||
	    v116_walk(p, false, V116_AIC_HW_PAGE_PA) != V116_AIC_HW_PAGE_PA ||
	    v116_walk(p, true, V116_AIC_HW_PAGE_PA) != V116_AIC_HW_PAGE_PA ||
	    v116_walk(p, false, code) != code || v116_walk(p, true, code) != code ||
	    v116_walk(p, false, data) != data || v116_walk(p, true, data) != data ||
	    v116_walk(p, false, vector) != vector || v116_walk(p, true, vector) != vector ||
	    v116_walk(p, false, fake_page) != fake_page || v116_walk(p, true, fake_page) != fake_page) {
		rc = -EINVAL;
		goto out;
	}
	payload_va = page_address(p->payload);
	memcpy(payload_va, v116_low_blob, PAGE_SIZE);
	memcpy(payload_va + 2 * PAGE_SIZE, v116_vector_blob, PAGE_SIZE);
	WRITE_ONCE(*(u64 *)(payload_va + 2 * PAGE_SIZE + V116_VECTOR_ELR_OFFSET), signed_va + 4);
	WRITE_ONCE(*(u64 *)(payload_va + 2 * PAGE_SIZE + V116_VECTOR_RESUME_OFFSET), code + V116_RESUME_OFFSET);
	WRITE_ONCE(*(u64 *)(payload_va + 2 * PAGE_SIZE + V116_VECTOR_ABORT_OFFSET), code + V116_ABORT_OFFSET);
	WRITE_ONCE(*(u64 *)(payload_va + 2 * PAGE_SIZE + V116_VECTOR_CTX_OFFSET), data);
	flush_icache_range((unsigned long)payload_va,
			   (unsigned long)payload_va + PAGE_SIZE);
	flush_icache_range((unsigned long)payload_va + 2 * PAGE_SIZE,
			   (unsigned long)payload_va + 3 * PAGE_SIZE);
	ctx = payload_va + PAGE_SIZE;
	p->ctx = ctx;
	ctx->xnu_mair = xnu_mair;
	ctx->xnu_tcr = xnu_tcr;
	ctx->xnu_ttbr1 = xnu_ttbr1;
	ctx->signed_va = signed_va;
	ctx->expected_opcode = V116_OPCODE;
	ctx->owned_vbar = vector;
	ctx->fake_page_pa = fake_page;
	WRITE_ONCE(*(u64 *)(payload_va + 3 * PAGE_SIZE + 0x100), data + PAGE_SIZE);
	WRITE_ONCE(*(u64 *)(payload_va + 3 * PAGE_SIZE + 0x108), code + V116_RESUME_OFFSET);
	WRITE_ONCE(*(u32 *)(payload_va + 3 * PAGE_SIZE + 0x110), 0x3c5);
	WRITE_ONCE(*(u64 *)(payload_va + 3 * PAGE_SIZE + 0x400 + 0x450), fake_page + 0xc00);
	WRITE_ONCE(*(u64 *)(payload_va + 3 * PAGE_SIZE + 0xc00 + 0xe0), fake_page + 0xd00);
	for (i = 0; i < 8; ++i)
		WRITE_ONCE(*(u64 *)(payload_va + 3 * PAGE_SIZE + 0xd00 + i * 8), vector + i * 0x80);
	return 0;
out:
	return rc;
}

static int __init v116_runtime_init(void)
{
	phys_addr_t l3_pa;
	u64 va_5a6000;
	unsigned i;
	int rc = -ENOMEM;

	v116_check_context_layout();
	if (xnu_sctlr && (xnu_sctlr != 0x34d4593dULL ||
	    ((read_sysreg(sctlr_el1) ^ xnu_sctlr) & ~0x8020ULL)))
		return -EINVAL;
	if (!run || !v116_xnu_walk() ||
	    (read_sysreg(mair_el1) & 0xff) != 0xff ||
	    v116_low_blob_end - v116_low_blob != PAGE_SIZE ||
	    v116_vector_blob_end - v116_vector_blob != PAGE_SIZE)
		return -EINVAL;
	v116_cpus = kcalloc(V116_MAX_CPUS, sizeof(*v116_cpus), GFP_KERNEL);
	if (!v116_cpus)
		return -ENOMEM;
	va_5a6000 = (signed_va & ~(u64)(PAGE_SIZE - 1)) + PAGE_SIZE;
	if (!v116_find_xnu_l3(va_5a6000, &l3_pa)) {
		rc = -EINVAL;
		goto out;
	}
	v116_va_5a0000 = memremap(0x803ba0000ULL, 16 * PAGE_SIZE, MEMREMAP_WB);
	if (!v116_va_5a0000)
		goto out;
	v116_va_l3_5a6000 = memremap(l3_pa, PAGE_SIZE, MEMREMAP_WB);
	if (!v116_va_l3_5a6000)
		goto out;
	v116_l3_idx_5a6000 = (va_5a6000 >> 12) & 0x1ff;
	v116_pte6_init = READ_ONCE(v116_va_l3_5a6000[v116_l3_idx_5a6000]);
	if ((v116_pte6_init & 3) != V116_TABLE ||
	    (v116_pte6_init & V116_ADDR_MASK) != 0x803ba6000ULL) {
		rc = -EINVAL;
		goto out;
	}
	for (i = 0; i < ARRAY_SIZE(v116_blk_init); ++i)
		v116_blk_init[i] = v116_fnv_page(v116_va_5a0000 + i * PAGE_SIZE);
	rc = v116_scan_setup(va_5a6000, l3_pa);
	if (rc)
		goto out;
	rc = -ENOMEM;
	for (i = 0; i < V116_MAX_CPUS; ++i) {
		rc = v116_setup_cpu(i);
		if (rc)
			goto out;
	}
	v116_wd = ioremap(V116_WD1_PA, PAGE_SIZE);
	if (!v116_wd) {
		rc = -ENOMEM;
		goto out;
	}
	v116_aic = ioremap(V116_AIC_PA, V116_AIC_SIZE);
    if (!v116_aic) {
        rc = -ENOMEM;
        goto out;
    }
    {
        u32 nr_irq, whoami;
        preempt_disable();
        nr_irq = readl(v116_aic + 0x0004) & 0xffff;
        whoami = readl(v116_aic + 0x2000);
        v116_nr_irq = nr_irq;
        v116_nr_words = DIV_ROUND_UP(nr_irq, 32);
        if (nr_irq < 32 || nr_irq > 1024 || v116_nr_words < 1 || v116_nr_words > 32 ||
            whoami != smp_processor_id() || whoami >= V116_MAX_CPUS) {
            preempt_enable();
            rc = -ENODEV;
            goto out;
        }
        preempt_enable();
    }
	dsb(sy);
	for (i = 0; i < V116_MAX_CPUS; ++i) {
		phys_addr_t code = v116_cpus[i].p.code_pa;
		phys_addr_t ab_pa = page_to_phys(v116_cpus[i].p.ab_page);
		pr_info("v116-runtime: cpu=%u armed code_pa=%pa ab_pa=%pa f5=%llx f6=%llx pte6=%llx\n",
			i, &code, &ab_pa, v116_blk_init[5], v116_blk_init[6], v116_pte6_init);
	}
	return 0;
out:
	v116_scan_release();
	if (v116_va_l3_5a6000) {
		memunmap(v116_va_l3_5a6000);
		v116_va_l3_5a6000 = NULL;
	}
	if (v116_va_5a0000) {
		memunmap(v116_va_5a0000);
		v116_va_5a0000 = NULL;
	}
	if (v116_aic) {
		iounmap(v116_aic);
		v116_aic = NULL;
	}
	if (v116_wd) {
		iounmap(v116_wd);
		v116_wd = NULL;
	}
	for (i = 0; i < V116_MAX_CPUS; ++i)
		v116_free(&v116_cpus[i].p);
	kfree(v116_cpus);
	v116_cpus = NULL;
	return rc;
}

static void __exit v116_runtime_exit(void)
{
	v116_unregister_hooks();
	v116_scan_release();
	if (v116_va_l3_5a6000) {
		memunmap(v116_va_l3_5a6000);
		v116_va_l3_5a6000 = NULL;
	}
	if (v116_va_5a0000) {
		memunmap(v116_va_5a0000);
		v116_va_5a0000 = NULL;
	}
	if (v116_aic) {
		iounmap(v116_aic);
		v116_aic = NULL;
	}
	if (v116_wd) {
		writel(0, v116_wd + 0x1c);
		(void)readl(v116_wd + 0x1c);
		iounmap(v116_wd);
		v116_wd = NULL;
	}
	for (unsigned int cpu = 0; cpu < V116_MAX_CPUS; ++cpu)
		v116_free(&v116_cpus[cpu].p);
	kfree(v116_cpus);
	v116_cpus = NULL;
}
module_init(v116_runtime_init);
module_exit(v116_runtime_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("J72 V116 repeatable signed-XNU CPACR re-arm");

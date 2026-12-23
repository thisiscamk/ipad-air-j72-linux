/*
 * V41 zero-FP/NEON static AArch64 Linux /init for iPad Air 1 (J72) warm boot.
 * Derived from proven live V34 /init; mounts debugfs read-write at boot and adds
 * ansbridge_rd, ansbridge (PMGR Bridge 10 0x208000000 settings),
 * rd64, wr64, and hexdump for interactive ANS1 and display bring-up.
 */
#include <stdint.h>
#include <stddef.h>

void *memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

void *memset(void *dst, int value, size_t n)
{
    unsigned char *d = dst;
    for (size_t i = 0; i < n; ++i) d[i] = (unsigned char)value;
    return dst;
}

#define SYS_mkdirat           34
#define SYS_pwrite64          68
#define SYS_kill             129
#define SYS_rt_sigaction     134
#define SYS_rt_sigreturn     139
#define SYS_symlinkat         36
#define SYS_unlinkat          35
#define SYS_mount             40
#define SYS_umount2           39
#define SYS_chdir             49
#define SYS_chroot            51
#define SYS_openat            56
#define SYS_pipe2             59
#define SYS_close             57
#define SYS_getdents64        61
#define SYS_lseek             62
#define SYS_read              63
#define SYS_write             64
#define SYS_fsync             82
#define SYS_readlinkat        78
#define SYS_sync              81
#define SYS_fcntl             25
#define SYS_dup3              24
#define SYS_exit              93
#define SYS_nanosleep         101
#define SYS_delete_module     106
#define SYS_sched_setaffinity 122
#define SYS_reboot            142
#define SYS_getcpu            168
#define SYS_getpid            172
#define SYS_munmap            215
#define SYS_clone             220
#define SYS_execve            221
#define SYS_mmap              222
#define SYS_wait4             260
#define SYS_finit_module      273

#define AT_FDCWD    (-100)
#define O_RDONLY    0
#define O_WRONLY    1
#define O_RDWR      2
#define O_CREAT     0100
#define O_TRUNC     01000
#define O_EXCL      0200
#define O_NONBLOCK  04000
#define O_DIRECTORY 040000
#define O_SYNC      04010000
#define F_SETFL     4

#define PROT_READ   1
#define PROT_WRITE  2
#define MAP_SHARED  1
#define MAP_ANONYMOUS 0x20

#define SIGCHLD 17
#define SIGILL_NUM 4
#define SIGUSR1_NUM 10
#define SA_RESTORER_FLAG 0x04000000ULL
#define WNOHANG 1
#define LINUX_REBOOT_MAGIC1      0xfee1deadU
#define LINUX_REBOOT_MAGIC2      672274793U
#define LINUX_REBOOT_CMD_RESTART 0x01234567U

#define MS_RDONLY 1
#define MS_NOSUID 2
#define MS_NODEV  4
#define MS_NOEXEC 8
#define MS_BIND 4096
#define MS_MOVE 8192
#define MNT_DETACH 2

struct kernel_sigaction {
    void (*sa_handler)(int);
    uint64_t sa_flags;
    void (*sa_restorer)(void);
    uint64_t sa_mask;
};

struct timespec {
    long tv_sec;
    long tv_nsec;
};

struct linux_dirent64 {
    uint64_t d_ino;
    int64_t  d_off;
    uint16_t d_reclen;
    uint8_t  d_type;
    char     d_name[];
};

struct reg_write {
    uint64_t pa;
    uint32_t val;
};

static const struct reg_write bridge10_writes[] = {
    { 0x208000014ULL, 0x80010004U },
    { 0x208001000ULL, 0xc00f000fU },
    { 0x208020008ULL, 0x00000909U },
    { 0x20802000cULL, 0x00000909U },
    { 0x208030008ULL, 0x00000505U },
    { 0x20803000cULL, 0x00000505U },
    { 0x208031008ULL, 0x00000505U },
    { 0x20803100cULL, 0x00000505U },
};

static const uint64_t disp_usb_bridge_addrs[] = {
    0x206000008ULL, 0x20600001cULL,
    0x206100014ULL, 0x206101000ULL,
    0x20cb00000ULL, 0x20cb00004ULL, 0x20cb00010ULL,
};

static inline long sc6(long nr, long a0, long a1, long a2, long a3, long a4, long a5)
{
    register long x8 __asm__("x8") = nr;
    register long x0 __asm__("x0") = a0;
    register long x1 __asm__("x1") = a1;
    register long x2 __asm__("x2") = a2;
    register long x3 __asm__("x3") = a3;
    register long x4 __asm__("x4") = a4;
    register long x5 __asm__("x5") = a5;
    __asm__ volatile("svc #0"
        : "+r"(x0)
        : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
        : "memory");
    return x0;
}

static inline long sc1(long nr, long a0) { return sc6(nr, a0, 0, 0, 0, 0, 0); }
static inline long sc2(long nr, long a0, long a1) { return sc6(nr, a0, a1, 0, 0, 0, 0); }
static inline long sc3(long nr, long a0, long a1, long a2) { return sc6(nr, a0, a1, a2, 0, 0, 0); }
static inline long sc4(long nr, long a0, long a1, long a2, long a3) { return sc6(nr, a0, a1, a2, a3, 0, 0); }
static inline long sc5(long nr, long a0, long a1, long a2, long a3, long a4) { return sc6(nr, a0, a1, a2, a3, a4, 0); }

static size_t slen(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int str_contains(const char *hay, const char *needle)
{
    for (; *hay; hay++) {
        const char *h = hay;
        const char *n = needle;
        while (*h && *n && *h == *n) { h++; n++; }
        if (!*n) return 1;
    }
    return !*needle;
}

static int parse_decimal_u64(const char *s, uint64_t *out)
{
    uint64_t n = 0;
    if (!*s) return -1;
    while (*s) {
        if (*s < '0' || *s > '9' || n > (UINT64_MAX - (uint64_t)(*s - '0')) / 10) return -1;
        n = n * 10 + (uint64_t)(*s++ - '0');
    }
    *out = n;
    return 0;
}

static int starts_with(const char *s, const char *p)
{
    while (*p) {
        if (*s++ != *p++) return 0;
    }
    return 1;
}

static void scopy(char *dst, const char *src, size_t cap)
{
    size_t i = 0;
    if (cap == 0) return;
    while (src[i] && i + 1 < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static void sappend(char *dst, const char *src, size_t cap)
{
    size_t d = slen(dst);
    size_t i = 0;
    if (d + 1 >= cap) return;
    while (src[i] && d + i + 1 < cap) {
        dst[d + i] = src[i];
        i++;
    }
    dst[d + i] = 0;
}

static int parse_hex_u64(const char *s, uint64_t *out)
{
    uint64_t v = 0;
    int any = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (*s) {
        char c = *s++;
        uint64_t d;
        if (c >= '0' && c <= '9') d = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (uint64_t)(c - 'A' + 10);
        else return -1;
        v = (v << 4) | d;
        any = 1;
    }
    if (!any) return -1;
    *out = v;
    return 0;
}

static char v157_early_buf[16384];
static size_t v157_early_len;
static int v157_early_rc=-999;

static void write_all(int fd, const char *buf, size_t len)
{
    if(fd==-1){
        size_t free_bytes=sizeof(v157_early_buf)-1-v157_early_len;
        size_t n=len<free_bytes?len:free_bytes;
        for(size_t i=0;i<n;i++)v157_early_buf[v157_early_len+i]=buf[i];
        v157_early_len+=n;v157_early_buf[v157_early_len]=0;return;
    }
    size_t off = 0;
    while (off < len) {
        long r = sc3(SYS_write, fd, (long)(buf + off), (long)(len - off));
        if (r <= 0) break;
        off += (size_t)r;
    }
}

static void wputs(int fd, const char *s)
{
    write_all(fd, s, slen(s));
}

static void wput_int(int fd, long v)
{
    char tmp[32];
    int i = 0;
    unsigned long u;
    if (v < 0) {
        write_all(fd, "-", 1);
        u = (unsigned long)(-(v + 1)) + 1UL;
    } else {
        u = (unsigned long)v;
    }
    if (u == 0) {
        write_all(fd, "0", 1);
        return;
    }
    while (u > 0 && i < 31) {
        tmp[i++] = (char)('0' + (u % 10));
        u /= 10;
    }
    while (i > 0) write_all(fd, &tmp[--i], 1);
}

static void wput_hex64(int fd, uint64_t v, int width)
{
    static const char hex[] = "0123456789abcdef";
    char buf[18];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < width; i++) {
        int shift = (width - 1 - i) * 4;
        buf[2 + i] = hex[(v >> shift) & 0xf];
    }
    write_all(fd, buf, (size_t)(2 + width));
}

static void msleep(long ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    sc2(SYS_nanosleep, (long)&ts, 0);
}

static long write_file_str(const char *path, const char *val)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return fd;
    long r = sc3(SYS_write, fd, (long)val, (long)slen(val));
    sc1(SYS_close, fd);
    return r;
}

static void klog(const char *msg)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/kmsg", O_WRONLY, 0);
    if (fd >= 0) {
        wputs((int)fd, msg);
        sc1(SYS_close, fd);
    }
}

static int mmio_rd32(uint64_t pa, uint32_t *out)
{
    if (pa & 3ULL) return -22;
    long fd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) return (int)fd;
    uint64_t page = pa & ~0xfffULL;
    uint64_t off = pa & 0xfffULL;
    long map = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (long)page);
    sc1(SYS_close, fd);
    if (map < 0 && map > -4096) return (int)map;
    *out = *(volatile uint32_t *)(map + (long)off);
    sc2(SYS_munmap, map, 4096);
    return 0;
}

static int mmio_wr32(uint64_t pa, uint32_t val, uint32_t *before_out, uint32_t *after_out)
{
    if (pa & 3ULL) return -22;
    long fd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) return (int)fd;
    uint64_t page = pa & ~0xfffULL;
    uint64_t off = pa & 0xfffULL;
    long map = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (long)page);
    sc1(SYS_close, fd);
    if (map < 0 && map > -4096) return (int)map;
    volatile uint32_t *p = (volatile uint32_t *)(map + (long)off);
    uint32_t b = *p;
    *p = val;
    __asm__ volatile("dsb sy" ::: "memory");
    uint32_t a = *p;
    sc2(SYS_munmap, map, 4096);
    if (before_out) *before_out = b;
    if (after_out) *after_out = a;
    return 0;
}

static int mmio_rd64(uint64_t pa, uint64_t *out)
{
    if (pa & 7ULL) return -22;
    long fd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) return (int)fd;
    uint64_t page = pa & ~0xfffULL;
    uint64_t off = pa & 0xfffULL;
    long map = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (long)page);
    sc1(SYS_close, fd);
    if (map < 0 && map > -4096) return (int)map;
    *out = *(volatile uint64_t *)(map + (long)off);
    sc2(SYS_munmap, map, 4096);
    return 0;
}

static int mmio_wr64(uint64_t pa, uint64_t val)
{
    if (pa & 7ULL) return -22;
    long fd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) return (int)fd;
    uint64_t page = pa & ~0xfffULL;
    uint64_t off = pa & 0xfffULL;
    long map = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (long)page);
    sc1(SYS_close, fd);
    if (map < 0 && map > -4096) return (int)map;
    *(volatile uint64_t *)(map + (long)off) = val;
    __asm__ volatile("dsb sy" ::: "memory");
    sc2(SYS_munmap, map, 4096);
    return 0;
}

static void pmgr_set_state(int fd, const char *name, uint64_t pa, uint32_t target, int assert_rst)
{
    uint32_t v = 0, b = 0, a = 0;
    int rc = mmio_rd32(pa, &v);
    if (rc < 0) {
        wputs(fd, "ERR rd "); wputs(fd, name); wputs(fd, " rc="); wput_int(fd, rc); wputs(fd, "\r\n");
        return;
    }
    uint32_t nv = v & ~((1U << 28) | (3U << 8) | 0xfU);
    nv |= (target & 0xfU);
    if (assert_rst > 0) nv |= (1U << 31);
    else if (assert_rst == 0) nv &= ~(1U << 31);
    mmio_wr32(pa, nv, &b, &a);
    wputs(fd, "pmgr "); wputs(fd, name); wputs(fd, " ");
    wput_hex64(fd, b, 8); wputs(fd, " -> "); wput_hex64(fd, a, 8);
    for (int i = 0; i < 100; i++) {
        mmio_rd32(pa, &a);
        if (((a >> 4) & 0xfU) == (target & 0xfU)) break;
        msleep(1);
    }
    wputs(fd, " (settled "); wput_hex64(fd, a, 8); wputs(fd, ")\r\n");
}

static void do_ansreset(int fd)
{
    const uint64_t PA_AKF_CTRL = 0x208040028ULL;
    const uint64_t PA_ANS      = 0x20e020200ULL;
    const uint64_t PA_ANS_DLL  = 0x20e020208ULL;
    uint32_t b = 0, a = 0;

    wputs(fd, "=== ANS1 WARM PMGR RESET ===\r\n");
    mmio_wr32(PA_AKF_CTRL, 0, &b, &a);
    wputs(fd, "akf_ctrl "); wput_hex64(fd, b, 8); wputs(fd, " -> "); wput_hex64(fd, a, 8); wputs(fd, "\r\n");

    pmgr_set_state(fd, "ans(on)", PA_ANS, 0xf, 0);
    pmgr_set_state(fd, "ans_dll(on)", PA_ANS_DLL, 0xf, 0);
    msleep(5);
    pmgr_set_state(fd, "ans_dll(rst=1)", PA_ANS_DLL, 0xf, 1);
    pmgr_set_state(fd, "ans(rst=1)", PA_ANS, 0xf, 1);
    msleep(5);
    pmgr_set_state(fd, "ans(rst=0)", PA_ANS, 0xf, 0);
    pmgr_set_state(fd, "ans_dll(rst=0)", PA_ANS_DLL, 0xf, 0);
    msleep(5);
    pmgr_set_state(fd, "ans_dll(off)", PA_ANS_DLL, 0x0, 0);
    pmgr_set_state(fd, "ans(off)", PA_ANS, 0x0, 0);
    msleep(20);
    pmgr_set_state(fd, "ans(on2)", PA_ANS, 0xf, 0);
    pmgr_set_state(fd, "ans_dll(on2)", PA_ANS_DLL, 0xf, 0);
    msleep(10);
    wputs(fd, "=== ANS1 RESET DONE ===\r\n");
}

static void do_ansbridge_rd(int fd)
{
    wputs(fd, "=== BRIDGE 10 (ANS 0x208000000) ===\r\n");
    for (size_t i = 0; i < sizeof(bridge10_writes) / sizeof(bridge10_writes[0]); i++) {
        uint32_t v = 0;
        int rc = mmio_rd32(bridge10_writes[i].pa, &v);
        wput_hex64(fd, bridge10_writes[i].pa, 10);
        if (rc == 0) {
            wputs(fd, " = "); wput_hex64(fd, v, 8);
            wputs(fd, " (ios="); wput_hex64(fd, bridge10_writes[i].val, 8); wputs(fd, ")\r\n");
        } else {
            wputs(fd, " ERR rc="); wput_int(fd, rc); wputs(fd, "\r\n");
        }
    }
    wputs(fd, "=== BRIDGES 7/8/13 (DISP/USB) ===\r\n");
    for (size_t i = 0; i < sizeof(disp_usb_bridge_addrs) / sizeof(disp_usb_bridge_addrs[0]); i++) {
        uint32_t v = 0;
        int rc = mmio_rd32(disp_usb_bridge_addrs[i], &v);
        wput_hex64(fd, disp_usb_bridge_addrs[i], 10);
        if (rc == 0) { wputs(fd, " = "); wput_hex64(fd, v, 8); wputs(fd, "\r\n"); }
        else { wputs(fd, " ERR rc="); wput_int(fd, rc); wputs(fd, "\r\n"); }
    }
}

static int do_ansbridge(int fd)
{
    int failure = 0;
    wputs(fd, "=== APPLY BRIDGE 10 (ANS 0x208000000) ===\r\n");
    for (size_t i = 0; i < sizeof(bridge10_writes) / sizeof(bridge10_writes[0]); i++) {
        uint32_t b = 0, a = 0;
        int rc = mmio_wr32(bridge10_writes[i].pa, bridge10_writes[i].val, &b, &a);
        wput_hex64(fd, bridge10_writes[i].pa, 10);
        if (rc == 0) {
            wputs(fd, ": "); wput_hex64(fd, b, 8);
            wputs(fd, " -> "); wput_hex64(fd, a, 8); wputs(fd, "\r\n");
        } else {
            failure = rc;
            wputs(fd, " ERR rc="); wput_int(fd, rc); wputs(fd, "\r\n");
        }
    }
    return failure;
}

static void do_anstimebase(int fd)
{
    uint32_t c0 = 0, lo0 = 0, hi0 = 0, b = 0, a = 0, lo1 = 0, lo2 = 0;
    uint64_t now = 0;
    __asm__ volatile("mrs %0, cntvct_el0" : "=r"(now));
    mmio_rd32(0x20804080cULL, &c0);
    mmio_rd32(0x208040810ULL, &lo0);
    mmio_rd32(0x208040818ULL, &hi0);
    wputs(fd, "=== ANS1 TIMEBASE SYNC (AppleA7IOPV1 0x20804080c/810/818) ===\r\n");
    wputs(fd, "before: ctrl="); wput_hex64(fd, c0, 8);
    wputs(fd, " lo="); wput_hex64(fd, lo0, 8);
    wputs(fd, " hi="); wput_hex64(fd, hi0, 8);
    wputs(fd, " cntvct="); wput_hex64(fd, now, 16); wputs(fd, "\r\n");

    mmio_wr32(0x20804080cULL, c0 & ~2U, &b, &a);
    mmio_wr32(0x208040810ULL, (uint32_t)(now & 0xffffffffULL), 0, 0);
    mmio_wr32(0x208040818ULL, (uint32_t)(now >> 32), 0, 0);
    mmio_wr32(0x20804080cULL, c0 | 2U, &b, &a);
    mmio_rd32(0x208040810ULL, &lo1);
    msleep(10);
    mmio_rd32(0x208040810ULL, &lo2);
    wputs(fd, "after:  ctrl="); wput_hex64(fd, a, 8);
    wputs(fd, " lo(t0)="); wput_hex64(fd, lo1, 8);
    wputs(fd, " lo(t0+10ms)="); wput_hex64(fd, lo2, 8); wputs(fd, "\r\n");
}

static void do_hexdump(int fd, uint64_t pa, uint64_t nwords)
{
    if (pa & 3ULL) { wputs(fd, "unaligned pa\r\n"); return; }
    if (nwords > 64) nwords = 64;
    for (uint64_t i = 0; i < nwords; i++) {
        uint32_t v = 0;
        uint64_t cur = pa + i * 4ULL;
        int rc = mmio_rd32(cur, &v);
        if ((i & 3ULL) == 0) { wput_hex64(fd, cur, 10); wputs(fd, ":"); }
        wputs(fd, " ");
        if (rc == 0) wput_hex64(fd, v, 8);
        else wputs(fd, "ERR");
        if ((i & 3ULL) == 3 || i + 1 == nwords) wputs(fd, "\r\n");
    }
}

static int find_first_udc(char *out, size_t cap)
{
    char buf[2048];
    long fd = sc4(SYS_openat, AT_FDCWD, (long)"/sys/class/udc", O_RDONLY | O_DIRECTORY, 0);
    if (fd < 0) return -1;
    long n = sc3(SYS_getdents64, fd, (long)buf, sizeof(buf));
    sc1(SYS_close, fd);
    if (n <= 0) return -1;
    long pos = 0;
    while (pos < n) {
        struct linux_dirent64 *d = (struct linux_dirent64 *)(buf + pos);
        if (d->d_name[0] != '.') {
            scopy(out, d->d_name, cap);
            return 0;
        }
        if (d->d_reclen == 0) break;
        pos += d->d_reclen;
    }
    return -1;
}

static int setup_usb_gadget(char *udc_out, size_t udc_cap)
{
    const char *g = "/sys/kernel/config/usb_gadget/orchard-system";
    char path[256];
    int tries = 0;

    sc3(SYS_mkdirat, AT_FDCWD, (long)"/sys/kernel/config", 0755);
    sc5(SYS_mount, (long)"configfs", (long)"/sys/kernel/config", (long)"configfs",
        MS_NODEV | MS_NOEXEC | MS_NOSUID, 0);

    udc_out[0] = 0;
    while (tries < 60) {
        if (find_first_udc(udc_out, udc_cap) == 0 && udc_out[0] != 0)
            break;
        msleep(100);
        tries++;
    }
    if (udc_out[0] == 0) return -1;

    sc3(SYS_mkdirat, AT_FDCWD, (long)g, 0755);

    scopy(path, g, sizeof(path)); sappend(path, "/idVendor", sizeof(path));
    write_file_str(path, "0x05ac\n");
    scopy(path, g, sizeof(path)); sappend(path, "/idProduct", sizeof(path));
    write_file_str(path, "0x1014\n");
    scopy(path, g, sizeof(path)); sappend(path, "/bDeviceClass", sizeof(path));
    write_file_str(path, "0xef\n");
    scopy(path, g, sizeof(path)); sappend(path, "/bDeviceSubClass", sizeof(path));
    write_file_str(path, "0x02\n");
    scopy(path, g, sizeof(path)); sappend(path, "/bDeviceProtocol", sizeof(path));
    write_file_str(path, "0x01\n");

    scopy(path, g, sizeof(path)); sappend(path, "/strings/0x409", sizeof(path));
    sc3(SYS_mkdirat, AT_FDCWD, (long)path, 0755);
    scopy(path, g, sizeof(path)); sappend(path, "/strings/0x409/manufacturer", sizeof(path));
    write_file_str(path, "Orchard Linux\n");
    scopy(path, g, sizeof(path)); sappend(path, "/strings/0x409/product", sizeof(path));
    write_file_str(path, "Omarchy-V55\n");
    scopy(path, g, sizeof(path)); sappend(path, "/strings/0x409/serialnumber", sizeof(path));
    write_file_str(path, "BOARD:j72 ID:v41async0001\n");

    scopy(path, g, sizeof(path)); sappend(path, "/configs/c.1", sizeof(path));
    sc3(SYS_mkdirat, AT_FDCWD, (long)path, 0755);
    scopy(path, g, sizeof(path)); sappend(path, "/configs/c.1/strings/0x409", sizeof(path));
    sc3(SYS_mkdirat, AT_FDCWD, (long)path, 0755);
    scopy(path, g, sizeof(path)); sappend(path, "/configs/c.1/strings/0x409/configuration", sizeof(path));
    write_file_str(path, "USB network and serial\n");
    scopy(path, g, sizeof(path)); sappend(path, "/configs/c.1/MaxPower", sizeof(path));
    write_file_str(path, "500\n");

    scopy(path, g, sizeof(path)); sappend(path, "/functions/ncm.usb0", sizeof(path));
    sc3(SYS_mkdirat, AT_FDCWD, (long)path, 0755);
    scopy(path, g, sizeof(path)); sappend(path, "/functions/acm.usb0", sizeof(path));
    sc3(SYS_mkdirat, AT_FDCWD, (long)path, 0755);

    sc3(SYS_symlinkat,
        (long)"/sys/kernel/config/usb_gadget/orchard-system/functions/ncm.usb0",
        AT_FDCWD,
        (long)"/sys/kernel/config/usb_gadget/orchard-system/configs/c.1/ncm.usb0");
    sc3(SYS_symlinkat,
        (long)"/sys/kernel/config/usb_gadget/orchard-system/functions/acm.usb0",
        AT_FDCWD,
        (long)"/sys/kernel/config/usb_gadget/orchard-system/configs/c.1/acm.usb0");

    scopy(path, g, sizeof(path)); sappend(path, "/UDC", sizeof(path));
    char udc_nl[128];
    scopy(udc_nl, udc_out, sizeof(udc_nl));
    sappend(udc_nl, "\n", sizeof(udc_nl));
    if (write_file_str(path, udc_nl) < 0) return -2;
    return 0;
}

static long disarm_j72_wd0(void)
{
    uint32_t b = 0, a = 0;
    int rc = mmio_wr32(0x20e02700cULL, 0, &b, &a);
    if (rc < 0) return rc;
    return (long)((b << 8) | (a & 0xff));
}

static int probe_el0_fp_on_cpu(int cpu)
{
    long pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid < 0) return (int)pid;
    if (pid == 0) {
        uint64_t mask = 1ULL << (unsigned)cpu;
        long r = sc3(SYS_sched_setaffinity, 0, sizeof(mask), (long)&mask);
        if (r < 0) sc1(SYS_exit, 99);
        unsigned cur_cpu = 99, node = 0;
        sc3(SYS_getcpu, (long)&cur_cpu, (long)&node, 0);
        if ((int)cur_cpu != cpu) sc1(SYS_exit, 98);
        __asm__ volatile(".word 0x9e6703e0" ::: "memory");
        sc1(SYS_exit, 0);
    }
    int status = 0;
    sc4(SYS_wait4, pid, (long)&status, 0, 0);
    return status;
}

static void print_fp_status(int fd, int cpu, int status)
{
    wputs(fd, "fp_probe cpu="); wput_int(fd, cpu);
    wputs(fd, " raw_wait_status="); wput_int(fd, status);
    if (status == 0) wputs(fd, " => PASS\r\n");
    else if ((status & 0x7f) != 0) { wputs(fd, " => SIGNAL "); wput_int(fd, status & 0x7f); wputs(fd, "\r\n"); }
    else { wputs(fd, " => EXIT "); wput_int(fd, (status >> 8) & 0xff); wputs(fd, "\r\n"); }
}

static void dump_file(int out_fd, const char *path, int nonblock)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)path, O_RDONLY | (nonblock ? O_NONBLOCK : 0), 0);
    if (fd < 0) {
        wputs(out_fd, "ERR open "); wputs(out_fd, path);
        wputs(out_fd, " rc="); wput_int(out_fd, fd); wputs(out_fd, "\r\n");
        return;
    }
    char buf[1024];
    for (int iter = 0; iter < 512; iter++) {
        long n = sc3(SYS_read, fd, (long)buf, sizeof(buf));
        if (n <= 0) break;
        write_all(out_fd, buf, (size_t)n);
    }
    sc1(SYS_close, fd);
    wputs(out_fd, "\r\n");
}

static void v116_iomem(int out_fd)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)"/proc/iomem", O_RDONLY, 0);
    char buf[1024];
    size_t total = 0;
    wputs(out_fd, "IOMEM_BEGIN\r\n");
    if (fd < 0) {
        wputs(out_fd, "IOMEM_OPEN_RC "); wput_int(out_fd, fd); wputs(out_fd, "\r\n");
    } else {
        for (int i = 0; i < 4; ++i) {
            long n = sc3(SYS_read, fd, (long)buf, sizeof(buf));
            if (n <= 0) break;
            write_all(out_fd, buf, (size_t)n);
            total += (size_t)n;
        }
        sc1(SYS_close, fd);
    }
    wputs(out_fd, "\r\nIOMEM_END bytes="); wput_int(out_fd, (long)total);
    wputs(out_fd, total == 4096 ? " truncated=possible\r\n" : " truncated=no\r\n");
}

static void v116_resvmem(int out_fd)
{
    const char *base = "/sys/firmware/devicetree/base/reserved-memory";
    long fd = sc4(SYS_openat, AT_FDCWD, (long)base, O_RDONLY | O_DIRECTORY, 0);
    char entries[2048];
    int children = 0;
    wputs(out_fd, "RESVMEM_BEGIN\r\n");
    if (fd < 0) {
        wputs(out_fd, "RESVMEM_OPEN_RC "); wput_int(out_fd, fd); wputs(out_fd, "\r\n");
    } else {
        for (int batch = 0; batch < 8 && children < 64; ++batch) {
            long n = sc3(SYS_getdents64, fd, (long)entries, sizeof(entries));
            if (n <= 0) break;
            for (long pos = 0; pos < n && children < 64;) {
                struct linux_dirent64 *d = (struct linux_dirent64 *)(entries + pos);
                if (d->d_reclen < offsetof(struct linux_dirent64, d_name) + 1 ||
                    pos + d->d_reclen > n) break;
                pos += d->d_reclen;
                if (d->d_type != 4 || streq(d->d_name, ".") || streq(d->d_name, "..") ||
                    slen(d->d_name) > 100) continue;
                ++children;
                char path[256];
                uint8_t reg[32];
                scopy(path, base, sizeof(path)); sappend(path, "/", sizeof(path));
                sappend(path, d->d_name, sizeof(path));
                wputs(out_fd, "RESVMEM_CHILD "); wputs(out_fd, d->d_name);
                char reg_path[256];
                scopy(reg_path, path, sizeof(reg_path)); sappend(reg_path, "/reg", sizeof(reg_path));
                long rf = sc4(SYS_openat, AT_FDCWD, (long)reg_path, O_RDONLY, 0);
                if (rf < 0) wputs(out_fd, " reg=ABSENT");
                else {
                    long nr = sc3(SYS_read, rf, (long)reg, sizeof(reg));
                    sc1(SYS_close, rf);
                    wputs(out_fd, " reg=");
                    if (nr < 0) wputs(out_fd, "READ_ERROR");
                    else for (long k = 0; k < nr; ++k) wput_hex64(out_fd, reg[k], 2);
                    if (nr == 32) wputs(out_fd, "[MAX32]");
                }
                sappend(path, "/no-map", sizeof(path));
                long nf = sc4(SYS_openat, AT_FDCWD, (long)path, O_RDONLY, 0);
                if (nf >= 0) sc1(SYS_close, nf);
                wputs(out_fd, nf >= 0 ? " no-map=yes\r\n" : " no-map=no\r\n");
            }
        }
        sc1(SYS_close, fd);
    }
    wputs(out_fd, "RESVMEM_END children="); wput_int(out_fd, children);
    wputs(out_fd, children == 64 ? " truncated=possible\r\n" : " truncated=no\r\n");
}

static void list_dir(int out_fd, const char *path)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)path, O_RDONLY | O_DIRECTORY, 0);
    if (fd < 0) {
        wputs(out_fd, "ERR opendir "); wputs(out_fd, path);
        wputs(out_fd, " rc="); wput_int(out_fd, fd); wputs(out_fd, "\r\n");
        return;
    }
    char buf[2048];
    for (;;) {
        long n = sc3(SYS_getdents64, fd, (long)buf, sizeof(buf));
        if (n <= 0) break;
        long pos = 0;
        while (pos < n) {
            struct linux_dirent64 *d = (struct linux_dirent64 *)(buf + pos);
            wputs(out_fd, d->d_name); wputs(out_fd, "\r\n");
            if (d->d_reclen == 0) break;
            pos += d->d_reclen;
        }
    }
    sc1(SYS_close, fd);
}

static void do_insmod(int out_fd, const char *path)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)path, O_RDONLY, 0);
    if (fd < 0) {
        wputs(out_fd, "ERR open module rc="); wput_int(out_fd, fd); wputs(out_fd, "\r\n");
        return;
    }
    long r = sc3(SYS_finit_module, fd, (long)"", 0);
    sc1(SYS_close, fd);
    wputs(out_fd, "finit_module "); wputs(out_fd, path);
    wputs(out_fd, " rc="); wput_int(out_fd, r); wputs(out_fd, "\r\n");
}

static void do_mount_cmd(int fd, char *arg, unsigned long flags, const char *label)
{
    char *a = arg;
    char *b = a; while (*b && *b != ' ') b++;
    char *c = (*b == ' ') ? b + 1 : b;
    if (*b == ' ') *b = 0;
    char *d = c; while (*d && *d != ' ') d++;
    char *fs = (*d == ' ') ? d + 1 : d;
    if (*d == ' ') *d = 0;
    if (*a && *c && *fs) {
        long r = sc5(SYS_mount, (long)a, (long)c, (long)fs, (long)flags, 0);
        wputs(fd, label); wputs(fd, " rc="); wput_int(fd, r); wputs(fd, "\r\n");
    } else {
        wputs(fd, "usage: "); wputs(fd, label); wputs(fd, " <dev> <dir> <fs>\r\n");
    }
}



static long do_insmod_bg(int fd, const char *path)
{
    long pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid < 0) {
        wputs(fd, "ERR clone rc="); wput_int(fd, pid); wputs(fd, "\r\n");
        return pid;
    }
    if (pid == 0) {
        long mfd = sc4(SYS_openat, AT_FDCWD, (long)path, O_RDONLY, 0);
        long rc = mfd;
        if (mfd >= 0) {
            rc = sc3(SYS_finit_module, mfd, (long)"", 0);
            sc1(SYS_close, mfd);
        }
        if (rc == 0) klog("<6>v41-insmod-bg: finit_module rc=0 (SUCCESS)\n");
        else klog("<3>v41-insmod-bg: finit_module failed\n");
        sc1(SYS_exit, (rc == 0) ? 0 : 1);
    }
    wputs(fd, "insmod_bg spawned pid="); wput_int(fd, pid); wputs(fd, " path="); wputs(fd, path); wputs(fd, "\r\n");
    return pid;
}

static int do_ansreload_mode(int fd, int write_text)
{
    wputs(fd, "=== ANS1 CLEAN COLD-BOOT FIRMWARE RELOAD (0x83f800000, 8 MiB) ===\r\n");
    long fwfd = sc4(SYS_openat, AT_FDCWD, (long)"/ans1_clean.bin", O_RDONLY, 0);
    if (fwfd < 0) {
        wputs(fd, "ERR open /ans1_clean.bin rc="); wput_int(fd, fwfd); wputs(fd, "\r\n");
        return (int)fwfd;
    }
    long memfd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (memfd < 0) {
        sc1(SYS_close, fwfd);
        wputs(fd, "ERR open /dev/mem rc="); wput_int(fd, memfd); wputs(fd, "\r\n");
        return (int)memfd;
    }
    const uint64_t ans_pa = 0x83f800000ULL;
    const size_t ans_len = 0x800000UL;
    const size_t text_sz = 0x4a000UL;
    const size_t tlv_sz = 0xd0UL;
    const size_t fw_sz = 0x621c4UL;

    long map = sc6(SYS_mmap, 0, (long)ans_len, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, (long)ans_pa);
    sc1(SYS_close, memfd);
    if (map < 0 && map > -4096) {
        sc1(SYS_close, fwfd);
        wputs(fd, "ERR mmap 0x83f800000 rc="); wput_int(fd, map); wputs(fd, "\r\n");
        return (int)map;
    }
    volatile uint32_t *ram = (volatile uint32_t *)map;
    uint32_t saved_tlv[0xd0 / 4];
    for (size_t i = 0; i < tlv_sz / 4; i++) {
        saved_tlv[i] = ram[(text_sz / 4) + i];
    }
    wputs(fd, "live_text0="); wput_hex64(fd, ram[0], 8);
    wputs(fd, " live_stkg="); wput_hex64(fd, saved_tlv[0], 8);
    wputs(fd, " live_soc="); wput_hex64(fd, saved_tlv[5], 8);
    wputs(fd, " live_rhs0="); wput_hex64(fd, saved_tlv[46], 8);
    wputs(fd, "\r\n");
    if (saved_tlv[0] != 0x53544b47U) {
        wputs(fd, "ERR live TLV magic != STKG (0x53544b47); aborting reload\r\n");
        sc2(SYS_munmap, map, (long)ans_len);
        sc1(SYS_close, fwfd);
        return -22;
    }

    uint32_t buf[1024];
    size_t pos = 0;
    uint64_t text_diffs = 0;
    while (pos < fw_sz) {
        size_t want = fw_sz - pos;
        if (want > sizeof(buf)) want = sizeof(buf);
        size_t got = 0;
        while (got < want) {
            long r = sc3(SYS_read, fwfd, (long)((char *)buf + got), (long)(want - got));
            if (r <= 0) break;
            got += (size_t)r;
        }
        if (got != want) {
            wputs(fd, "ERR short read /ans1_clean.bin at "); wput_hex64(fd, pos, 8); wputs(fd, "\r\n");
            sc2(SYS_munmap, map, (long)ans_len);
            sc1(SYS_close, fwfd);
            return -5;
        }
        for (size_t i = 0; i < want / 4; i++) {
            size_t woff = (pos / 4) + i;
            if (woff < text_sz / 4) {
                if (ram[woff] != buf[i]) text_diffs++;
                if (write_text) ram[woff] = buf[i];
            } else if (woff >= (text_sz + tlv_sz) / 4) {
                ram[woff] = buf[i];
            }
        }
        pos += want;
    }
    sc1(SYS_close, fwfd);

    for (size_t i = 0; i < tlv_sz / 4; i++) {
        ram[(text_sz / 4) + i] = saved_tlv[i];
    }
    for (size_t woff = fw_sz / 4; woff < ans_len / 4; woff++) {
        ram[woff] = 0;
    }
    __asm__ volatile("dsb sy" ::: "memory");
    wputs(fd, "ANS1_RELOAD_OK text_diffs="); wput_int(fd, (long)text_diffs);
    wputs(fd, " post_stkg="); wput_hex64(fd, ram[text_sz / 4], 8);
    wputs(fd, " post_stack0="); wput_hex64(fd, ram[(text_sz + tlv_sz) / 4], 8);
    wputs(fd, "\r\n");
    sc2(SYS_munmap, map, (long)ans_len);
    return 0;
}

static int do_ansreload(int fd) { return do_ansreload_mode(fd, 1); }
static int do_ansreload_data(int fd) { return do_ansreload_mode(fd, 0); }

/* Normal SoC reset via Apple S5L8960X Watchdog WD1 (0x20e027000).
 * WD0 resets to recovery mode; WD1 triggers a normal reboot back to iOS
 * even if a kernel driver (e.g. apple-asp) is blocked in shutdown. */
static void do_wdreboot(int fd)
{
    int mfd = (int)sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (mfd < 0) {
        wputs(fd, "wdreboot: open /dev/mem rc="); wput_int(fd, mfd); wputs(fd, "\r\n");
        return;
    }
    long map = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0x20e027000ULL);
    sc1(SYS_close, mfd);
    if (map < 0 && map > -4096) {
        wputs(fd, "wdreboot: mmap rc="); wput_int(fd, map); wputs(fd, "\r\n");
        return;
    }
    wputs(fd, "wdreboot: triggering WD1 normal reset...\r\n");
    msleep(150);
    volatile uint32_t *wdt = (volatile uint32_t *)map;
    wdt[0x1c / 4] = 4U; /* APPLE_WDT_CTRL_RESET_EN */
    wdt[0x14 / 4] = 0U; /* APPLE_WDT_WD1_BITE_TIME */
    wdt[0x10 / 4] = 0U; /* APPLE_WDT_WD1_CUR_TIME */
    (void)wdt[0x10 / 4];
    __asm__ volatile("dsb sy" ::: "memory");
    for (;;) msleep(100);
}


/* ==== V43 READ-ONLY EL1 SNAPSHOT & PAGE-TABLE INSPECTOR (ZERO FP) ==== */
#include "v43_el1_snapshot.h"

static uint32_t rotr32_u(uint32_t x, unsigned n) { return (x >> n) | (x << (32U - n)); }

static void calc_sha256(const void *data, size_t len, uint8_t out[32])
{
    static const uint32_t k[64] = {
        0x428a2f98U,0x71374491U,0xb5c0fbcfU,0xe9b5dba5U,0x3956c25bU,0x59f111f1U,0x923f82a4U,0xab1c5ed5U,
        0xd807aa98U,0x12835b01U,0x243185beU,0x550c7dc3U,0x72be5d74U,0x80deb1feU,0x9bdc06a7U,0xc19bf174U,
        0xe49b69c1U,0xefbe4786U,0x0fc19dc6U,0x240ca1ccU,0x2de92c6fU,0x4a7484aaU,0x5cb0a9dcU,0x76f988daU,
        0x983e5152U,0xa831c66dU,0xb00327c8U,0xbf597fc7U,0xc6e00bf3U,0xd5a79147U,0x06ca6351U,0x14292967U,
        0x27b70a85U,0x2e1b2138U,0x4d2c6dfcU,0x53380d13U,0x650a7354U,0x766a0abbU,0x81c2c92eU,0x92722c85U,
        0xa2bfe8a1U,0xa81a664bU,0xc24b8b70U,0xc76c51a3U,0xd192e819U,0xd6990624U,0xf40e3585U,0x106aa070U,
        0x19a4c116U,0x1e376c08U,0x2748774cU,0x34b0bcb5U,0x391c0cb3U,0x4ed8aa4aU,0x5b9cca4fU,0x682e6ff3U,
        0x748f82eeU,0x78a5636fU,0x84c87814U,0x8cc70208U,0x90befffaU,0xa4506cebU,0xbef9a3f7U,0xc67178f2U
    };
    uint32_t h[8] = {
        0x6a09e667U,0xbb67ae85U,0x3c6ef372U,0xa54ff53aU,
        0x510e527fU,0x9b05688cU,0x1f83d9abU,0x5be0cd19U
    };
    const uint8_t *in = (const uint8_t *)data;
    uint8_t blk[64];
    size_t pos = 0;
    uint64_t bitlen = (uint64_t)len * 8ULL;
    int done_pad = 0, done_len = 0;

    while (!done_len) {
        size_t i;
        for (i = 0; i < 64; ++i) blk[i] = 0;
        if (pos < len) {
            size_t take = len - pos;
            if (take > 64) take = 64;
            for (i = 0; i < take; ++i) blk[i] = in[pos + i];
            pos += take;
            if (take < 64) {
                blk[take] = 0x80;
                done_pad = 1;
                if (take <= 55) {
                    for (i = 0; i < 8; ++i) blk[56 + i] = (uint8_t)(bitlen >> (56U - i * 8U));
                    done_len = 1;
                }
            }
        } else if (!done_pad) {
            blk[0] = 0x80;
            done_pad = 1;
            for (i = 0; i < 8; ++i) blk[56 + i] = (uint8_t)(bitlen >> (56U - i * 8U));
            done_len = 1;
        } else {
            for (i = 0; i < 8; ++i) blk[56 + i] = (uint8_t)(bitlen >> (56U - i * 8U));
            done_len = 1;
        }
        uint32_t w[64];
        for (i = 0; i < 16; ++i)
            w[i] = ((uint32_t)blk[i*4]<<24)|((uint32_t)blk[i*4+1]<<16)|((uint32_t)blk[i*4+2]<<8)|blk[i*4+3];
        for (i = 16; i < 64; ++i) {
            uint32_t s0 = rotr32_u(w[i-15],7) ^ rotr32_u(w[i-15],18) ^ (w[i-15]>>3);
            uint32_t s1 = rotr32_u(w[i-2],17) ^ rotr32_u(w[i-2],19) ^ (w[i-2]>>10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
        for (i = 0; i < 64; ++i) {
            uint32_t S1 = rotr32_u(e,6)^rotr32_u(e,11)^rotr32_u(e,25);
            uint32_t ch = (e&f)^((~e)&g);
            uint32_t t1 = hh + S1 + ch + k[i] + w[i];
            uint32_t S0 = rotr32_u(a,2)^rotr32_u(a,13)^rotr32_u(a,22);
            uint32_t maj = (a&b)^(a&c)^(b&c);
            uint32_t t2 = S0 + maj;
            hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
    }
    for (size_t i = 0; i < 8; ++i) {
        out[i*4]   = (uint8_t)(h[i]>>24);
        out[i*4+1] = (uint8_t)(h[i]>>16);
        out[i*4+2] = (uint8_t)(h[i]>>8);
        out[i*4+3] = (uint8_t)(h[i]);
    }
}

/* V96: bounded, fixed-identity RAM upload over the existing ACM command link. */
#define V116_MODULE_BYTES 53872U
#define V116_CHUNK_BYTES 96U
static uint8_t v116_module[V116_MODULE_BYTES];
static size_t v116_received;
static int v116_committed;
static const uint8_t v116_expected_sha[32] = { 0x50, 0x5a, 0xce, 0x44, 0x14, 0x49, 0x76, 0x78, 0x4b, 0xa4, 0x6f, 0x93, 0x84, 0x53, 0x35, 0x67, 0x38, 0xe4, 0x55, 0x8f, 0x50, 0x9f, 0x7b, 0x08, 0x92, 0xc5, 0x0d, 0xf0, 0x5f, 0x72, 0x55, 0x6b };

static int v116_hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void v116_upload_chunk(int fd, const char *hex)
{
    size_t n = slen(hex);
    if (v116_committed || !n || (n & 1U) || n > V116_CHUNK_BYTES * 2U ||
        v116_received + n / 2U > V116_MODULE_BYTES) {
        wputs(fd, "UPLOAD_REJECT length/state\r\n");
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        if (v116_hex_digit(hex[i]) < 0) {
            wputs(fd, "UPLOAD_REJECT hex\r\n");
            return;
        }
    }
    for (size_t i = 0; i < n / 2U; ++i)
        v116_module[v116_received + i] =
            (uint8_t)((v116_hex_digit(hex[i * 2U]) << 4) | v116_hex_digit(hex[i * 2U + 1U]));
    v116_received += n / 2U;
    wputs(fd, "UPLOAD_ACK "); wput_int(fd, (long)v116_received); wputs(fd, "\r\n");
}

static void v116_upload_commit(int fd)
{
    uint8_t digest[32];
    if (v116_committed || v116_received != V116_MODULE_BYTES) {
        wputs(fd, "UPLOAD_REJECT incomplete/state\r\n");
        return;
    }
    calc_sha256(v116_module, V116_MODULE_BYTES, digest);
    for (size_t i = 0; i < 32; ++i) {
        if (digest[i] != v116_expected_sha[i]) {
            wputs(fd, "UPLOAD_REJECT sha256\r\n");
            return;
        }
    }
    const char *path = "/v116_runtime_signed.ko";
    long out = sc4(SYS_openat, AT_FDCWD, (long)path, O_WRONLY | O_CREAT | O_EXCL, 0400);
    if (out < 0) {
        wputs(fd, "UPLOAD_REJECT open rc="); wput_int(fd, out); wputs(fd, "\r\n");
        return;
    }
    size_t off = 0;
    while (off < V116_MODULE_BYTES) {
        long n = sc3(SYS_write, out, (long)(v116_module + off), V116_MODULE_BYTES - off);
        if (n <= 0) break;
        off += (size_t)n;
    }
    sc1(SYS_close, out);
    if (off != V116_MODULE_BYTES) {
        wputs(fd, "UPLOAD_REJECT short_write "); wput_int(fd, (long)off); wputs(fd, "\r\n");
        return;
    }
    v116_committed = 1;
    wputs(fd, "UPLOAD_COMMITTED "); wput_int(fd, (long)off); wputs(fd, "\r\n");
}

static const char v116_rearm_path[] = "/sys/module/v116_runtime_signed/parameters/rearm";
static const char v116_stats_path[] = "/sys/module/v116_runtime_signed/parameters/stats";
static char v116_module_params[192];
static uint64_t v157_slide, v157_signed_va, v157_guard_lo, v157_guard_hi;
static int v157_slide_rc = -999;

static void v157_format_module_params(uint64_t signed_va)
{
    static const char prefix[] = "run=1 xnu_mair=0x0000044f00bb44ff xnu_tcr=0x00000022a51a251a xnu_ttbr1=0x80544d000 xnu_sctlr=0x34d4593d signed_va=0x";
    static const char hex[] = "0123456789abcdef";
    size_t n = sizeof(prefix) - 1;
    memcpy(v116_module_params, prefix, n);
    for (unsigned i = 0; i < 16; ++i)
        v116_module_params[n+i] = hex[(signed_va >> ((15U-i)*4U)) & 15U];
    v116_module_params[n+16] = 0;
}
static long v116_probe_pid;
static int v116_probe_consumed;
static int v116_loaded;
static long v116_rearm_fd = -1;
static volatile struct {
    uint64_t stage, sample, rearms, ticks, freq, mismatches;
    int64_t last_err;
} *v116_progress;
static volatile int v116_usr1_seen;

__attribute__((naked)) static void v116_sigreturn_tramp(void)
{
    __asm__ volatile("mov x8, #139\n svc #0\n");
}

static void v116_usr1_handler(int sig)
{
    if (sig == SIGUSR1_NUM) v116_usr1_seen = 1;
}

static void v116_sigill_handler(int sig)
{
    long n;
    if (sig != SIGILL_NUM || !v116_progress) sc1(SYS_exit, 90);
    v116_progress->rearms++;
    if (v116_progress->rearms > 64) sc1(SYS_exit, 91);
    n = sc4(SYS_pwrite64, v116_rearm_fd, (long)"1", 1, 0);
    if (n != 1) {
        v116_progress->last_err = n;
        sc1(SYS_exit, 92);
    }
}

static int v116_signal_selftest(void)
{
    struct kernel_sigaction sa = {v116_usr1_handler, SA_RESTORER_FLAG,
                                  v116_sigreturn_tramp, 0};
    long rc = sc4(SYS_rt_sigaction, SIGUSR1_NUM, (long)&sa, 0, 8);
    if (rc != 0) return 0;
    rc = sc2(SYS_kill, sc1(SYS_getpid, 0), SIGUSR1_NUM);
    return rc == 0 && v116_usr1_seen == 1;
}

static void v116_load(int fd)
{
    if (!v116_committed || v116_loaded || v157_slide_rc) {
        wputs(fd, "V116_LOAD_REJECT state\r\n");
        return;
    }
    long mfd = sc4(SYS_openat, AT_FDCWD, (long)"/v116_runtime_signed.ko", O_RDONLY, 0);
    if (mfd < 0) {
        wputs(fd, "V116_LOAD_RC "); wput_int(fd, mfd); wputs(fd, "\r\n");
        return;
    }
    long rc = sc3(SYS_finit_module, mfd, (long)v116_module_params, 0);
    sc1(SYS_close, mfd);
    if (rc == 0) v116_loaded = 1;
    wputs(fd, "V116_LOAD_RC "); wput_int(fd, rc); wputs(fd, "\r\n");
}

static long v116_load_local(int fd)
{
    long rc;
    if (v157_slide_rc) rc = -22;
    else if (v116_loaded) rc = -16;
    else {
        long mfd = sc4(SYS_openat, AT_FDCWD,
            (long)"/lib/modules/v116_runtime_signed.ko", O_RDONLY, 0);
        if (mfd < 0) rc = mfd;
        else {
            rc = sc3(SYS_finit_module, mfd, (long)v116_module_params, 0);
            sc1(SYS_close, mfd);
            if (rc == 0) v116_loaded = 1;
        }
    }
    wputs(fd, "V157_V116_LOAD_LOCAL_RC "); wput_int(fd, rc); wputs(fd, "\r\n");
    return rc;
}

static long v116_rearm_call(void)
{
    long rfd = sc4(SYS_openat, AT_FDCWD, (long)v116_rearm_path, O_WRONLY, 0);
    if (rfd < 0) return rfd;
    long rc = sc4(SYS_pwrite64, rfd, (long)"1", 1, 0);
    sc1(SYS_close, rfd);
    return rc;
}

static void v116_rearm_once(int fd)
{
    long rc = v116_loaded ? v116_rearm_call() : -1;
    wputs(fd, "V116_REARM_ONCE rc="); wput_int(fd, rc); wputs(fd, "\r\n");
    dump_file(fd, v116_stats_path, 0);
}

static void v116_eret_smoke(int fd)
{
    int ok = 0, fail = 0;
    if (v116_loaded) {
        for (int i = 0; i < 5; ++i) {
            if (v116_rearm_call() == 1) ok++; else fail++;
        }
    } else fail = 5;
    wputs(fd, "V116_ERET_SMOKE ok="); wput_int(fd, ok);
    wputs(fd, " fail="); wput_int(fd, fail); wputs(fd, "\r\n");
    dump_file(fd, v116_stats_path, 0);
}

static void v116_wait_kpp(int fd)
{
    long rc = -1;
    int i = 0;
    if (v116_loaded) {
        uint64_t freq, now, start;
        __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
        __asm__ volatile("mrs %0, cntvct_el0" : "=r"(start));
        for (i = 1; i <= 20; ++i) {
            do { __asm__ volatile("mrs %0, cntvct_el0" : "=r"(now)); }
            while (now - start < (freq / 10U) * (uint64_t)i);
            rc = v116_rearm_call();
            wputs(fd, "V116_TICK iter="); wput_int(fd, i);
            wputs(fd, " rc="); wput_int(fd, rc); wputs(fd, "\r\n");
            if (rc != 1) break;
        }
    }
    wputs(fd, "V116_WAIT_KPP done_iter="); wput_int(fd, i);
    wputs(fd, " last_rc="); wput_int(fd, rc); wputs(fd, "\r\n");
    dump_file(fd, v116_stats_path, 0);
}

static void v116_fp_rearm(int fd)
{
    if (!v116_loaded || v116_probe_consumed) {
        wputs(fd, "V116_FP_REARM_REJECT state\r\n");
        return;
    }
    long shared = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE,
                      MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (shared < 0) {
        wputs(fd, "V116_FP_REARM_REJECT shared_map\r\n");
        return;
    }
    v116_progress = (void *)shared;
    v116_progress->stage = 0;
    v116_progress->sample = 0;
    v116_progress->rearms = 0;
    v116_progress->ticks = 0;
    v116_progress->freq = 0;
    v116_progress->mismatches = 0;
    v116_progress->last_err = 0;
    long pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid == 0) {
        struct kernel_sigaction sa = {v116_sigill_handler, SA_RESTORER_FLAG,
                                      v116_sigreturn_tramp, 0};
        v116_progress->stage = 1;
        v116_rearm_fd = sc4(SYS_openat, AT_FDCWD, (long)v116_rearm_path, O_WRONLY, 0);
        if (v116_rearm_fd < 0) sc1(SYS_exit, 94);
        if (sc4(SYS_rt_sigaction, SIGILL_NUM, (long)&sa, 0, 8) != 0)
            sc1(SYS_exit, 95);
        uint64_t freq, start, now;
        __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
        __asm__ volatile("mrs %0, cntvct_el0" : "=r"(start));
        v116_progress->freq = freq;
        v116_progress->stage = 2;
        for (uint64_t sample = 1; sample <= 500; ++sample) {
            do {
                __asm__ volatile("mrs %0, cntvct_el0" : "=r"(now));
            } while (now - start < (freq / 1000U) * sample);
            v116_progress->sample = sample;
            v116_progress->ticks = now - start;
            uint64_t pat = 0x3ff0000000000000ULL ^ (sample * 0x010101010101ULL);
            register uint64_t r0 __asm__("x0") = pat;
            register uint64_t r1 __asm__("x1") = 0;
            __asm__ volatile(
                ".word 0x9e670000\n"
                ".word 0x9e660001\n"
                : "+r"(r0), "=r"(r1) :: "memory");
            if (r1 != pat) {
                v116_progress->mismatches++;
                sc1(SYS_exit, 93);
            }
        }
        v116_progress->stage = 3;
        sc1(SYS_close, v116_rearm_fd);
        sc1(SYS_exit, 0);
        for (;;) { }
    }
    if (pid < 0) {
        sc2(SYS_munmap, shared, 4096);
        v116_progress = 0;
        wputs(fd, "V116_CLONE_RC "); wput_int(fd, pid); wputs(fd, "\r\n");
        return;
    }
    v116_probe_pid = pid;
    v116_probe_consumed = 1;
    wputs(fd, "V116_FP_REARM_SPAWN "); wput_int(fd, pid); wputs(fd, "\r\n");
}

static void v116_probe_status(int fd)
{
    if (!v116_probe_consumed || v116_probe_pid <= 0) {
        wputs(fd, "V116_FP_REARM_STATUS_UNAVAILABLE\r\n");
        return;
    }
    int status = 0;
    long waited = sc4(SYS_wait4, v116_probe_pid, (long)&status, WNOHANG, 0);
    if (waited == 0) wputs(fd, "V116_FP_REARM_RUNNING\r\n");
    else {
        wputs(fd, "V116_FP_REARM_WAIT "); wput_int(fd, waited);
        wputs(fd, " STATUS "); wput_int(fd, status); wputs(fd, "\r\n");
        v116_probe_pid = -1;
    }
    wputs(fd, "V116_PROGRESS stage="); wput_int(fd, (long)v116_progress->stage);
    wputs(fd, " sample="); wput_int(fd, (long)v116_progress->sample);
    wputs(fd, " rearms="); wput_int(fd, (long)v116_progress->rearms);
    wputs(fd, " ticks="); wput_int(fd, (long)v116_progress->ticks);
    wputs(fd, " freq="); wput_int(fd, (long)v116_progress->freq);
    wputs(fd, " mismatches="); wput_int(fd, (long)v116_progress->mismatches);
    wputs(fd, " last_err="); wput_int(fd, (long)v116_progress->last_err);
    wputs(fd, "\r\n");
}

static void wput_sha256(int fd, const uint8_t d[32])
{
    static const char hx[] = "0123456789abcdef";
    char buf[65];
    for (int i = 0; i < 32; ++i) {
        buf[i*2] = hx[d[i] >> 4];
        buf[i*2+1] = hx[d[i] & 0xf];
    }
    buf[64] = 0;
    wputs(fd, buf);
}

static int read_phys_4k(uint64_t pa, uint8_t out[4096])
{
    if (pa & 0xfffULL) return -1;
    int mfd = (int)sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDONLY, 0);
    if (mfd < 0) return mfd;
    long map = sc6(SYS_mmap, 0, 4096, PROT_READ, MAP_SHARED, mfd, (long)pa);
    sc1(SYS_close, mfd);
    if (map < 0 && map > -4096) return (int)map;
    const volatile uint64_t *src = (const volatile uint64_t *)map;
    uint64_t *dst = (uint64_t *)out;
    for (int i = 0; i < 512; ++i) dst[i] = src[i];
    sc2(SYS_munmap, map, 4096);
    return 0;
}

static int v157_restore_sleep_hook_page(int fd)
{
    static const uint8_t expected[32] = {
        0x6c,0x45,0x99,0x01,0xd4,0x3b,0x73,0xf8,0xd2,0x92,0xb2,0xd0,0xf5,0x4d,0x31,0x80,
        0x5e,0x78,0x8d,0x76,0xba,0xae,0xcf,0x29,0xa3,0x9f,0xff,0x97,0xf2,0x43,0xa1,0x5c};
    uint8_t page[4096], digest[32];
    int rc = read_phys_4k(0x803bab000ULL, page);
    if (rc) { wputs(fd, "V157_RESTORE_5AB000_PRE read_rc="); wput_int(fd, rc); wputs(fd, "\r\n"); return rc; }
    calc_sha256(page, sizeof(page), digest);
    wputs(fd, "V157_RESTORE_5AB000_PRE w0c="); wput_hex64(fd, ((uint32_t *)page)[3], 8);
    wputs(fd, " w10="); wput_hex64(fd, ((uint32_t *)page)[4], 8);
    wputs(fd, " w14="); wput_hex64(fd, ((uint32_t *)page)[5], 8);
    wputs(fd, " sha="); wput_sha256(fd, digest); wputs(fd, "\r\n");
    int mfd = (int)sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR, 0);
    if (mfd < 0) return mfd;
    long map = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0x803bab000ULL);
    if (map < 0 && map > -4096) { sc1(SYS_close, mfd); return (int)map; }
    volatile uint32_t *words = (volatile uint32_t *)map;
    words[3] = 0xf0000d3eU; words[4] = 0x910493deU; words[5] = 0x14000001U;
    __asm__ volatile("dsb sy; isb" ::: "memory");
    sc2(SYS_munmap, map, 4096); sc1(SYS_close, mfd);
    rc = read_phys_4k(0x803bab000ULL, page);
    if (rc) { wputs(fd, "V157_RESTORE_5AB000_POST read_rc="); wput_int(fd, rc); wputs(fd, "\r\n"); return rc; }
    calc_sha256(page, sizeof(page), digest);
    int match = 1;
    for (int i = 0; i < 32; ++i) if (digest[i] != expected[i]) match = 0;
    wputs(fd, "V157_RESTORE_5AB000_POST w0c="); wput_hex64(fd, ((uint32_t *)page)[3], 8);
    wputs(fd, " w10="); wput_hex64(fd, ((uint32_t *)page)[4], 8);
    wputs(fd, " w14="); wput_hex64(fd, ((uint32_t *)page)[5], 8);
    wputs(fd, " sha="); wput_sha256(fd, digest);
    wputs(fd, " match="); wput_int(fd, match);
    wputs(fd, " rc="); wput_int(fd, match ? 0 : -74); wputs(fd, "\r\n");
    return match ? 0 : -74;
}

/* Preserved XNU TTBR1 is a 3-level, 4 KiB-granule table. Return 1 for a
 * mapping, 0 for an absent entry, and a negative result on a read failure. */
static int v157_walk_ttbr1(uint64_t va, uint64_t *pa_out)
{
    static const unsigned shifts[3] = {30U, 21U, 12U};
    static const uint64_t masks[3] = {0xffULL, 0x1ffULL, 0x1ffULL};
    static const uint64_t offsets[3] = {0x3fffffffULL, 0x1fffffULL, 0xfffULL};
    uint64_t table = 0x80544d000ULL;
    uint8_t page[4096];
    for (unsigned level = 0; level < 3; ++level) {
        if (read_phys_4k(table, page)) return -1;
        uint64_t desc = ((const uint64_t *)page)[(va >> shifts[level]) & masks[level]];
        uint64_t type = desc & 3ULL;
        if ((level < 2 && type == 1) || (level == 2 && type == 3)) {
            *pa_out = (desc & 0x0000fffffffff000ULL & ~offsets[level]) |
                (va & offsets[level]);
            return 1;
        }
        if (type != 3 || level == 2) return 0;
        table = desc & 0x0000fffffffff000ULL;
        if (table < 0x800400000ULL || table >= 0x83d100000ULL) return -2;
    }
    return 0;
}

static void v157_check_xnu_frames(int fd, const char *tag)
{
    static const uint64_t frames[] = {
        0x803ba4000ULL, 0x803ba5000ULL, 0x803ba6000ULL, 0x803ba7000ULL};
    uint64_t pa6000 = 0;
    int walk_rc = v157_slide_rc ? v157_slide_rc :
        v157_walk_ttbr1(v157_signed_va + 0x7b8ULL, &pa6000);
    wputs(fd, "V157_FRAME_CHECK tag="); wputs(fd, tag);
    wputs(fd, " va_5a6000_pa="); wput_hex64(fd, pa6000, 10);
    wputs(fd, " rc="); wput_int(fd, walk_rc); wputs(fd, "\r\n");
    for (unsigned i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
        uint8_t page[4096], digest[32];
        int rc = read_phys_4k(frames[i], page);
        if (rc) {
            wputs(fd, "V157_PAGE_READ_FAIL tag="); wputs(fd, tag);
            wputs(fd, " pa="); wput_hex64(fd, frames[i], 10);
            wputs(fd, " rc="); wput_int(fd, rc); wputs(fd, "\r\n");
            continue;
        }
        calc_sha256(page, sizeof(page), digest);
        wputs(fd, "V157_PAGE_SHA tag="); wputs(fd, tag);
        wputs(fd, " pa="); wput_hex64(fd, frames[i], 10);
        wputs(fd, " sha="); wput_sha256(fd, digest); wputs(fd, "\r\n");
        if (frames[i] == 0x803ba6000ULL) {
            unsigned nn = 0, shown = 0;
            for (unsigned j = 0; j < 1024; ++j)
                if (((const uint32_t *)page)[j] != 0xd503201fU) ++nn;
            wputs(fd, nn ? "V157_5A6000_DIFF tag=" : "V157_5A6000_CLEAN tag=");
            wputs(fd, tag); wputs(fd, " nn="); wput_int(fd, nn);
            if (nn)
                for (unsigned j = 0; j < 1024 && shown < 8; ++j) {
                    uint32_t val = ((const uint32_t *)page)[j];
                    if (val == 0xd503201fU) continue;
                    wputs(fd, " off="); wput_hex64(fd, j * 4U, 3);
                    wputs(fd, " val="); wput_hex64(fd, val, 8);
                    ++shown;
                }
            wputs(fd, "\r\n");
        }
    }
}

static int v157_discover_xnu_slide(int fd, uint64_t *slide_out,
    uint64_t *signed_va_out, uint64_t *guard_lo_out, uint64_t *guard_hi_out)
{
    static const uint32_t site_window[4] = {
        0xb5000a00U, 0xd2a00600U, 0xd5181040U, 0xf9422864U};
    uint8_t page[4096];
    uint64_t pa = 0, slide = 0;
    unsigned matches = 0;
    int rc = read_phys_4k(0x803ba5000ULL, page);
    if (rc) return rc;
    for (unsigned i = 0; i < 4; ++i)
        if (((const uint32_t *)(page + 0x840))[i] != site_window[i]) return -74;
    for (unsigned slot = 0; slot < 512; ++slot) {
        uint64_t candidate_slide = (uint64_t)slot * 0x200000ULL;
        uint64_t candidate_va = 0xfffffff0075a5848ULL + candidate_slide;
        rc = v157_walk_ttbr1(candidate_va, &pa);
        if (rc < 0) return rc;
        if (rc == 1 && pa == 0x803ba5848ULL) {
            ++matches;
            slide = candidate_slide;
        }
    }
    if (matches != 1) return -75;
    rc = v157_walk_ttbr1(0xffffffe000000180ULL, &pa);
    if (rc != 1 || pa != 0x803ba4180ULL) return -76;
    *slide_out = slide;
    *signed_va_out = 0xfffffff0075a5848ULL + slide;
    *guard_lo_out = 0xfffffff003e00000ULL + slide;
    *guard_hi_out = *guard_lo_out + 0x5800000ULL;
    wputs(fd, "V163_DYNAMIC_SLIDE slide="); wput_hex64(fd, slide, 8);
    wputs(fd, " signed_va="); wput_hex64(fd, *signed_va_out, 16);
    wputs(fd, " guard_lo="); wput_hex64(fd, *guard_lo_out, 16);
    wputs(fd, " guard_hi="); wput_hex64(fd, *guard_hi_out, 16);
    wputs(fd, " matches=1 rc=0\r\n");
    return 0;
}

static void do_sha4k(int fd, uint64_t pa)
{
    uint8_t page[4096], dig[32];
    int rc = read_phys_4k(pa, page);
    if (rc != 0) { wputs(fd, "sha4k ERR rc="); wput_int(fd, rc); wputs(fd, "\r\n"); return; }
    calc_sha256(page, 4096, dig);
    wputs(fd, "sha4k "); wput_hex64(fd, pa, 10); wputs(fd, " = "); wput_sha256(fd, dig); wputs(fd, "\r\n");
}

static void do_walk_va(int fd, uint64_t ttbr_pa, uint64_t va)
{
    static const unsigned shifts[3] = {30U, 21U, 12U};
    static const uint64_t masks[3] = {0xffULL, 0x1ffULL, 0x1ffULL};
    static const uint64_t offs[3] = {0x3fffffffULL, 0x1fffffULL, 0xfffULL};
    uint64_t tbl = ttbr_pa & 0x0000fffffffff000ULL;
    wputs(fd, "walk ttbr="); wput_hex64(fd, tbl, 10); wputs(fd, " va="); wput_hex64(fd, va, 16); wputs(fd, "\r\n");
    for (unsigned lvl = 0; lvl < 3U; ++lvl) {
        uint8_t page[4096];
        if (read_phys_4k(tbl, page) != 0) { wputs(fd, "  read fail\r\n"); return; }
        uint64_t idx = (va >> shifts[lvl]) & masks[lvl];
        uint64_t desc = ((const uint64_t *)page)[idx];
        uint64_t type = desc & 3ULL;
        wputs(fd, "  L"); wput_int(fd, (long)(lvl + 1));
        wputs(fd, " tbl="); wput_hex64(fd, tbl, 10);
        wputs(fd, " idx="); wput_hex64(fd, idx, 3);
        wputs(fd, " desc="); wput_hex64(fd, desc, 16);
        wputs(fd, " type="); wput_int(fd, (long)type);
        wputs(fd, "\r\n");
        if ((lvl < 2U && type == 1U) || (lvl == 2U && type == 3U)) {
            uint64_t pa = (desc & 0x0000fffffffff000ULL & ~offs[lvl]) | (va & offs[lvl]);
            wputs(fd, "  => MAPPED PA="); wput_hex64(fd, pa, 10); wputs(fd, "\r\n");
            return;
        }
        if (lvl == 2U || type != 3U) {
            wputs(fd, "  => UNMAPPED/INVALID\r\n");
            return;
        }
        tbl = desc & 0x0000fffffffff000ULL;
    }
}

/* V113: read-only, bounded audit of the pinned XNU TTBR1 tree.  Endpoints
 * below are exclusive; the span caps and page-read cap are reported. */
#define V113_RAM_LO 0x800400000ULL
#define V113_RAM_HI 0x83d200000ULL
#define V113_SPAN_CAP 64U
#define V113_NEAR_CAP 32U
#define V113_READ_CAP 8192U
struct v113_span { uint64_t pa0, pa1, va0, va1; };
struct v113_spans { struct v113_span a[V113_SPAN_CAP]; unsigned n, omitted, total; };
static struct v113_spans v113_tbl, v113_exec, v113_ro, v113_near;
static uint64_t v113_tbl_min, v113_tbl_max, v113_exec_min, v113_exec_max;
static uint64_t v113_ro_min, v113_ro_max;
static unsigned v113_reads, v113_read_fail, v113_invalid;
static unsigned v113_l1_outside, v113_l2_outside, v113_l3_outside;

static int v113_in_ram(uint64_t pa, uint64_t size)
{
    return pa >= V113_RAM_LO && pa < V113_RAM_HI && size <= V113_RAM_HI - pa;
}

static int v113_read_table(uint64_t pa, uint8_t page[4096])
{
    if (!v113_in_ram(pa, 4096) || (pa & 4095)) { v113_invalid++; return -1; }
    if (v113_reads >= V113_READ_CAP) { v113_invalid++; return -1; }
    v113_reads++;
    if (read_phys_4k(pa, page)) { v113_read_fail++; return -1; }
    return 0;
}

static void v113_minmax(uint64_t *min, uint64_t *max, uint64_t lo, uint64_t hi)
{
    if (lo < *min) *min = lo;
    if (hi > *max) *max = hi;
}

static void v113_add(struct v113_spans *s, unsigned cap,
                     uint64_t pa0, uint64_t pa1, uint64_t va0)
{
    if (pa0 >= pa1) return;
    uint64_t va1 = va0 + (pa1 - pa0);
    if (s->n && s->a[s->n-1].pa1 == pa0 && s->a[s->n-1].va1 == va0) {
        s->a[s->n-1].pa1 = pa1; s->a[s->n-1].va1 = va1; return;
    }
    s->total++;
    if (s->n >= cap) { s->omitted++; return; }
    s->a[s->n++] = (struct v113_span){pa0, pa1, va0, va1};
}

static int v111_pa_preserved(uint64_t pa)
{
    return (pa >= 0x800600000ULL && pa < 0x805428000ULL) ||
           (pa >= 0x805444000ULL && pa < 0x805800000ULL) ||
           (pa >= 0x83d1f0000ULL && pa < 0x83d1f2000ULL);
}

static void v113_outside(struct v113_spans *s, uint64_t pa, uint64_t va, uint64_t size)
{
    static const uint64_t allowed[2][2] = {
        {0x800600000ULL, 0x805428000ULL},
        {0x805444000ULL, 0x805800000ULL},
    };
    uint64_t cur = pa, end = pa + size;
    for (unsigned i = 0; i < 2 && cur < end; ++i) {
        if (cur < allowed[i][0]) {
            uint64_t hi = end < allowed[i][0] ? end : allowed[i][0];
            v113_add(s, V113_SPAN_CAP, cur, hi, va + (cur - pa)); cur = hi;
        }
        if (cur < allowed[i][1] && end > allowed[i][0])
            cur = end < allowed[i][1] ? end : allowed[i][1];
    }
    if (cur < end) v113_add(s, V113_SPAN_CAP, cur, end, va + (cur - pa));
}

static void v113_table_page(uint64_t pa)
{
    v113_minmax(&v113_tbl_min, &v113_tbl_max, pa, pa + 4096);
    v113_outside(&v113_tbl, pa, pa, 4096);
}

static void v113_mapping(uint64_t pa, uint64_t va, uint64_t size, uint64_t desc)
{
    if (!v113_in_ram(pa, size)) return;
    if (!(desc & (1ULL << 53))) {
        v113_minmax(&v113_exec_min, &v113_exec_max, pa, pa + size);
        v113_outside(&v113_exec, pa, va, size);
    }
    if (((desc >> 6) & 3ULL) == 2ULL) {
        v113_minmax(&v113_ro_min, &v113_ro_max, pa, pa + size);
        v113_outside(&v113_ro, pa, va, size);
    }
    const uint64_t near0 = 0xfffffff000000000ULL, near1 = 0xfffffff004000000ULL;
    if (va < near1 && va + size > near0) {
        uint64_t start = va < near0 ? near0 : va;
        uint64_t end = va + size > near1 ? near1 : va + size;
        v113_add(&v113_near, V113_NEAR_CAP, pa + (start - va),
                 pa + (end - va), start);
    }
}

static void do_ttbr1_audit(int fd)
{
    uint8_t l1_page[4096], l2_page[4096], l3_page[4096];
    unsigned inv_desc = 0;
    v113_tbl.n = v113_tbl.omitted = v113_tbl.total = 0;
    v113_exec.n = v113_exec.omitted = v113_exec.total = 0;
    v113_ro.n = v113_ro.omitted = v113_ro.total = 0;
    v113_near.n = v113_near.omitted = v113_near.total = 0;
    v113_tbl_min = v113_exec_min = v113_ro_min = UINT64_MAX;
    v113_tbl_max = v113_exec_max = v113_ro_max = 0;
    v113_reads = v113_read_fail = v113_invalid = 0;
    v113_l1_outside = v113_l2_outside = v113_l3_outside = 0;
    wputs(fd, "TTBR1_AUDIT root=0x080544d000 ram=[0x0800400000,0x083d200000)\r\n");
    if (v113_read_table(0x80544d000ULL, l1_page)) goto done;
    for (unsigned l1 = 0; l1 < 256 && v113_reads < V113_READ_CAP; ++l1) {
        uint64_t d1 = ((uint64_t *)l1_page)[l1], l2pa = d1 & 0x0000fffffffff000ULL;
        if ((d1 & 3ULL) == 1ULL || (d1 & 3ULL) == 2ULL) inv_desc++;
        if ((d1 & 3ULL) != 3ULL || !v113_in_ram(l2pa, 4096)) continue;
        if (l2pa < 0x800600000ULL || l2pa >= 0x805800000ULL) v113_l1_outside++;
        v113_table_page(l2pa);
        if (v113_read_table(l2pa, l2_page)) continue;
        uint64_t va1 = 0xffffffc000000000ULL | ((uint64_t)l1 << 30);
        for (unsigned l2 = 0; l2 < 512 && v113_reads < V113_READ_CAP; ++l2) {
            uint64_t d2 = ((uint64_t *)l2_page)[l2];
            if ((d2 & 3ULL) == 2ULL) inv_desc++;
            uint64_t va2 = va1 | ((uint64_t)l2 << 21);
            if ((d2 & 3ULL) == 1ULL) {
                uint64_t pa = d2 & 0x0000ffffffe00000ULL;
                if (pa < 0x800600000ULL || pa >= 0x805800000ULL) v113_l2_outside++;
                v113_mapping(pa, va2, 0x200000, d2);
            } else if ((d2 & 3ULL) == 3ULL) {
                uint64_t l3pa = d2 & 0x0000fffffffff000ULL;
                if (!v113_in_ram(l3pa, 4096)) { v113_invalid++; continue; }
                if (!v111_pa_preserved(l3pa)) v113_l3_outside++;
                v113_table_page(l3pa);
                if (v113_read_table(l3pa, l3_page)) continue;
                for (unsigned l3 = 0; l3 < 512; ++l3) {
                    uint64_t d3 = ((uint64_t *)l3_page)[l3];
                    if ((d3 & 3ULL) == 1ULL || (d3 & 3ULL) == 2ULL) inv_desc++;
                    if ((d3 & 3ULL) == 3ULL)
                        v113_mapping(d3 & 0x0000fffffffff000ULL,
                                     va2 | ((uint64_t)l3 << 12), 4096, d3);
                }
            }
        }
    }
done:
    wputs(fd, "TTBR1_AUDIT_SUMMARY reads="); wput_int(fd, v113_reads);
    wputs(fd, " read_fail="); wput_int(fd, v113_read_fail);
    wputs(fd, " l1_outside="); wput_int(fd, v113_l1_outside);
    wputs(fd, " l2_outside="); wput_int(fd, v113_l2_outside);
    wputs(fd, " l3_outside="); wput_int(fd, v113_l3_outside);
    wputs(fd, " exec_outside="); wput_int(fd, v113_exec.total);
    wputs(fd, " ro_outside="); wput_int(fd, v113_ro.total);
    wputs(fd, " inv_desc="); wput_int(fd, inv_desc); wputs(fd, "\r\n");
    wputs(fd, "TTBR1_AUDIT_MINMAX tbl_min_pa="); wput_hex64(fd, v113_tbl_min, 10);
    wputs(fd, " tbl_max_pa="); wput_hex64(fd, v113_tbl_max, 10);
    wputs(fd, " exec_min_pa="); wput_hex64(fd, v113_exec_min, 10);
    wputs(fd, " exec_max_pa="); wput_hex64(fd, v113_exec_max, 10);
    wputs(fd, " ro_min_pa="); wput_hex64(fd, v113_ro_min, 10);
    wputs(fd, " ro_max_pa="); wput_hex64(fd, v113_ro_max, 10); wputs(fd, "\r\n");
    for (unsigned i = 0; i < v113_tbl.n && i < 8; ++i) {
        wputs(fd, "TTBR1_L3_SAMPLE pa="); wput_hex64(fd, v113_tbl.a[i].pa0, 10);
        wputs(fd, "\r\n");
    }
    for (unsigned i = 0; i < v113_ro.n && i < 8; ++i) {
        wputs(fd, "TTBR1_RO_SAMPLE pa="); wput_hex64(fd, v113_ro.a[i].pa0, 10);
        wputs(fd, " va="); wput_hex64(fd, v113_ro.a[i].va0, 16);
        wputs(fd, "\r\n");
    }
    for (unsigned i = 0; i < v113_exec.n && i < 8; ++i) {
        wputs(fd, "TTBR1_EXEC_SAMPLE pa="); wput_hex64(fd, v113_exec.a[i].pa0, 10);
        wputs(fd, " va="); wput_hex64(fd, v113_exec.a[i].va0, 16);
        wputs(fd, "\r\n");
    }
    wputs(fd, "TTBR1_AUDIT_END\r\n");
}

#define V163_DUMMY_L3_PA   0x83d1f0000ULL
#define V163_DUMMY_DATA_PA 0x83d1f1000ULL
#define V163_DUMMY_L2_DESC 0x83d1f0003ULL
#define V163_DUMMY_L3_DESC 0x006000083d1f1703ULL

static int do_ttbr1_prune_dyn(int fd)
{
    uint8_t root[4096];
    unsigned pruned_l2 = 0, skipped_guard = 0, l1_outside = 0, verify_err = 0;
    int rc = 0;
    if (v157_slide_rc) { rc = -22; goto out; }
    if (read_phys_4k(0x80544d000ULL, root)) { rc = -1; goto out; }
    int mfd = (int)sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDWR, 0);
    if (mfd < 0) { rc = mfd; goto out; }
    long dummy_map = sc6(SYS_mmap, 0, 8192, PROT_READ | PROT_WRITE,
                         MAP_SHARED, mfd, (long)V163_DUMMY_L3_PA);
    if (dummy_map < 0 && dummy_map > -4096) {
        rc = (int)dummy_map;
        sc1(SYS_close, mfd);
        goto out;
    }
    volatile uint64_t *dummy_l3 = (volatile uint64_t *)dummy_map;
    volatile uint64_t *dummy_data = dummy_l3 + 512;
    for (unsigned i = 0; i < 512; ++i) dummy_data[i] = 0ULL;
    for (unsigned i = 0; i < 512; ++i) dummy_l3[i] = V163_DUMMY_L3_DESC;
    __asm__ volatile("dsb sy" ::: "memory");
    if (dummy_data[0] != 0ULL || dummy_data[511] != 0ULL ||
        dummy_l3[0] != V163_DUMMY_L3_DESC ||
        dummy_l3[511] != V163_DUMMY_L3_DESC) {
        verify_err++;
        rc = -2;
    }
    sc2(SYS_munmap, dummy_map, 8192);
    if (rc) { sc1(SYS_close, mfd); goto out; }
    for (unsigned l1 = 0; l1 < 256; ++l1) {
        uint64_t d1 = ((const uint64_t *)root)[l1];
        if ((d1 & 3ULL) != 3ULL) continue;
        uint64_t l2pa = d1 & 0x0000fffffffff000ULL;
        if (l2pa < 0x800600000ULL || l2pa >= 0x805800000ULL) {
            l1_outside++; continue;
        }
        long map = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE,
                       MAP_SHARED, mfd, (long)l2pa);
        if (map < 0 && map > -4096) { rc = (int)map; break; }
        volatile uint64_t *l2_map = (volatile uint64_t *)map;
        for (unsigned l2 = 0; l2 < 512; ++l2) {
            uint64_t desc = l2_map[l2];
            if ((desc & 3ULL) != 3ULL) continue;
            uint64_t l3pa = desc & 0x0000fffffffff000ULL;
            if (v111_pa_preserved(l3pa)) continue;
            uint64_t va = 0xffffffc000000000ULL |
                ((uint64_t)l1 << 30) | ((uint64_t)l2 << 21);
            if ((va >= 0xffffffe000000000ULL && va < 0xffffffe000200000ULL) ||
                (va >= v157_guard_lo && va < v157_guard_hi)) {
                skipped_guard++; continue;
            }
            l2_map[l2] = V163_DUMMY_L2_DESC;
            __asm__ volatile("dsb sy" ::: "memory");
            if (l2_map[l2] != V163_DUMMY_L2_DESC) { verify_err++; rc = -2; }
            else pruned_l2++;
        }
        sc2(SYS_munmap, map, 4096);
        if (rc) break;
    }
    sc1(SYS_close, mfd);
out:
    wputs(fd, "TTBR1_PRUNE_DYN pruned_l2="); wput_int(fd, pruned_l2);
    wputs(fd, " skipped_guard="); wput_int(fd, skipped_guard);
    wputs(fd, " l1_outside="); wput_int(fd, l1_outside);
    wputs(fd, " verify_err="); wput_int(fd, verify_err);
    wputs(fd, " dummy_l3=0x083d1f0000");
    wputs(fd, " rc="); wput_int(fd, rc); wputs(fd, "\r\n");
    wputs(fd, "TTBR1_STATIC_GUARD lo="); wput_hex64(fd, v157_guard_lo, 16);
    wputs(fd, " hi="); wput_hex64(fd, v157_guard_hi, 16); wputs(fd, "\r\n");
    return rc;
}

static void do_el1snap(int fd)
{
    int mfd = (int)sc4(SYS_openat, AT_FDCWD, (long)"/dev/mem", O_RDONLY, 0);
    if (mfd < 0) { wputs(fd, "v55snap: open /dev/mem rc="); wput_int(fd, mfd); wputs(fd, "\r\n"); return; }
    uint64_t found_pa = 0;
    struct v43_el1_snapshot snap;
    const uint64_t chunk = 0x100000ULL; /* 1 MiB */
    for (uint64_t base = 0x800400000ULL; base < 0x83d100000ULL; base += chunk) {
        long map = sc6(SYS_mmap, 0, (long)chunk, PROT_READ, MAP_SHARED, mfd, (long)base);
        if (map < 0 && map > -4096) continue;
        const volatile uint8_t *p = (const volatile uint8_t *)map;
        for (uint64_t off = 0; off < chunk; off += 4096ULL) {
            const volatile uint64_t *q = (const volatile uint64_t *)(p + off);
            if (q[0] == V43_SNAP_MAGIC0 && q[1] == V43_SNAP_MAGIC1) {
                uint8_t *dst = (uint8_t *)&snap;
                for (size_t i = 0; i < sizeof(snap); ++i) dst[i] = p[off + i];
                found_pa = base + off;
                break;
            }
        }
        sc2(SYS_munmap, map, (long)chunk);
        if (found_pa) break;
    }
    sc1(SYS_close, mfd);
    if (!found_pa) {
        wputs(fd, "v55snap: NOT FOUND in 0x800400000..0x83d100000\r\n");
        return;
    }
    uint8_t calc[32];
    calc_sha256(&snap, __builtin_offsetof(struct v43_el1_snapshot, snap_sha256), calc);
    int sha_ok = 1;
    for (int i = 0; i < 32; ++i) if (calc[i] != snap.snap_sha256[i]) sha_ok = 0;

    wputs(fd, "V55_SNAP_FOUND pa="); wput_hex64(fd, found_pa, 10);
    wputs(fd, " target_pa="); wput_hex64(fd, snap.target_pa, 10);
    wputs(fd, " snap_sha_ok="); wput_int(fd, sha_ok); wputs(fd, "\r\n");
    wputs(fd, "  MAIR_EL1  = "); wput_hex64(fd, snap.mair_el1, 16); wputs(fd, "\r\n");
    wputs(fd, "  TCR_EL1   = "); wput_hex64(fd, snap.tcr_el1, 16); wputs(fd, "\r\n");
    wputs(fd, "  TTBR0_EL1 = "); wput_hex64(fd, snap.ttbr0_el1, 16); wputs(fd, "\r\n");
    wputs(fd, "  TTBR1_EL1 = "); wput_hex64(fd, snap.ttbr1_el1, 16); wputs(fd, "\r\n");
    wputs(fd, "  VBAR_EL1  = "); wput_hex64(fd, snap.vbar_el1, 16); wputs(fd, "\r\n");
    wputs(fd, "  SCTLR_EL1 = "); wput_hex64(fd, snap.sctlr_el1, 16); wputs(fd, "\r\n");
    wputs(fd, "  CurrentEL = "); wput_hex64(fd, snap.current_el, 16);
    wputs(fd, " marker="); wput_hex64(fd, snap.marker, 16); wputs(fd, "\r\n");
    wputs(fd, "  ttbr1_pa  = "); wput_hex64(fd, snap.ttbr1_pa, 10);
    wputs(fd, " nonzero="); wput_int(fd, snap.ttbr1_nonzero_count); wputs(fd, "\r\n");
    wputs(fd, "  pre_ttbr1_sha256  = "); wput_sha256(fd, snap.ttbr1_root_sha256); wputs(fd, "\r\n");

    uint8_t live_page[4096], live_dig[32];
    int rc = read_phys_4k(snap.ttbr1_pa, live_page);
    if (rc != 0) {
        wputs(fd, "  live_ttbr1_read ERR rc="); wput_int(fd, rc); wputs(fd, "\r\n");
        return;
    }
    calc_sha256(live_page, 4096, live_dig);
    int root_same = 1;
    for (int i = 0; i < 32; ++i) if (live_dig[i] != snap.ttbr1_root_sha256[i]) root_same = 0;
    wputs(fd, "  live_ttbr1_sha256 = "); wput_sha256(fd, live_dig);
    wputs(fd, " EXACT_MATCH="); wputs(fd, root_same ? "YES\r\n" : "NO\r\n");

    const uint64_t *live_u64 = (const uint64_t *)live_page;
    uint32_t pairs = snap.ttbr1_nonzero_count;
    if (pairs > V43_TTBR1_PAIR_CAP) pairs = V43_TTBR1_PAIR_CAP;
    uint32_t matched = 0, changed = 0;
    for (uint32_t i = 0; i < pairs; ++i) {
        uint64_t idx = snap.ttbr1_entries[i * 2U];
        uint64_t pre = snap.ttbr1_entries[i * 2U + 1U];
        uint64_t cur = (idx < 512U) ? live_u64[idx] : 0;
        if (pre == cur) ++matched; else ++changed;
        if (i < 16U || pre != cur) {
            wputs(fd, "  L1["); wput_hex64(fd, idx, 3);
            wputs(fd, "] pre="); wput_hex64(fd, pre, 16);
            wputs(fd, " live="); wput_hex64(fd, cur, 16);
            wputs(fd, (pre == cur) ? " OK\r\n" : " DIFF\r\n");
        }
    }
    wputs(fd, "  L1_COMPARE matched="); wput_int(fd, matched);
    wputs(fd, " changed="); wput_int(fd, changed); wputs(fd, "\r\n");
    do_walk_va(fd, snap.ttbr1_pa, snap.vbar_el1);
}

extern void v109_fp_neon_step(uint64_t iter, uint64_t out[3]);
static const char v116_slice_begin_path[] = "/sys/module/v116_runtime_signed/parameters/slice_begin";
static const char v116_slice_end_path[] = "/sys/module/v116_runtime_signed/parameters/slice_end";

struct v116_work_progress {
    uint64_t slices, fp_iters, mismatches, elapsed_ticks, freq;
    int64_t last_err;
};

static uint64_t v116_ticks(void)
{
    uint64_t now;
    __asm__ volatile("mrs %0, cntvct_el0" : "=r"(now));
    return now;
}

static uint64_t v116_frequency(void)
{
    uint64_t freq;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    return freq;
}

static long v116_slice_write(const char *path)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)path, O_WRONLY, 0);
    if (fd < 0) return fd;
    long rc = sc4(SYS_pwrite64, fd, (long)"1", 1, 0);
    sc1(SYS_close, fd);
    return rc;
}

static int v116_verified_step(uint64_t iter)
{
    uint64_t out[3];
    uint64_t x5 = 0x1122334455667788ULL ^
                  (iter * 0x0101010101010101ULL);
    uint64_t x6 = 0x8877665544332211ULL + iter;
    v109_fp_neon_step(iter, out);
    return out[0] == (((iter & 0xfffULL) + 3ULL) * 2ULL) &&
           out[1] == ((x5 + x6) ^ x5) &&
           out[2] == ((x6 + x6) ^ x6);
}

static struct v116_work_progress *v116_shared_progress(void)
{
    long addr = sc6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE,
                    MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (addr < 0 && addr > -4096) return 0;
    struct v116_work_progress *p = (struct v116_work_progress *)addr;
    p->slices = p->fp_iters = p->mismatches = p->elapsed_ticks = 0;
    p->freq = 0;
    p->last_err = 0;
    return p;
}

static long v116_slice_begin_retry(void)
{
    for (int retry = 0; retry <= 8; ++retry) {
        long rc = v116_slice_write(v116_slice_begin_path);
        if (rc == 1 || (rc != -16 && rc != -11) || retry == 8) return rc;
        struct timespec ts = {0, 100000};
        sc2(SYS_nanosleep, (long)&ts, 0);
    }
    return -16;
}

static void v116_tock_proof(int fd)
{
    struct v116_work_progress *p = v116_shared_progress();
    if (!v116_loaded || !p) { wputs(fd, "V116_TOCK_PROOF_ERROR state\r\n"); return; }
    long pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid == 0) {
        uint64_t mask = 1ULL;
        if (sc3(SYS_sched_setaffinity, 0, sizeof(mask), (long)&mask) != 0) sc1(SYS_exit, 96);
        long rc = v116_slice_begin_retry();
        if (rc != 1) { p->last_err = rc; sc1(SYS_exit, 91); }
        for (uint64_t i = 0; i < 1000; ++i) {
            if (!v116_verified_step(i)) { p->mismatches++; sc1(SYS_exit, 93); }
            p->fp_iters++;
        }
        rc = v116_slice_write(v116_slice_end_path);
        if (rc != 1) { p->last_err = rc; sc1(SYS_exit, 92); }
        sc1(SYS_exit, 0);
    }
    if (pid < 0) { wputs(fd, "V116_TOCK_PROOF_ERROR clone\r\n"); return; }
    int fp_status = -1, post_status = -1;
    if (sc4(SYS_wait4, pid, (long)&fp_status, 0, 0) != pid) fp_status = -1;
    if (fp_status != 0) (void)v116_slice_write(v116_slice_end_path);
    if (fp_status == 0) {
        pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
        if (pid == 0) {
        uint64_t mask = 1ULL;
        if (sc3(SYS_sched_setaffinity, 0, sizeof(mask), (long)&mask) != 0) sc1(SYS_exit, 96);
            long rc = v116_slice_begin_retry();
            if (rc != 1) sc1(SYS_exit, 91);
            rc = v116_slice_write(v116_slice_end_path);
            if (rc != 1) sc1(SYS_exit, 92);
            __asm__ volatile(".word 0x9e670000" ::: "memory");
            sc1(SYS_exit, 94);
        }
        if (pid > 0) {
            if (sc4(SYS_wait4, pid, (long)&post_status, 0, 0) != pid) post_status = -1;
            if (post_status != 0) (void)v116_slice_write(v116_slice_end_path);
            if (post_status >= 0 && (post_status & 0x7f)) post_status &= 0x7f;
            else if (post_status >= 0) post_status >>= 8;
        }
    }
    wputs(fd, "V116_TOCK_PROOF fp_wait_status="); wput_int(fd, fp_status);
    wputs(fd, " fp_iters="); wput_int(fd, (long)p->fp_iters);
    wputs(fd, " fp_mismatches="); wput_int(fd, (long)p->mismatches);
    wputs(fd, " post_tock_wait_status="); wput_int(fd, post_status);
    wputs(fd, "\r\n");
    dump_file(fd, v116_stats_path, 0);
    sc2(SYS_munmap, (long)p, 4096);
}

static void v116_fp_sustained(int fd, uint64_t ms)
{
    if (ms < 100) ms = 100;
    if (ms > 10000) ms = 10000;
    struct v116_work_progress *p = v116_shared_progress();
    if (!v116_loaded || !p) { wputs(fd, "V116_FP_SUSTAINED_ERROR state\r\n"); return; }
    long pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid == 0) {
        uint64_t mask = 1ULL;
        if (sc3(SYS_sched_setaffinity, 0, sizeof(mask), (long)&mask) != 0) sc1(SYS_exit, 96);
        uint64_t freq = v116_frequency(), start = v116_ticks();
        p->freq = freq;
        if (!freq) sc1(SYS_exit, 95);
        while (v116_ticks() - start < (freq * ms) / 1000ULL) {
            long rc = v116_slice_begin_retry();
            if (rc != 1) { p->last_err = rc; sc1(SYS_exit, 91); }
            uint64_t slice_start = v116_ticks();
            do {
                uint64_t iter = p->fp_iters;
                if (!v116_verified_step(iter)) { p->mismatches++; sc1(SYS_exit, 93); }
                p->fp_iters = iter + 1;
            } while (v116_ticks() - slice_start < freq / 500ULL);
            rc = v116_slice_write(v116_slice_end_path);
            if (rc != 1) { p->last_err = rc; sc1(SYS_exit, 92); }
            p->slices++;
            struct timespec ts = {0, 2000000};
            sc2(SYS_nanosleep, (long)&ts, 0);
        }
        p->elapsed_ticks = v116_ticks() - start;
        sc1(SYS_exit, 0);
    }
    if (pid < 0) { wputs(fd, "V116_FP_SUSTAINED_ERROR clone\r\n"); return; }
    int status = -1;
    if (sc4(SYS_wait4, pid, (long)&status, 0, 0) != pid) status = -1;
    if (status != 0) (void)v116_slice_write(v116_slice_end_path);
    wputs(fd, "V116_FP_SUSTAINED target_ms="); wput_int(fd, (long)ms);
    wputs(fd, " elapsed_ms="); wput_int(fd, p->freq ? (long)(p->elapsed_ticks * 1000ULL / p->freq) : -1);
    wputs(fd, " slices="); wput_int(fd, (long)p->slices);
    wputs(fd, " fp_iters="); wput_int(fd, (long)p->fp_iters);
    wputs(fd, " mismatches="); wput_int(fd, (long)p->mismatches);
    wputs(fd, " last_err="); wput_int(fd, (long)p->last_err);
    wputs(fd, " status="); wput_int(fd, status);
    wputs(fd, "\r\n");
    dump_file(fd, v116_stats_path, 0);
    sc2(SYS_munmap, (long)p, 4096);
}

static void decimal_buf(char *buf, uint64_t value)
{
    char tmp[24];
    unsigned n = 0, i = 0;
    if (!value) { buf[0] = '0'; buf[1] = 0; return; }
    while (value && n < sizeof(tmp)) {
        tmp[n++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (n) buf[i++] = tmp[--n];
    buf[i] = 0;
}

/* Drain every child pipe while both children run; keep the executable unchanged. */
static void run_v116_exec(int out, int busybox, uint64_t target_ms, unsigned procs)
{
    static const char awk_cmd[] =
        "echo BB_SH_OK; awk 'BEGIN { s=0; for(i=1;i<=200000;i++) s += 1.0/i; printf \"BB_AWK_SUM=%.6f\\n\", s }'";
    long pids[2] = {-1, -1};
    long readers[2] = {-1, -1};
    int statuses[2] = {-1, -1};
    int eof[2] = {0, 0};
    uint64_t freq = v116_frequency(), start = v116_ticks();
    unsigned count = busybox ? 1U : procs;
    unsigned i;

    for (i = 0; i < count; ++i) {
        int pipefd[2] = {-1, -1};
        long pid;
        if (sc2(SYS_pipe2, (long)pipefd, 0) < 0) break;
        pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
        if (pid == 0) {
            uint64_t mask = 1;
            char worker[24], duration[24];
            char *envp[1], *bb_argv[5], *fp_argv[4];
            for (unsigned k = 0; k < i; ++k) sc1(SYS_close, readers[k]);
            sc1(SYS_close, pipefd[0]);
            if (sc3(SYS_sched_setaffinity, 0, sizeof(mask), (long)&mask) < 0)
                sc1(SYS_exit, 98);
            if (sc3(SYS_dup3, pipefd[1], 1, 0) < 0) sc1(SYS_exit, 97);
            sc1(SYS_close, pipefd[1]);
            decimal_buf(worker, i + 1);
            decimal_buf(duration, target_ms);
            envp[0] = 0;
            bb_argv[0] = "busybox"; bb_argv[1] = "sh";
            bb_argv[2] = "-c"; bb_argv[3] = (char *)awk_cmd; bb_argv[4] = 0;
            fp_argv[0] = "fp_unmod"; fp_argv[1] = worker;
            fp_argv[2] = duration; fp_argv[3] = 0;
            if (busybox)
                sc3(SYS_execve, (long)"/bin/busybox", (long)bb_argv, (long)envp);
            else
                sc3(SYS_execve, (long)"/bin/fp_unmod", (long)fp_argv, (long)envp);
            sc1(SYS_exit, 127);
        }
        sc1(SYS_close, pipefd[1]);
        if (pid < 0) { sc1(SYS_close, pipefd[0]); break; }
        pids[i] = pid;
        readers[i] = pipefd[0];
        (void)sc3(SYS_fcntl, readers[i], F_SETFL, O_NONBLOCK);
    }
    for (;;) {
        unsigned complete = 0;
        for (i = 0; i < count; ++i) {
            char buf[512];
            long n;
            if (pids[i] < 0) { complete++; continue; }
            if (!eof[i]) {
                while ((n = sc3(SYS_read, readers[i], (long)buf, sizeof(buf))) > 0)
                    write_all(out, buf, (size_t)n);
                if (n == 0) { eof[i] = 1; sc1(SYS_close, readers[i]); }
            }
            if (statuses[i] == -1) {
                int status = 0;
                if (sc4(SYS_wait4, pids[i], (long)&status, WNOHANG, 0) == pids[i])
                    statuses[i] = status;
            }
            if (eof[i] && statuses[i] != -1) complete++;
        }
        if (complete == count) break;
        if (v116_ticks() - start > freq * (target_ms + 30000ULL) / 1000ULL) {
            for (i = 0; i < count; ++i) if (pids[i] > 0 && statuses[i] == -1)
                (void)sc2(SYS_kill, pids[i], 9);
            break;
        }
        { struct timespec ts = {0, 1000000}; (void)sc2(SYS_nanosleep, (long)&ts, 0); }
    }
    for (i = 0; i < count; ++i) {
        if (readers[i] >= 0 && !eof[i]) sc1(SYS_close, readers[i]);
        if (pids[i] > 0 && statuses[i] == -1) {
            int status = -1;
            (void)sc4(SYS_wait4, pids[i], (long)&status, 0, 0);
            statuses[i] = status;
        }
    }
    if (busybox) {
        int st = statuses[0];
        wputs(out, "V116_BB_TEST wait_status="); wput_int(out, st);
        wputs(out, " exit="); wput_int(out, st >= 0 && (st & 0x7f) == 0 ? (st >> 8) & 0xff : -1);
        wputs(out, " sig="); wput_int(out, st >= 0 ? st & 0x7f : 0);
        wputs(out, "\r\n");
    } else {
        int ok = 1;
        for (i = 0; i < count; ++i) if (statuses[i] != 0) ok = 0;
        wputs(out, "V116_UNMOD_SUMMARY procs="); wput_int(out, count);
        wputs(out, " all_ok="); wput_int(out, ok);
        wputs(out, " s0="); wput_int(out, statuses[0]);
        wputs(out, " s1="); wput_int(out, count == 2 ? statuses[1] : -1);
        wputs(out, "\r\n");
    }
}

#include "j72_warmboot_display.h"

static char v157_omarchy_capture[4096];

static int v157_contains(const char *buf, size_t len, const char *needle)
{
    size_t n = slen(needle);
    for (size_t i = 0; i + n <= len; ++i) {
        size_t j = 0;
        while (j < n && buf[i+j] == needle[j]) ++j;
        if (j == n) return 1;
    }
    return 0;
}

static int v157_mnt_is_asp_ro(void)
{
    char buf[4096];
    long mfd = sc4(SYS_openat, AT_FDCWD, (long)"/proc/mounts", O_RDONLY, 0);
    if (mfd < 0) return 0;
    long n = sc3(SYS_read, mfd, (long)buf, sizeof(buf));
    sc1(SYS_close, mfd);
    if (n <= 0 || n == (long)sizeof(buf)) return 0;
    return v157_contains(buf, (size_t)n, "/dev/asp0n1p3 /mnt ext4 ro,");
}

static void v157_tty_line(int tty, const char *s, size_t n)
{
    wputs(tty, "    ");
    if (n > 88) n = 88;
    write_all(tty, s, n);
    wputs(tty, "\r\n");
}

static void v157_render_omarchy(int status, size_t used)
{
    long tty = sc4(SYS_openat, AT_FDCWD, (long)"/dev/tty0",
                   O_WRONLY | O_NONBLOCK, 0);
    if (tty < 0) return;
    wputs(tty, "\033[2J\033[H\033[6;4H\033[1;32mV144 J72 WARM-BOOT INTEGRATED OMARCHY-A (READ-ONLY NAND)\033[0m\r\n");
    wputs(tty, "Retina 1536x2048 XRGB8888 + Transparent EL0 FP64 + Native ASP (/dev/asp0n1p3 ro)\r\n\r\n");
    size_t start = 0;
    unsigned lines = 0;
    for (size_t i = 0; i <= used && lines < 24; ++i) {
        if (i != used && v157_omarchy_capture[i] != '\n') continue;
        size_t n = i - start;
        if (n && v157_omarchy_capture[i-1] == '\r') --n;
        if (n) { v157_tty_line((int)tty, v157_omarchy_capture + start, n); ++lines; }
        start = i + 1;
    }
    int passed = status == 0 &&
        v157_contains(v157_omarchy_capture, used, "OMARCHY_AWK_SUM=12.783291") &&
        v157_contains(v157_omarchy_capture, used, "OMARCHY_RO_EXEC_OK");
    wputs(tty, passed ?
        "\033[106;4H\033[1;36mV144 OMARCHY-A NAND RO VERIFIED\033[0m\r\n" :
        "\033[106;4H\033[1;31mV144 OMARCHY-A NAND RO PROOF FAILED\033[0m\r\n");
    wputs(tty, "wait_status="); wput_int((int)tty, status);
    wputs(tty, " exit="); wput_int((int)tty, status >= 0 && !(status & 0x7f) ? (status >> 8) & 0xff : -1);
    wputs(tty, " sig="); wput_int((int)tty, status >= 0 ? status & 0x7f : 0);
    wputs(tty, "\r\n");
    start = 0;
    for (size_t i = 0; i <= used; ++i) {
        if (i != used && v157_omarchy_capture[i] != '\n') continue;
        char *line = v157_omarchy_capture + start;
        size_t n = i - start;
        if (starts_with(line, "PRETTY_NAME=") || starts_with(line, "ID=") ||
            starts_with(line, "Linux 7.3.0-rc1-orchard-apple-4k") ||
            starts_with(line, "OMARCHY_AWK_SUM=") ||
            starts_with(line, "OMARCHY_RO_EXEC_OK"))
            v157_tty_line((int)tty, line, n);
        start = i + 1;
    }
    sc1(SYS_close, tty);
}

static void omarchy_ro_exec(int fd)
{
    if (!v157_mnt_is_asp_ro()) {
        wputs(fd, "V157_OMARCHY_RO_EXEC rejected_no_asp_ro_mount\r\n");
        return;
    }
    static const char command[] =
        "echo '=== OMARCHY-A REAL NAND ROOTFS (MS_RDONLY) ==='; "
        "cat /etc/os-release; echo '--- UNAME ---'; uname -a; "
        "echo '--- OMARCHY GLIBC+AWK FP64 ---'; "
        "awk 'BEGIN { s=0; for(i=1;i<=200000;i++) s += 1.0/i; printf \"OMARCHY_AWK_SUM=%.6f\\n\", s }'; "
        "echo '--- BASH + SYSTEMCTL ---'; "
        "(bash --version || true) | head -n 1; "
        "(systemctl --version || true) | head -n 2; "
        "echo '--- ROOTFS TOP ---'; ls / | tr '\\n' ' '; echo ''; "
        "echo OMARCHY_RO_EXEC_OK";
    int pipefd[2] = {-1, -1};
    int status = -1, eof = 0;
    size_t used = 0, total = 0;
    if (sc2(SYS_pipe2, (long)pipefd, 0) < 0) {
        wputs(fd, "V157_OMARCHY_RO_EXEC pipe_error\r\n"); return;
    }
    long pid = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (pid == 0) {
        uint64_t mask = 1;
        char *argv[] = {"/usr/bin/sh", "-c", (char *)command, 0};
        char *envp[] = {"PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
                        "LANG=C", "HOME=/root", 0};
        sc1(SYS_close, pipefd[0]);
        if (sc3(SYS_sched_setaffinity, 0, sizeof(mask), (long)&mask) < 0 ||
            sc3(SYS_dup3, pipefd[1], 1, 0) < 0 ||
            sc3(SYS_dup3, pipefd[1], 2, 0) < 0 ||
            sc1(SYS_chroot, (long)"/mnt") < 0 ||
            sc1(SYS_chdir, (long)"/") < 0)
            sc1(SYS_exit, 126);
        sc1(SYS_close, pipefd[1]);
        sc3(SYS_execve, (long)argv[0], (long)argv, (long)envp);
        sc1(SYS_exit, 127);
    }
    sc1(SYS_close, pipefd[1]);
    if (pid < 0) { sc1(SYS_close, pipefd[0]); wputs(fd, "V157_OMARCHY_RO_EXEC fork_error\r\n"); return; }
    (void)sc3(SYS_fcntl, pipefd[0], F_SETFL, O_NONBLOCK);
    uint64_t start = v116_ticks(), freq = v116_frequency();
    for (;;) {
        char buf[512]; long n;
        while ((n = sc3(SYS_read, pipefd[0], (long)buf, sizeof(buf))) > 0) {
            write_all(fd, buf, (size_t)n); total += (size_t)n;
            size_t room = sizeof(v157_omarchy_capture) - 1 - used;
            size_t take = (size_t)n < room ? (size_t)n : room;
            memcpy(v157_omarchy_capture + used, buf, take); used += take;
        }
        if (n == 0) eof = 1;
        if (status == -1) {
            int st;
            if (sc4(SYS_wait4, pid, (long)&st, WNOHANG, 0) == pid) status = st;
        }
        if (eof && status != -1) break;
        if (freq && v116_ticks() - start > freq * 45ULL) {
            if (status == -1) (void)sc2(SYS_kill, pid, 9);
            break;
        }
        msleep(1);
    }
    sc1(SYS_close, pipefd[0]);
    if (status == -1) (void)sc4(SYS_wait4, pid, (long)&status, 0, 0);
    v157_omarchy_capture[used] = 0;
    wputs(fd, "V157_OMARCHY_RO_EXEC wait_status="); wput_int(fd, status);
    wputs(fd, " exit="); wput_int(fd, status >= 0 && !(status & 0x7f) ? (status >> 8) & 0xff : -1);
    wputs(fd, " sig="); wput_int(fd, status >= 0 ? status & 0x7f : 0);
    wputs(fd, " bytes="); wput_int(fd, (long)total); wputs(fd, "\r\n");
    v157_render_omarchy(status, used);
}

static struct {
    long disp_rc, prune_rc, restore_rc, v116_rc, fp_cfg_rc, asp_part_rc;
    long mountrw_rc, rw_probe_rc, fwpath_rc, bridge_rc, reload_rc, asp_load_rc;
    long wifi_pmu_rc;
} v157_auto = {-999,-999,-999,-999,-999,-999,-999,-999,-999,-999,-999,-999,-999};
static char v157_hw_capture[8192];
static size_t v157_hw_used;

static long v157_read_file(const char *path, char *buf, size_t cap)
{
    long f = sc4(SYS_openat, AT_FDCWD, (long)path, O_RDONLY, 0);
    if (f < 0) return f;
    long n = sc3(SYS_read, f, (long)buf, (long)(cap - 1));
    sc1(SYS_close, f);
    if (n >= 0) buf[n] = 0;
    return n;
}

static int v163_newroot_is_asp_rw(void)
{
    char buf[8192]; long n = v157_read_file("/proc/mounts", buf, sizeof(buf));
    return n > 0 && v157_contains(buf, (size_t)n,
        "/dev/asp0n1p3 /newroot ext4 rw,");
}

static long v163_asp_rw_probe(void)
{
    static const char path[] = "/newroot/tmp/.j72-rw-probe";
    static const char expected[] = "V163_ASP_RW_OK!\n";
    char actual[sizeof(expected)-1];
    long rc = sc3(SYS_mkdirat, AT_FDCWD, (long)"/newroot/tmp", 01777);
    if (rc && rc != -17) return rc;
    long fd = sc4(SYS_openat, AT_FDCWD, (long)path,
        O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return fd;
    rc = sc3(SYS_write, fd, (long)expected, sizeof(expected)-1);
    if (rc != (long)sizeof(expected)-1) goto fail_open;
    rc = sc1(SYS_fsync, fd);
    if (rc) goto fail_open;
    rc = sc1(SYS_close, fd);
    fd = -1;
    if (rc) goto fail;
    fd = sc4(SYS_openat, AT_FDCWD, (long)path, O_RDONLY, 0);
    if (fd < 0) return fd;
    rc = sc3(SYS_read, fd, (long)actual, sizeof(actual));
    if (rc != (long)sizeof(actual) ||
        !v157_contains(actual, sizeof(actual), expected)) goto fail_open;
    rc = sc1(SYS_close, fd);
    fd = -1;
    if (rc) goto fail;
    rc = sc3(SYS_unlinkat, AT_FDCWD, (long)path, 0);
    return rc;
fail_open:
    if (fd >= 0) sc1(SYS_close, fd);
fail:
    sc3(SYS_unlinkat, AT_FDCWD, (long)path, 0);
    return -5;
}

static int v157_part_present(void)
{
    char buf[4096]; long n = v157_read_file("/proc/partitions", buf, sizeof(buf));
    return n > 0 && v157_contains(buf, (size_t)n, "asp0n1p3");
}

static long v157_sysfs_set(const char *name, const char *value)
{
    char path[160];
    scopy(path, "/sys/module/v116_runtime_signed/parameters/", sizeof(path));
    sappend(path, name, sizeof(path));
    long rc = write_file_str(path, value);
    wputs(-1, "FP_CFG "); wputs(-1, name); wputs(-1, " rc=");
    wput_int(-1, rc); wputs(-1, "\r\n");
    return rc == (long)slen(value) ? 0 : rc < 0 ? rc : -5;
}

static void v157_auto_bringup(void)
{
    uint8_t page[4096], digest[32];
    v157_auto.disp_rc = v157_early_rc = v157_disp_bringup(-1);
    long rc = read_phys_4k(0x80544d000ULL, page);
    if (!rc) calc_sha256(page, sizeof(page), digest);
    wputs(-1, "TTBR1_SHA rc="); wput_int(-1, rc);
    if (!rc) { wputs(-1, " sha="); wput_sha256(-1, digest); }
    wputs(-1, "\r\n");
    v157_slide_rc = v157_discover_xnu_slide(-1,
        &v157_slide, &v157_signed_va, &v157_guard_lo, &v157_guard_hi);
    if (!v157_slide_rc) v157_format_module_params(v157_signed_va);
    wputs(-1, "V163_DYNAMIC_SLIDE_RC "); wput_int(-1, v157_slide_rc);
    wputs(-1, "\r\n");
    if (!v157_slide_rc) {
        wputs(-1, "TTBR1_AUDIT_PRE\r\n");
        do_ttbr1_audit(-1);
        v157_auto.prune_rc = do_ttbr1_prune_dyn(-1);
    } else v157_auto.prune_rc = v157_slide_rc;
    if (!v157_auto.prune_rc) {
        wputs(-1, "TTBR1_AUDIT_POST\r\n");
        do_ttbr1_audit(-1);
    }
    if (!v157_auto.prune_rc) v157_auto.restore_rc = v157_restore_sleep_hook_page(-1);
    else v157_auto.restore_rc = v157_auto.prune_rc;
    if (!v157_auto.restore_rc) v157_auto.v116_rc = v116_load_local(-1);
    else v157_auto.v116_rc = v157_auto.restore_rc;
    if (!v157_auto.v116_rc) {
        static const char *const names[] = {"use_xnu_sctlr","use_xnu_vbar","use_ttbr0_asid1",
            "use_xnu_mdscr","use_xnu_hid3","use_xnu_cntkctl"};
        v157_auto.fp_cfg_rc = 0;
        for (unsigned i=0; i<sizeof(names)/sizeof(names[0]); ++i) {
            rc = v157_sysfs_set(names[i], "1");
            if (rc && !v157_auto.fp_cfg_rc) v157_auto.fp_cfg_rc = rc;
        }
        char probe[2048];
        long n = v157_read_file("/sys/module/v116_runtime_signed/parameters/aic_probe", probe, sizeof(probe));
        if (n <= 0 || !v157_contains(probe, (size_t)n, "best_method=3")) v157_auto.fp_cfg_rc = -22;
        wputs(-1, "AIC_PROBE "); if (n > 0) write_all(-1, probe, (size_t)n);
        if (!v157_auto.fp_cfg_rc) {
            static const char *const nm[] = {"tock_method","slice_budget_us","slice_cooldown_us","transparent"};
            static const char *const val[] = {"3","0","250","1"};
            for (unsigned i=0; i<4; ++i) {
                rc = v157_sysfs_set(nm[i], val[i]);
                if (rc && !v157_auto.fp_cfg_rc) v157_auto.fp_cfg_rc = rc;
            }
        }
    } else v157_auto.fp_cfg_rc = v157_auto.v116_rc;
    v157_auto.bridge_rc = do_ansbridge(-1);
    if (!v157_auto.bridge_rc) v157_auto.reload_rc = do_ansreload(-1);
    else v157_auto.reload_rc = v157_auto.bridge_rc;
    if (!v157_auto.reload_rc) v157_auto.asp_load_rc = do_insmod_bg(-1,
        "/lib/modules/7.3.0-rc1-orchard-apple-4k/kernel/drivers/block/asp.ko") < 0 ? -5 : 0;
    else v157_auto.asp_load_rc = v157_auto.reload_rc;
    if (!v157_auto.asp_load_rc) {
        v157_auto.asp_part_rc = -110;
        for (unsigned i=0; i<200; ++i) {
            if (v157_part_present()) { v157_auto.asp_part_rc = 0; break; }
            msleep(100);
        }
    } else v157_auto.asp_part_rc = v157_auto.asp_load_rc;
    if (!v157_auto.asp_part_rc) {
        rc = sc3(SYS_mkdirat, AT_FDCWD, (long)"/newroot", 0755);
        v157_auto.mountrw_rc = (rc && rc != -17) ? rc :
            sc5(SYS_mount, (long)"/dev/asp0n1p3", (long)"/newroot",
                (long)"ext4", 0, 0);
        if (!v157_auto.mountrw_rc && !v163_newroot_is_asp_rw())
            v157_auto.mountrw_rc = -5;
    } else v157_auto.mountrw_rc = v157_auto.asp_part_rc;
    v157_auto.rw_probe_rc = v157_auto.mountrw_rc;
    if (!v157_auto.rw_probe_rc) v157_auto.rw_probe_rc = v163_asp_rw_probe();
    v157_auto.fwpath_rc = v157_auto.rw_probe_rc;
    if (!v157_auto.fwpath_rc) {
        static const char *const src[] = {"/dev","/proc","/sys"};
        static const char *const dst[] = {"/newroot/dev","/newroot/proc","/newroot/sys"};
        for (unsigned i=0; i<3; ++i) {
            rc = sc5(SYS_mount, (long)src[i], (long)dst[i], 0, MS_BIND, 0);
            if (rc && !v157_auto.fwpath_rc) v157_auto.fwpath_rc = rc;
        }
        if (!v157_auto.fwpath_rc) {
            rc = write_file_str("/sys/module/firmware_class/parameters/path",
                "/newroot/lib/firmware");
            v157_auto.fwpath_rc = rc == 21 ? 0 : rc < 0 ? rc : -5;
        }
    }
    long tty = sc4(SYS_openat, AT_FDCWD, (long)"/dev/tty0", O_WRONLY | O_NONBLOCK, 0);
    if (tty >= 0) {
        wputs((int)tty, "\033[106;4H[V157 AUTO BOOT] display="); wput_int((int)tty, v157_auto.disp_rc);
        wputs((int)tty, " fp="); wput_int((int)tty, v157_auto.fp_cfg_rc);
        wputs((int)tty, " asp_rw="); wput_int((int)tty, v157_auto.mountrw_rc);
        wputs((int)tty, " rw_probe="); wput_int((int)tty, v157_auto.rw_probe_rc); wputs((int)tty, "\r\n");
        sc1(SYS_close, tty);
    }
}

static void v157_auto_status(int fd)
{
    v157_check_xnu_frames(fd, "auto");
    wputs(fd, "V163_AUTO_STATUS disp_rc="); wput_int(fd,v157_auto.disp_rc);
    wputs(fd, " slide_rc="); wput_int(fd,v157_slide_rc);
    wputs(fd, " prune_rc="); wput_int(fd,v157_auto.prune_rc);
    wputs(fd, " restore_rc="); wput_int(fd,v157_auto.restore_rc);
    wputs(fd, " v116_rc="); wput_int(fd,v157_auto.v116_rc);
    wputs(fd, " fp_cfg_rc="); wput_int(fd,v157_auto.fp_cfg_rc);
    wputs(fd, " bridge_rc="); wput_int(fd,v157_auto.bridge_rc);
    wputs(fd, " reload_rc="); wput_int(fd,v157_auto.reload_rc);
    wputs(fd, " asp_load_rc="); wput_int(fd,v157_auto.asp_load_rc);
    wputs(fd, " asp_part_rc="); wput_int(fd,v157_auto.asp_part_rc);
    wputs(fd, " mountrw_rc="); wput_int(fd,v157_auto.mountrw_rc);
    wputs(fd, " rw_probe_rc="); wput_int(fd,v157_auto.rw_probe_rc);
    wputs(fd, " fwpath_rc="); wput_int(fd,v157_auto.fwpath_rc);
    {
        char cpus[16]; long n = v157_read_file("/sys/devices/system/cpu/online", cpus, sizeof(cpus));
        wputs(fd, " cpus_online=");
        if (n > 0) { for (long i = 0; i < n; ++i) if (cpus[i] == '\n') cpus[i] = 0; wputs(fd, cpus); }
        else wputs(fd, "?");
    }
    wputs(fd,"\r\n");
    wputs(fd, "V157_WIFI_PMU wifi_pmu_rc=");wput_int(fd,v157_auto.wifi_pmu_rc);
    wputs(fd," wifi_pmu_before=");wput_int(fd,v157_wifi_pmu_before);
    wputs(fd," wifi_pmu_after=");wput_int(fd,v157_wifi_pmu_after);wputs(fd,"\r\n");
    if (!v157_slide_rc) {
        wputs(fd, "V163_DYNAMIC_SLIDE slide="); wput_hex64(fd,v157_slide,8);
        wputs(fd," signed_va="); wput_hex64(fd,v157_signed_va,16);
        wputs(fd," guard_lo="); wput_hex64(fd,v157_guard_lo,16);
        wputs(fd," guard_hi="); wput_hex64(fd,v157_guard_hi,16);
        wputs(fd," matches=1 rc=0\r\n");
    }
    wputs(fd, v157_early_buf); wputs(fd, "V163_AUTO_STATUS_END\r\n");
}

static int run_chroot_newroot_cmd(int fd, const char *label, const char *sh_cmd, uint64_t timeout_s)
{
    if (!v163_newroot_is_asp_rw()) {
        wputs(fd, "V157_"); wputs(fd,label); wputs(fd," rejected_mount_state\r\n"); return -1;
    }
    int pipefd[2], status=-1, eof=0; size_t total=0;
    if (sc2(SYS_pipe2,(long)pipefd,0)<0) return -1;
    long pid=sc5(SYS_clone,SIGCHLD,0,0,0,0);
    if (pid==0) {
        uint64_t mask=1;
        char *argv[]={(char*)"/usr/bin/sh",(char*)"-c",(char*)sh_cmd,0};
        char *envp[]={(char*)"PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
            (char*)"LANG=C",(char*)"HOME=/root",0};
        sc1(SYS_close,pipefd[0]);
        if (sc3(SYS_sched_setaffinity,0,sizeof(mask),(long)&mask)<0 ||
            sc3(SYS_dup3,pipefd[1],1,0)<0 || sc3(SYS_dup3,pipefd[1],2,0)<0 ||
            sc1(SYS_chroot,(long)"/newroot")<0 || sc1(SYS_chdir,(long)"/")<0) sc1(SYS_exit,126);
        sc1(SYS_close,pipefd[1]);sc3(SYS_execve,(long)argv[0],(long)argv,(long)envp);sc1(SYS_exit,127);
    }
    sc1(SYS_close,pipefd[1]);
    if (pid<0) {sc1(SYS_close,pipefd[0]);return -1;}
    sc3(SYS_fcntl,pipefd[0],F_SETFL,O_NONBLOCK);
    uint64_t start=v116_ticks(),freq=v116_frequency();
    v157_hw_used=0;
    for (;;) {
        char buf[512];long n;
        while ((n=sc3(SYS_read,pipefd[0],(long)buf,sizeof(buf)))>0) {
            write_all(fd,buf,(size_t)n);total+=(size_t)n;
            size_t room=sizeof(v157_hw_capture)-1-v157_hw_used;
            size_t take=(size_t)n<room?(size_t)n:room;
            memcpy(v157_hw_capture+v157_hw_used,buf,take);v157_hw_used+=take;
        }
        if (n==0) eof=1;
        if (status==-1) {int st;if(sc4(SYS_wait4,pid,(long)&st,WNOHANG,0)==pid) status=st;}
        if (eof && status!=-1) break;
        if (freq && v116_ticks()-start>freq*timeout_s) {
            if(status==-1) sc2(SYS_kill,pid,9);
            break;
        }
        msleep(1);
    }
    sc1(SYS_close,pipefd[0]);
    if(status==-1) sc4(SYS_wait4,pid,(long)&status,0,0);
    v157_hw_capture[v157_hw_used]=0;
    wputs(fd,"V157_");wputs(fd,label);wputs(fd," wait_status=");wput_int(fd,status);
    wputs(fd," exit=");wput_int(fd,status>=0 && !(status&0x7f)?(status>>8)&0xff:-1);
    wputs(fd," sig=");wput_int(fd,status>=0?status&0x7f:0);
    wputs(fd," bytes=");wput_int(fd,(long)total);wputs(fd,"\r\n");
    return status;
}

static void v157_hw_render(int fd)
{
    static const char cmd[] =
        "echo 'J72 OMARCHY-A HARDWARE'; head -n 3 /etc/os-release; "
        "for f in /sys/class/power_supply/*; do echo POWER:$f; for x in type status online capacity voltage_now current_now; do "
        "test -r \"$f/$x\" && { printf '%s=' \"$x\"; cat \"$f/$x\"; }; done; done; "
        "for f in /sys/class/input/event*; do test -r \"$f/device/name\" && { printf 'INPUT:'; cat \"$f/device/name\"; }; done; "
        "ls /sys/class/bluetooth 2>/dev/null; ip -br link 2>/dev/null; "
        "for w in /sys/class/net/wlan* /sys/class/net/wl*; do test -e \"$w\" && echo WIFI_INTERFACE:${w##*/}; done; "
        "lsmod | grep -iE 'apple_a7_wlan|brcmfmac' || true";
    int rc=run_chroot_newroot_cmd(fd,"HW_RENDER",cmd,25);
    (void)write_file_str("/proc/sys/kernel/printk", "1 4 1 7\n");
    long tty=sc4(SYS_openat,AT_FDCWD,(long)"/dev/tty0",O_WRONLY|O_NONBLOCK,0);
    if(tty>=0) {
        wputs((int)tty,"\033[2J\033[H\033[6;4H\033[1;36mV144 J72 OMARCHY-A HARDWARE\033[0m\r\n");
        wputs((int)tty,"Auto Boot: display=");wput_int((int)tty,v157_auto.disp_rc);
        wputs((int)tty," FP=");wput_int((int)tty,v157_auto.fp_cfg_rc);
        wputs((int)tty," ASP RO=");wput_int((int)tty,v157_auto.mountrw_rc);
        wputs((int)tty," rw_probe=");wput_int((int)tty,v157_auto.rw_probe_rc);wputs((int)tty,"\r\n");
        wputs((int)tty,"Dynamic XNU slide=");wput_hex64((int)tty,v157_slide,8);
        wputs((int)tty," signed VA=");wput_hex64((int)tty,v157_signed_va,16);
        wputs((int)tty," rc=");wput_int((int)tty,v157_slide_rc);wputs((int)tty,"\r\n");
        size_t start=0;unsigned lines=0;
        for(size_t i=0;i<=v157_hw_used && lines<18;i++) if(i==v157_hw_used || v157_hw_capture[i]=='\n') {
            if(i>start) {v157_tty_line((int)tty,v157_hw_capture+start,i-start);lines++;}start=i+1;
        }
        wputs((int)tty,"\033[106;4H\033[1;36mV144 POWER / TOUCH / BT / WI-FI\033[0m\r\n");
        start=0;lines=0;
        for(size_t i=0;i<=v157_hw_used && lines<18;i++) if(i==v157_hw_used || v157_hw_capture[i]=='\n') {
            if(i>start) {v157_tty_line((int)tty,v157_hw_capture+start,i-start);lines++;}start=i+1;
        }
        sc1(SYS_close,tty);
    }
    wputs(fd,"V157_HW_RENDER_DONE rc=");wput_int(fd,rc);wputs(fd,"\r\n");
}

static void v157_teardown(int fd)
{
    static const char *const paths[]={"/newroot/sys","/newroot/proc","/newroot/dev",
        "/newroot","/run_ovl","/mnt"};
    for(unsigned i=0;i<6;i++) {
        long rc=sc2(SYS_umount2,(long)paths[i],0);
        wputs(fd,"TEARDOWN ");wputs(fd,paths[i]);wputs(fd," rc=");wput_int(fd,rc);
        if(rc==-16) {long detach=sc2(SYS_umount2,(long)paths[i],MNT_DETACH);
            wputs(fd," EBUSY_detach_rc=");wput_int(fd,detach);}
        wputs(fd,"\r\n");
    }
    wputs(fd,"TEARDOWN_OMARCHY_DONE\r\n");
}

static void v163_log(int sfd, const char *msg)
{
    long tty = sc4(SYS_openat, AT_FDCWD, (long)"/dev/tty0", O_WRONLY | O_NONBLOCK, 0);
    if (tty >= 0) { wputs((int)tty, msg); sc1(SYS_close, tty); }
    if (sfd >= 0) wputs(sfd, msg);
    long kfd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/kmsg", O_WRONLY | O_NONBLOCK, 0);
    if (kfd >= 0) { wputs((int)kfd, msg); sc1(SYS_close, kfd); }
}

static void v163_kmsg_forwarder(int ready_fd)
{
    char kbuf[1024];
    long kfd, sfd = -1;
    if (sc1(SYS_chdir, (long)"/newroot") < 0) sc1(SYS_exit, 126);
    kfd = sc4(SYS_openat, AT_FDCWD, (long)"/newroot/dev/kmsg", O_RDONLY, 0);
    if (kfd < 0) sc1(SYS_exit, 126);
    if (sc3(SYS_lseek, kfd, 0, 2) < 0) sc1(SYS_exit, 126);
    if (sc3(SYS_write, ready_fd, (long)"R", 1) != 1) sc1(SYS_exit, 126);
    sc1(SYS_close, ready_fd);
    for (;;) {
        long n = sc3(SYS_read, kfd, (long)kbuf, sizeof(kbuf)-1);
        if (n == -32 || n == -4) continue;
        if (n <= 0) { msleep(20); continue; }
        kbuf[n] = 0;
        if (str_contains(kbuf, "v116-") || str_contains(kbuf, "J72_BOOT_CHECK") ||
            str_contains(kbuf, "Kernel panic") || str_contains(kbuf, "Attempted to kill init") ||
            str_contains(kbuf, "apple-tristar-charger")) {
            if (sfd < 0) sfd = sc4(SYS_openat, AT_FDCWD,
                (long)"/newroot/dev/ttyGS0", O_WRONLY | O_NONBLOCK, 0);
            if (sfd >= 0) {
                wputs((int)sfd, "\r\n[V163_KMSG] ");
                write_all((int)sfd, kbuf, (size_t)n);
            }
        }
    }
}

static int v163_write_config(const char *path, const char *contents)
{
    long fd = sc4(SYS_openat, AT_FDCWD, (long)path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;
    size_t n = slen(contents);
    long written = sc3(SYS_write, fd, (long)contents, n);
    long synced = sc1(SYS_fsync, fd);
    long closed = sc1(SYS_close, fd);
    return written == (long)n && !synced && !closed ? 0 : -1;
}

static int v163_unmask(const char *path)
{
    char target[32];
    long n = sc4(SYS_readlinkat, AT_FDCWD, (long)path, (long)target, sizeof(target)-1);
    if (n == -2) return 0;
    if (n < 0) return 0; /* A real unit file is already unmasked. */
    target[n] = 0;
    if (!streq(target, "/dev/null")) return -1;
    return sc3(SYS_unlinkat, AT_FDCWD, (long)path, 0) == 0 ? 0 : -1;
}

static int v163_boot_omarchy(int sfd)
{
    static const char *const masks[] = {
        "/newroot/etc/systemd/system/systemd-fsck-root.service",
        "/newroot/etc/systemd/system/orchard-a7-wifi.service",
        "/newroot/etc/systemd/system/sleep.target",
        "/newroot/etc/systemd/system/suspend.target",
        "/newroot/etc/systemd/system/systemd-suspend.service",
        "/newroot/etc/systemd/system/boot-omarchy-qualification-evidence.service"};
    static const char *const unmasks[] = {
        "/newroot/etc/systemd/system/omarchy-powerd.service",
        "/newroot/etc/systemd/system/systemd-remount-fs.service",
        "/newroot/etc/systemd/system/serial-getty@ttyGS0.service",
        "/newroot/etc/systemd/system/orchard-j72-audio.service"};
    static const char blacklist[] =
        "blacklist apple_vxd\ninstall apple_vxd /bin/true\n";
    static const char telemetry[] =
        "#!/bin/sh\n"
        "for delay in 30 60 90 100; do\n"
        "  sleep \"$delay\"\n"
        "  { echo J72_BOOT_CHECK_$(date +%s); findmnt /; "
        "cat /sys/devices/system/cpu/online 2>/dev/null; cat /sys/module/v116_runtime_signed/parameters/stats 2>/dev/null; "
        "for d in lightning battery; do for f in /sys/class/power_supply/$d/*; do "
        "[ -f \"$f\" ] && { printf '%s=' \"$f\"; cat \"$f\" 2>/dev/null; }; "
        "done; done; systemctl is-active graphical.target omarchy-powerd.service; "
        "ip -br addr; pgrep -a -f 'labwc|quickshell' || true; } "
        ">> /var/log/j72-standalone-boot.log 2>&1\n"
        "  stats=$(cat /sys/module/v116_runtime_signed/parameters/stats 2>/dev/null || true)\n"
        "  calls=; fail=; for field in $stats; do case $field in calls=*) calls=${field#calls=} ;; fail=*) fail=${field#fail=} ;; esac; done\n"
        "  mount=$(findmnt -n -o OPTIONS / 2>/dev/null || true)\n"
        "  case ,$mount, in *,rw,*) mount=rw ;; *) mount=ro ;; esac\n"
        "  cpus_online=$(cat /sys/devices/system/cpu/online 2>/dev/null || echo '?')\n"
        "  light=$(cat /sys/class/power_supply/lightning/online 2>/dev/null || echo '?')\n"
        "  limit=$(cat /sys/class/power_supply/lightning/input_current_limit 2>/dev/null || echo '?')\n"
        "  cap=$(cat /sys/class/power_supply/battery/capacity 2>/dev/null || echo '?')\n"
        "  batt=$(cat /sys/class/power_supply/battery/status 2>/dev/null || echo '?')\n"
        "  powerd=$(systemctl is-active omarchy-powerd.service 2>/dev/null || true)\n"
        "  graph=$(systemctl is-active graphical.target 2>/dev/null || true)\n"
        "  echo \"J72_BOOT_CHECK cpus_online=$cpus_online mount=$mount calls=${calls:-?} fail=${fail:-?} light=$light/$limit batt=$cap/$batt powerd=${powerd:-?} graph=${graph:-?}\" > /dev/kmsg\n"
        "done\n";
    static const char unit[] =
        "[Unit]\nDescription=J72 standalone boot checks\nAfter=multi-user.target\n"
        "[Service]\nType=simple\nExecStart=/bin/sh /usr/local/sbin/j72-boot-check.sh\n"
        "[Install]\nWantedBy=multi-user.target\n";
    if (!v163_newroot_is_asp_rw() || v157_auto.rw_probe_rc ||
        v157_auto.restore_rc || v157_auto.v116_rc || v157_auto.fp_cfg_rc ||
        v157_auto.fwpath_rc) goto reject;
    long init = sc4(SYS_openat, AT_FDCWD, (long)"/newroot/sbin/init", O_RDONLY, 0);
    if (init < 0) goto reject;
    sc1(SYS_close, init);
    static const char *const dirs[] = {
        "/newroot/etc/sysctl.d", "/newroot/etc/modprobe.d",
        "/newroot/etc/systemd/system", "/newroot/etc/systemd/system/multi-user.target.wants",
        "/newroot/usr/local", "/newroot/usr/local/sbin"};
    for (unsigned i=0; i<sizeof(dirs)/sizeof(dirs[0]); ++i) {
        long rc = sc3(SYS_mkdirat, AT_FDCWD, (long)dirs[i], 0755);
        if (rc && rc != -17) goto reject;
    }
    if (v163_write_config("/newroot/etc/sysctl.d/99-j72-warmboot-nocore.conf",
            "kernel.core_pattern = |/bin/false\nkernel.panic = 60\n") ||
        v163_write_config("/newroot/etc/modprobe.d/j72-warmboot-blacklist.conf", blacklist) ||
        v163_write_config("/newroot/etc/modprobe.d/j72-powervr.conf",
            "options powervr exp_hw_support=1\n") ||
        v163_write_config("/newroot/usr/local/sbin/j72-boot-check.sh", telemetry) ||
        v163_write_config("/newroot/etc/systemd/system/j72-boot-check.service", unit)) goto reject;
    for (unsigned i=0; i<sizeof(masks)/sizeof(masks[0]); ++i) {
        long rc = sc3(SYS_unlinkat, AT_FDCWD, (long)masks[i], 0);
        if (rc && rc != -2) goto reject;
        if (sc3(SYS_symlinkat, (long)"/dev/null", AT_FDCWD, (long)masks[i])) goto reject;
    }
    for (unsigned i=0; i<sizeof(unmasks)/sizeof(unmasks[0]); ++i)
        if (v163_unmask(unmasks[i])) goto reject;
    static const char *const want =
        "/newroot/etc/systemd/system/multi-user.target.wants/j72-boot-check.service";
    long rc = sc3(SYS_unlinkat, AT_FDCWD, (long)want, 0);
    if (rc && rc != -2) goto reject;
    if (sc3(SYS_symlinkat, (long)"../j72-boot-check.service", AT_FDCWD, (long)want)) goto reject;
    if (write_file_str("/proc/sys/kernel/panic", "60\n") != 3 ||
        write_file_str("/proc/sys/kernel/core_pattern", "|/bin/false\n") != 12) goto reject;
    (void)sc1(SYS_sync, 0);
    v163_log(sfd, "V163_SWITCH_ROOT_GO\n");
    msleep(200);
    if (write_file_str("/sys/module/firmware_class/parameters/path", "\n") != 1) goto failed;
    if (sfd >= 0) { sc1(SYS_close, sfd); sfd = -1; }
    static const char *const src[] = {"/dev","/proc","/sys"};
    static const char *const dst[] = {"/newroot/dev","/newroot/proc","/newroot/sys"};
    for (unsigned i=0; i<3; ++i) {
        rc = sc2(SYS_umount2, (long)dst[i], 0);
        if (rc || sc5(SYS_mount, (long)src[i], (long)dst[i], 0, MS_MOVE, 0)) goto failed;
    }
    long console = sc4(SYS_openat, AT_FDCWD, (long)"/newroot/dev/console", O_RDWR | O_NONBLOCK, 0);
    if (console < 0) goto failed;
    for (int i=0; i<3; ++i) if (console != i && sc3(SYS_dup3, console, i, 0) < 0) goto failed;
    if (console > 2) sc1(SYS_close, console);
    int ready_pipe[2];
    if (sc2(SYS_pipe2, (long)ready_pipe, 0) < 0) goto failed;
    long forwarder = sc5(SYS_clone, SIGCHLD, 0, 0, 0, 0);
    if (forwarder == 0) { sc1(SYS_close, ready_pipe[0]); v163_kmsg_forwarder(ready_pipe[1]); sc1(SYS_exit, 0); }
    sc1(SYS_close, ready_pipe[1]);
    if (forwarder < 0) { sc1(SYS_close, ready_pipe[0]); goto failed; }
    char ready_byte = 0;
    long count = sc3(SYS_read, ready_pipe[0], (long)&ready_byte, 1);
    sc1(SYS_close, ready_pipe[0]);
    if (count != 1 || ready_byte != 'R') goto failed;
    char *argv[] = {(char*)"/bin/switch_root", (char*)"/newroot", (char*)"/sbin/init", 0};
    char *envp[] = {(char*)"PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", 0};
    sc3(SYS_execve, (long)argv[0], (long)argv, (long)envp);
failed:
    v163_log(sfd, "V163_SWITCH_ROOT_FAILED\n");
    return -5;
reject:
    v163_log(sfd, "V163_SWITCH_ROOT_REFUSED\n");
    return -22;
}

static void v163_standalone_boot(int sfd)
{
    long status_kmsg = sc4(SYS_openat, AT_FDCWD, (long)"/dev/kmsg",
        O_WRONLY | O_NONBLOCK, 0);
    if (status_kmsg >= 0) {
        v157_auto_status((int)status_kmsg);
        sc1(SYS_close, status_kmsg);
    }
    if (sfd >= 0) v157_auto_status(sfd);
    if (v157_auto.disp_rc || v157_slide_rc || v157_auto.prune_rc ||
        v157_auto.restore_rc || v157_auto.v116_rc || v157_auto.fp_cfg_rc ||
        v157_auto.mountrw_rc || v157_auto.rw_probe_rc || v157_auto.fwpath_rc) {
        v163_log(sfd, "V163_CRITICAL_BRINGUP_FAILURE v58> \n");
        return;
    }
    (void)run_chroot_newroot_cmd(sfd, "TOUCH", "timeout 10 modprobe apple_z2", 20);
    (void)run_chroot_newroot_cmd(sfd, "BT", "timeout 10 modprobe btbcm; timeout 10 modprobe hci_uart", 30);
    v157_auto.wifi_pmu_rc = v157_wifi_pmu_reset(sfd);
    (void)run_chroot_newroot_cmd(sfd, "WIFI",
        "timeout 15 modprobe apple_a7_wlan confirm_native=1 keep_active=1; "
        "dev=; for i in 1 2 3 4 5 6 7 8 9 10; do for d in /sys/bus/usb/devices/*; do "
        "[ \"$(cat \"$d/idVendor\" 2>/dev/null):$(cat \"$d/idProduct\" 2>/dev/null)\" = 0a5c:bd1c ] && dev=${d##*/}; "
        "done; [ -n \"$dev\" ] && break; sleep 1; done; "
        "timeout 10 modprobe brcmfmac_wcc; "
        "[ -e /sys/module/brcmfmac/parameters/hsic_bind ] && echo 1 > /sys/module/brcmfmac/parameters/hsic_bind; "
        "[ -n \"$dev\" ] && [ ! -e \"/sys/bus/usb/drivers/brcmfmac/$dev:1.0\" ] && "
        "echo \"$dev:1.0\" > /sys/bus/usb/drivers/brcmfmac/bind; "
        "for cf in /usr/share/kbd/consolefonts/latarcyrheb-sun32.psfu.gz "
        "/usr/share/kbd/consolefonts/ter-v32n.psf.gz; do "
        "[ -f \"$cf\" ] && setfont \"$cf\" -C /dev/tty0 && break; done; "
        "for d in lightning battery; do for f in /sys/class/power_supply/$d/*; do "
        "[ -f \"$f\" ] && { printf '%s=' \"$f\"; cat \"$f\"; }; done; done", 80);
    (void)v163_boot_omarchy(sfd);
}

static void handle_cmd(int fd, char *line)
{
    if (line[0] == 0) { wputs(fd, "v55> "); return; }
    if (streq(line, "help")) {
        wputs(fd, "cmds: help auto_status bb_test wifi_pmu_reset hw_touch hw_bt hw_wifi boot_omarchy teardown_omarchy dmesg fp0 cat rmmod wdreboot\r\n");
    } else if (streq(line, "auto_status")) {
        v157_auto_status(fd);
    } else if (streq(line, "wifi_pmu_reset")) {
        v157_auto.wifi_pmu_rc = v157_wifi_pmu_reset(fd);
        wputs(fd, "V157_WIFI_PMU wifi_pmu_rc="); wput_int(fd,v157_auto.wifi_pmu_rc);
        wputs(fd," wifi_pmu_before="); wput_int(fd,v157_wifi_pmu_before);
        wputs(fd," wifi_pmu_after="); wput_int(fd,v157_wifi_pmu_after); wputs(fd,"\r\n");
    } else if (streq(line,"hw_preboot")) {
        static const char cmd[]=
            "timeout 10 modprobe apple_z2; echo APPLE_Z2_MODPROBE_RC=$?; "
            "timeout 10 modprobe btbcm; echo BTBCM_MODPROBE_RC=$?; "
            "timeout 10 modprobe hci_uart; echo HCI_UART_MODPROBE_RC=$?; "
            "timeout 15 modprobe apple-a7-wlan confirm_native=1 keep_active=1; echo APPLE_A7_WLAN_MODPROBE_RC=$?; "
            "timeout 10 modprobe brcmfmac; echo BRCMFMAC_MODPROBE_RC=$?; sleep 3; "
            "lsmod | grep -iE 'apple_a7_wlan|brcmfmac|apple_z2|btbcm|hci_uart' || true; "
            "ip -br link; ls -l /sys/class/net/* /sys/class/input/event* /sys/class/bluetooth/* 2>&1; "
            "for w in /sys/class/net/wlan* /sys/class/net/wl*; do test -e \"$w\" || continue; "
            "echo WIRELESS_INTERFACE:${w##*/}; iw dev \"${w##*/}\" info 2>&1; done; "
            "dmesg | grep -iE 'apple-a7-wlan|brcm|wlan|hsic|ehci|0a5c|z2|touch|btbcm|hci|bluetooth' | tail -n 80; "
            "echo HW_PREBOOT_DONE";
        (void)run_chroot_newroot_cmd(fd,"HW_PREBOOT",cmd,65);
    } else if (streq(line,"boot_omarchy")) {
        wputs(fd, "V163_ALREADY_AUTOMATIC\r\n");
    } else if (streq(line, "hw_base")) {
        static const char cmd[] =
            "echo '=== MOUNTS ==='; grep -E 'asp0n1p3| /newroot | /run_ovl ' /proc/mounts; "
            "test -w /tmp && { echo RAM_OVERLAY_WRITABLE; touch /tmp/v157-hwprobe && rm /tmp/v157-hwprobe; }; "
            "echo '=== POWER AND CHARGING ==='; for f in /sys/class/power_supply/*; do echo DEVICE:$f; "
            "for x in \"$f\"/*; do test -f \"$x\" && { printf '%s=' \"$x\"; cat \"$x\" 2>/dev/null; }; done; done; "
            "echo '=== BUTTONS ==='; for f in /sys/class/input/event*; do echo DEVICE:$f; "
            "cat \"$f/device/name\" \"$f/device/phys\" 2>/dev/null; done; "
            "echo '=== FIRMWARE ==='; find /lib/firmware -maxdepth 3 | sort | head -n 80; "
            "echo '=== RESOURCES ==='; nproc; free -m; lsmod; "
            "awk 'BEGIN { s=0; for(i=1;i<=200000;i++) s+=1.0/i; printf \"OMARCHY_AWK_SUM=%.6f\\n\",s }'; "
            "dmesg | grep -iE 'power|battery|charg|input|gpio-keys|sn2400|bq27545|d2089' | tail -n 60; echo HW_BASE_OK";
        (void)run_chroot_newroot_cmd(fd,"HW_BASE",cmd,45);
    } else if (streq(line, "hw_touch")) {
        static const char cmd[] =
            "timeout 10 modprobe apple_z2; echo APPLE_Z2_MODPROBE_RC=$?; sleep 1; "
            "for f in /sys/class/input/event*; do echo DEVICE:$f; cat \"$f/device/name\" \"$f/device/phys\" 2>/dev/null; done; "
            "lsmod | grep -iE 'z2|touch' || true; dmesg | grep -iE 'z2|touch|spi' | tail -n 40; echo HW_TOUCH_DONE";
        (void)run_chroot_newroot_cmd(fd,"HW_TOUCH",cmd,25);
    } else if (streq(line, "hw_bt")) {
        static const char cmd[] =
            "timeout 10 modprobe btbcm; echo BTBCM_MODPROBE_RC=$?; "
            "timeout 10 modprobe hci_uart; echo HCI_UART_MODPROBE_RC=$?; sleep 1; "
            "ls -l /sys/class/bluetooth/* /sys/bus/serial/devices/* 2>&1; "
            "lsmod | grep -iE 'bt|hci' || true; "
            "dmesg | grep -iE 'bt|bcm|hci|bluetooth|serial|ttySAC' | tail -n 40; echo HW_BT_DONE";
        (void)run_chroot_newroot_cmd(fd,"HW_BT",cmd,28);
    } else if (streq(line, "hw_wifi")) {
        static const char cmd[] =
            "timeout 15 modprobe apple_a7_wlan confirm_native=1 keep_active=1; echo APPLE_A7_WLAN_MODPROBE_RC=$?; "
            "dev=; for i in 1 2 3 4 5 6 7 8 9 10; do "
            "for d in /sys/bus/usb/devices/*; do "
            "[ \"$(cat \"$d/idVendor\" 2>/dev/null):$(cat \"$d/idProduct\" 2>/dev/null)\" = 0a5c:bd1c ] && dev=${d##*/}; "
            "done; [ -n \"$dev\" ] && break; sleep 1; done; "
            "echo WLAN_USB_DEV=${dev:-NONE}; "
            "timeout 10 modprobe brcmfmac_wcc; echo BRCMFMAC_WCC_MODPROBE_RC=$?; "
            "if [ -n \"$dev\" ] && [ -e /sys/module/brcmfmac/parameters/hsic_bind ]; then "
            "echo 1 > /sys/module/brcmfmac/parameters/hsic_bind; echo HSIC_BIND_SET_RC=$?; "
            "if [ ! -e \"/sys/bus/usb/drivers/brcmfmac/$dev:1.0\" ]; then "
            "echo \"$dev:1.0\" > /sys/bus/usb/drivers/brcmfmac/bind; echo BRCMFMAC_BIND_RC=$?; "
            "else echo BRCMFMAC_ALREADY_BOUND=1; fi; fi; sleep 5; "
            "ip -br link; ls -l /sys/class/net/* 2>&1; "
            "for u in /sys/bus/usb/devices/*; do test -r \"$u/idVendor\" && { echo USB_DEVICE:$u; cat \"$u/idVendor\" \"$u/idProduct\" \"$u/product\" 2>/dev/null; }; done; "
            "for p in /sys/module/apple_a7_wlan/parameters/*; do test -r \"$p\" && { echo WLAN_PARAMETER:$p; cat \"$p\"; }; done; "
            "lsmod | grep -iE 'wlan|brcm|cfg80211' || true; "
            "dmesg | grep -iE 'apple-a7-wlan|brcm|wlan|hsic|ehci|0a5c|ieee80211|phy0' | tail -n 80; "
            "for path in /sys/class/net/wlan* /sys/class/net/wl*; do test -e \"$path\" || continue; w=${path##*/}; "
            "echo WIRELESS_INTERFACE:$w; "
            "if command -v iw >/dev/null 2>&1; then iw dev \"$w\" info; ip link set \"$w\" up; sleep 1; "
            "timeout 12 iw dev \"$w\" scan passive 2>&1 | grep -E 'freq:|signal:' | head -n 40; "
            "ip link set \"$w\" down; fi; "
            "done; for cf in /usr/share/kbd/consolefonts/ter-v32n.psf.gz /usr/share/kbd/consolefonts/latarcyrheb-sun32.psfu.gz /usr/share/kbd/consolefonts/sun12x22.psfu.gz; do "
            "if [ -f \"$cf\" ] && command -v setfont >/dev/null 2>&1; then "
            "setfont \"$cf\" -C /dev/tty0 && echo \"SETFONT_OK:$cf\" && break; fi; done || true; echo HW_WIFI_DONE";
        (void)run_chroot_newroot_cmd(fd,"HW_WIFI",cmd,80);
    } else if (streq(line, "hw_render")) {
        v157_hw_render(fd);
    } else if (streq(line, "teardown_omarchy")) {
        v157_teardown(fd);
    } else if (streq(line, "disp_status")) {
        wputs(fd,v157_early_buf);
        wputs(fd,"early_disp_rc=");wput_int(fd,v157_early_rc);wputs(fd,"\r\n");
    } else if (streq(line, "disp_dump")) {
        v157_disp_dump(fd);
    } else if (streq(line, "disp_pattern")) {
        v157_disp_pattern(fd);
    } else if (streq(line, "disp_bringup")) {
        v157_disp_bringup(fd);
    } else if (streq(line, "iomem")) {
        v116_iomem(fd);
    } else if (streq(line, "resvmem")) {
        v116_resvmem(fd);
    } else if (streq(line, "upload_reset")) {
        if (!v116_committed) v116_received = 0;
        wputs(fd, v116_committed ? "UPLOAD_REJECT committed\r\n" : "UPLOAD_RESET\r\n");
    } else if (starts_with(line, "upload_chunk ")) {
        v116_upload_chunk(fd, line + 13);
    } else if (streq(line, "upload_commit")) {
        v116_upload_commit(fd);
    } else if (streq(line, "upload_status")) {
        wputs(fd, "UPLOAD_STATUS "); wput_int(fd, (long)v116_received);
        wputs(fd, v116_committed ? " committed\r\n" : " pending\r\n");
    } else if (streq(line, "v116_load")) {
        v116_load(fd);
    } else if (streq(line, "v116_load_local")) {
        v116_load_local(fd);
    } else if (streq(line, "omarchy_ro_exec")) {
        omarchy_ro_exec(fd);
    } else if (streq(line, "umount_mnt")) {
        long r = sc2(SYS_umount2, (long)"/mnt", 0);
        wputs(fd, "UMOUNT_MNT rc="); wput_int(fd, r); wputs(fd, "\r\n");
    } else if (streq(line, "bb_test")) {
        run_v116_exec(fd, 1, 0, 1);
    } else if (starts_with(line, "unmod_fp ")) {
        char *p = line + 9, *sp = p;
        uint64_t ms = 0, procs = 0;
        while (*sp && *sp != ' ') sp++;
        if (*sp == ' ') {
            *sp = 0;
            if (parse_decimal_u64(p, &ms) == 0 &&
                parse_decimal_u64(sp + 1, &procs) == 0 &&
                ms >= 1 && ms <= 10000 && procs >= 1 && procs <= 2)
                run_v116_exec(fd, 0, ms, (unsigned)procs);
            else wputs(fd, "usage: unmod_fp <1..10000ms> <1..2procs>\r\n");
        } else wputs(fd, "usage: unmod_fp <1..10000ms> <1..2procs>\r\n");
    } else if (streq(line, "v116_tock_proof")) {
        v116_tock_proof(fd);
    } else if (starts_with(line, "v116_fp_sustained ")) {
        uint64_t ms = 0;
        if (parse_decimal_u64(line + 18, &ms) == 0) v116_fp_sustained(fd, ms);
        else wputs(fd, "usage: v116_fp_sustained <ms>\r\n");
    } else if (streq(line, "v116_eret_smoke")) {
        v116_eret_smoke(fd);
    } else if (streq(line, "v116_wait_kpp")) {
        v116_wait_kpp(fd);
    } else if (streq(line, "v116_rearm_once")) {
        v116_rearm_once(fd);
    } else if (streq(line, "v116_fp_rearm")) {
        v116_fp_rearm(fd);
    } else if (streq(line, "v116_status")) {
        v116_probe_status(fd);
    } else if (streq(line, "dmesg")) {
        dump_file(fd, "/dev/kmsg", 1);
    } else if (streq(line, "v55snap")) {
        do_el1snap(fd);
    } else if (starts_with(line, "sha4k ")) {
        uint64_t pa = 0;
        if (parse_hex_u64(line + 6, &pa) == 0) do_sha4k(fd, pa);
        else wputs(fd, "usage: sha4k <hex_pa>\r\n");
    } else if (streq(line, "ttbr1_audit")) {
        do_ttbr1_audit(fd);
    } else if (streq(line, "ttbr1_prune_dyn")) {
        do_ttbr1_prune_dyn(fd);
    } else if (starts_with(line, "walk ")) {
        char *p = line + 5, *sp = p;
        while (*sp && *sp != ' ') sp++;
        if (*sp == ' ') {
            *sp = 0;
            uint64_t ttbr = 0, va = 0;
            if (parse_hex_u64(p, &ttbr) == 0 && parse_hex_u64(sp + 1, &va) == 0) do_walk_va(fd, ttbr, va);
            else wputs(fd, "bad hex\r\n");
        } else wputs(fd, "usage: walk <hex_ttbr_pa> <hex_va>\r\n");
    } else if (streq(line, "fp0")) {
        print_fp_status(fd, 0, probe_el0_fp_on_cpu(0));
    } else if (streq(line, "ansreset")) {
        do_ansreset(fd);
    } else if (streq(line, "ansbridge_rd")) {
        do_ansbridge_rd(fd);
    } else if (streq(line, "ansbridge")) {
        do_ansbridge(fd);
    } else if (streq(line, "anstimebase")) {
        do_anstimebase(fd);
    } else if (streq(line, "ansreload")) {
        do_ansreload(fd);
    } else if (streq(line, "ansreload_data")) {
        do_ansreload_data(fd);
    } else if (starts_with(line, "insmod_bg ")) {
        do_insmod_bg(fd, line + 10);
    } else if (starts_with(line, "rd32 ")) {
        uint64_t pa = 0; uint32_t v = 0;
        if (parse_hex_u64(line + 5, &pa) == 0) {
            int rc = mmio_rd32(pa, &v);
            if (rc == 0) { wput_hex64(fd, pa, 10); wputs(fd, " = "); wput_hex64(fd, v, 8); wputs(fd, "\r\n"); }
            else { wputs(fd, "ERR rd32 rc="); wput_int(fd, rc); wputs(fd, "\r\n"); }
        } else wputs(fd, "usage: rd32 <hex_pa>\r\n");
    } else if (starts_with(line, "rd64 ")) {
        uint64_t pa = 0, v = 0;
        if (parse_hex_u64(line + 5, &pa) == 0) {
            int rc = mmio_rd64(pa, &v);
            if (rc == 0) { wput_hex64(fd, pa, 10); wputs(fd, " = "); wput_hex64(fd, v, 16); wputs(fd, "\r\n"); }
            else { wputs(fd, "ERR rd64 rc="); wput_int(fd, rc); wputs(fd, "\r\n"); }
        } else wputs(fd, "usage: rd64 <hex_pa>\r\n");
    } else if (starts_with(line, "wr32 ")) {
        char *p = line + 5;
        char *sp = p;
        while (*sp && *sp != ' ') sp++;
        if (*sp == ' ') {
            *sp = 0;
            uint64_t pa = 0, val = 0;
            if (parse_hex_u64(p, &pa) == 0 && parse_hex_u64(sp + 1, &val) == 0) {
                uint32_t b = 0, a = 0;
                int rc = mmio_wr32(pa, (uint32_t)val, &b, &a);
                if (rc == 0) {
                    wput_hex64(fd, pa, 10); wputs(fd, ": ");
                    wput_hex64(fd, b, 8); wputs(fd, " -> "); wput_hex64(fd, a, 8); wputs(fd, "\r\n");
                } else { wputs(fd, "ERR wr32 rc="); wput_int(fd, rc); wputs(fd, "\r\n"); }
            } else wputs(fd, "bad hex\r\n");
        } else wputs(fd, "usage: wr32 <hex_pa> <hex_val>\r\n");
    } else if (starts_with(line, "wr64 ")) {
        char *p = line + 5;
        char *sp = p;
        while (*sp && *sp != ' ') sp++;
        if (*sp == ' ') {
            *sp = 0;
            uint64_t pa = 0, val = 0;
            if (parse_hex_u64(p, &pa) == 0 && parse_hex_u64(sp + 1, &val) == 0) {
                int rc = mmio_wr64(pa, val);
                wputs(fd, "wr64 rc="); wput_int(fd, rc); wputs(fd, "\r\n");
            } else wputs(fd, "bad hex\r\n");
        } else wputs(fd, "usage: wr64 <hex_pa> <hex_val>\r\n");
    } else if (starts_with(line, "hexdump ")) {
        char *p = line + 8;
        char *sp = p;
        while (*sp && *sp != ' ') sp++;
        if (*sp == ' ') {
            *sp = 0;
            uint64_t pa = 0, nw = 0;
            if (parse_hex_u64(p, &pa) == 0 && parse_hex_u64(sp + 1, &nw) == 0) {
                do_hexdump(fd, pa, nw);
            } else wputs(fd, "bad hex\r\n");
        } else wputs(fd, "usage: hexdump <hex_pa> <hex_nwords>\r\n");
    } else if (starts_with(line, "cat ")) {
        dump_file(fd, line + 4, 0);
    } else if (starts_with(line, "ls ")) {
        list_dir(fd, line + 3);
    } else if (starts_with(line, "mkdir ")) {
        long r = sc3(SYS_mkdirat, AT_FDCWD, (long)(line + 6), 0755);
        wputs(fd, "mkdir rc="); wput_int(fd, r); wputs(fd, "\r\n");
    } else if (starts_with(line, "insmod ")) {
        do_insmod(fd, line + 7);
    } else if (starts_with(line, "rmmod ")) {
        long r = sc2(SYS_delete_module, (long)(line + 6), O_NONBLOCK);
        wputs(fd, "rmmod rc="); wput_int(fd, r); wputs(fd, "\r\n");
    } else if (starts_with(line, "mountro ")) {
        if (streq(line + 8, "/dev/asp0n1p3 /mnt ext4"))
            do_mount_cmd(fd, line + 8, MS_RDONLY, "mountro");
        else wputs(fd, "mountro rc=-22\r\n");
    } else if (starts_with(line, "write ")) {
        char *p = line + 6;
        char *sp = p;
        while (*sp && *sp != ' ') sp++;
        if (*sp == ' ') {
            *sp = 0;
            long r = write_file_str(p, sp + 1);
            wputs(fd, "write rc="); wput_int(fd, r); wputs(fd, "\r\n");
        } else wputs(fd, "usage: write <path> <value>\r\n");
    } else if (streq(line, "wdreboot")) {
        do_wdreboot(fd);
    } else if (streq(line, "reboot")) {
        wputs(fd, "rebooting...\r\n");
        msleep(200);
        sc4(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, LINUX_REBOOT_CMD_RESTART, 0);
    } else {
        wputs(fd, "unknown cmd: ["); wputs(fd, line); wputs(fd, "] (type help)\r\n");
    }
    wputs(fd, "v55> ");
}

__attribute__((used)) void init_main(int argc, char **argv)
{
    if (argc >= 2 && streq(argv[1], "--selftest")) {
        uint64_t v = 0;
        if (parse_hex_u64("0x208000014", &v) != 0 || v != 0x208000014ULL) sc1(SYS_exit, 2);
        if (!v116_signal_selftest()) sc1(SYS_exit, 3);
        wputs(1, "V55_NOFP_INIT_SELFTEST_PASS\n");
        sc1(SYS_exit, 0);
    }

    sc3(SYS_mkdirat, AT_FDCWD, (long)"/proc", 0755);
    sc3(SYS_mkdirat, AT_FDCWD, (long)"/sys", 0755);
    sc3(SYS_mkdirat, AT_FDCWD, (long)"/dev", 0755);
    sc3(SYS_mkdirat, AT_FDCWD, (long)"/mnt", 0755);
    sc5(SYS_mount, (long)"proc", (long)"/proc", (long)"proc", MS_NODEV | MS_NOEXEC | MS_NOSUID, 0);
    sc5(SYS_mount, (long)"sysfs", (long)"/sys", (long)"sysfs", MS_NODEV | MS_NOEXEC | MS_NOSUID, 0);
    sc5(SYS_mount, (long)"devtmpfs", (long)"/dev", (long)"devtmpfs", MS_NOSUID, (long)"mode=0755");
    sc5(SYS_mount, (long)"debugfs", (long)"/sys/kernel/debug", (long)"debugfs", MS_NODEV | MS_NOEXEC | MS_NOSUID, 0);

    klog("<6>v55-mmu-toggle-no-cpacr-v01: mounted proc/sys/dev/debugfs with zero FP instructions\n");

    char udc[128];
    int usb_rc = setup_usb_gadget(udc, sizeof(udc));
    long wd_rc = -999;
    if (usb_rc == 0) {
        wd_rc = disarm_j72_wd0();
        klog("<6>v55-mmu-toggle-no-cpacr-v01: USB gadget 05ac:1014 bound and WD0 disarmed\n");
    } else {
        klog("<3>v55-mmu-toggle-no-cpacr-v01: USB gadget bind failed; leaving WD0 armed\n");
    }

    if (wd_rc >= 0) v157_auto_bringup();
    else wputs(-1, "V163_AUTO_BRINGUP_SKIPPED wd0_failure\r\n");
    long optional_serial = sc4(SYS_openat, AT_FDCWD,
        (long)"/dev/ttyGS0", O_RDWR | O_NONBLOCK, 0);
    if (wd_rc >= 0) v163_standalone_boot((int)optional_serial);
    if (optional_serial >= 0) sc1(SYS_close, optional_serial);

    for (;;) {
        long fd = sc4(SYS_openat, AT_FDCWD, (long)"/dev/ttyGS0", O_RDWR | O_NONBLOCK, 0);
        if (fd < 0) {
            msleep(200);
            continue;
        }
        wputs((int)fd, "\r\n=== V55 WARM-BOOT LINUX ALIVE (EL1 CAPTURE + ASP SHELL) ===\r\n");
        wputs((int)fd, "usb_rc="); wput_int((int)fd, usb_rc);
        wputs((int)fd, " udc="); wputs((int)fd, udc);
        wputs((int)fd, " wd0_disarm_rc="); wput_int((int)fd, wd_rc);
        wputs((int)fd, " early_disp_rc="); wput_int((int)fd, v157_early_rc);
        wputs((int)fd, "\r\nv55> ");

        char line[256];
        size_t pos = 0;
        for (;;) {
            char ch = 0;
            long r = sc3(SYS_read, fd, (long)&ch, 1);
            if (r == -11) { msleep(20); continue; }
            if (r <= 0) break;
            if (ch == '\r' || ch == '\n') {
                wputs((int)fd, "\r\n");
                line[pos] = 0;
                handle_cmd((int)fd, line);
                pos = 0;
            } else if (ch == 8 || ch == 127) {
                if (pos > 0) pos--;
            } else if (pos + 1 < sizeof(line) && ch >= 32 && ch < 127) {
                line[pos++] = ch;
            }
        }
        sc1(SYS_close, fd);
        msleep(200);
    }
}

__attribute__((naked)) void _start(void)
{
    __asm__ volatile(
        "ldr x0, [sp]\n"
        "add x1, sp, #8\n"
        "bl init_main\n"
        "mov x0, #0\n"
        "mov x8, #93\n"
        "svc #0\n"
    );
}

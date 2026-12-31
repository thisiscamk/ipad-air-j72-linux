/*
 * J72 (S5L8960X / iPad Air 1) warm-entry ANS1 Bridge 10 + firmware RAM prep.
 * Exact minimal port of proven v163d do_ansbridge() + do_ansreload():
 *   1. Restores the 8 Bridge 10 (0x208000000) fabric registers cleared by iOS S2R.
 *   2. Reloads clean ANS1 cold-boot firmware into 0x83f800000 (8 MiB), preserving
 *      the live 208-byte per-device STKG TLV at +0x4a000 and zeroing .bss.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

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

static int mmio_wr32(int memfd, uint64_t pa, uint32_t val)
{
    uint64_t page = pa & ~0xfffULL;
    size_t off = (size_t)(pa & 0xfffULL);
    void *m = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, (off_t)page);
    if (m == MAP_FAILED) {
        fprintf(stderr, "ANS1_PREP ERR mmap %#llx: %s\n", (unsigned long long)pa, strerror(errno));
        return -1;
    }
    volatile uint32_t *reg = (volatile uint32_t *)((char *)m + off);
    uint32_t before = *reg;
    *reg = val;
    __asm__ volatile("dsb sy" ::: "memory");
    uint32_t after = *reg;
    printf("BRIDGE10 %#llx: %#010x -> %#010x\n", (unsigned long long)pa, before, after);
    munmap(m, 4096);
    return 0;
}

static int pmic_i2c_read1(int fd, uint16_t reg, uint8_t *out)
{
    uint8_t addr[2] = { (uint8_t)(reg >> 8), (uint8_t)(reg & 0xff) };
    struct i2c_msg msgs[2] = {
        { .addr = 0x3c, .flags = 0, .len = 2, .buf = addr },
        { .addr = 0x3c, .flags = I2C_M_RD, .len = 1, .buf = out },
    };
    struct i2c_rdwr_ioctl_data req = { .msgs = msgs, .nmsgs = 2 };
    return ioctl(fd, I2C_RDWR, &req) == 2 ? 0 : -errno;
}

static int pmic_i2c_write1(int fd, uint16_t reg, uint8_t val)
{
    uint8_t data[3] = { (uint8_t)(reg >> 8), (uint8_t)(reg & 0xff), val };
    struct i2c_msg msg = { .addr = 0x3c, .flags = 0, .len = 3, .buf = data };
    struct i2c_rdwr_ioctl_data req = { .msgs = &msg, .nmsgs = 1 };
    return ioctl(fd, I2C_RDWR, &req) == 1 ? 0 : -errno;
}

static int write_sysfs(const char *path, const char *val)
{
    int fd = open(path, O_WRONLY);
    if (fd < 0)
        return -errno;
    ssize_t n = write(fd, val, strlen(val));
    int e = (n < 0) ? -errno : 0;
    close(fd);
    return e;
}

static int do_pmic_prep(void)
{
    int bus = -1;
    char p[128];
    struct stat st;
    for (int n = 0; n <= 7; n++) {
        snprintf(p, sizeof(p), "/sys/bus/i2c/devices/%d-003c", n);
        if (stat(p, &st) == 0) {
            bus = n;
            break;
        }
    }
    if (bus < 0) {
        fprintf(stderr, "PMIC_PREP ERR no i2c 0x3c device\n");
        return 1;
    }
    snprintf(p, sizeof(p), "/dev/i2c-%d", bus);
    int fd = open(p, O_RDWR);
    if (fd < 0 && errno == ENOENT) {
        mknod(p, S_IFCHR | 0600, makedev(89, (unsigned)bus));
        fd = open(p, O_RDWR);
    }
    if (fd < 0) {
        perror("open /dev/i2c");
        return 2;
    }

    uint8_t wifi_pre = 0, wifi_post = 0;
    int wrc = pmic_i2c_read1(fd, 0x0403, &wifi_pre);
    wifi_post = wifi_pre;
    if (wrc == 0 && wifi_pre == 0x0b) {
        wrc = pmic_i2c_write1(fd, 0x0403, 0x09);
        if (wrc == 0) {
            usleep(50000);
            wrc = pmic_i2c_read1(fd, 0x0403, &wifi_post);
        }
    }

    int bp_rc = write_sysfs("/sys/class/backlight/20a110000.i2c:pmic@3c:backlight@600/bl_power", "0\n");
    int bl_rc = write_sysfs("/sys/class/backlight/20a110000.i2c:pmic@3c:backlight@600/brightness", "1500\n");
    int wled4 = pmic_i2c_write1(fd, 0x0604, 0x3f);
    int wled5 = pmic_i2c_write1(fd, 0x0605, 0x05);
    close(fd);

    int memfd = open("/dev/mem", O_RDWR | O_SYNC);
    int dwi_rc = -1;
    if (memfd >= 0) {
        void *m = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, 0x20e200000ULL);
        close(memfd);
        if (m != MAP_FAILED) {
            volatile uint32_t *dwi = (volatile uint32_t *)m;
            dwi[0x14 / 4] = 0xa0000000U | 1500U;
            __asm__ volatile("dsb sy" ::: "memory");
            dwi[0x10 / 4] = 0x71U;
            __asm__ volatile("dsb sy" ::: "memory");
            dwi_rc = -ETIMEDOUT;
            for (int i = 0; i < 50; i++) {
                if ((dwi[0x10 / 4] & 1U) == 0) {
                    dwi_rc = 0;
                    break;
                }
                usleep(100);
            }
            munmap(m, 4096);
        }
    }

    printf("PMIC_PREP bus=%d wifi=0x%02x->0x%02x(rc=%d) bp=%d bl=%d wled=%d/%d dwi=%d\n",
           bus, wifi_pre, wifi_post, wrc, bp_rc, bl_rc, wled4, wled5, dwi_rc);
    return (wled4 || wled5 || dwi_rc) ? 3 : 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--pmic-prep") == 0)
        return do_pmic_prep();

    const char *fw_path = argc > 1 ? argv[1] : "/ans1_clean.bin";
    int memfd = open("/dev/mem", O_RDWR | O_SYNC);
    if (memfd < 0) {
        perror("open /dev/mem");
        return 1;
    }

    for (size_t i = 0; i < sizeof(bridge10_writes) / sizeof(bridge10_writes[0]); i++) {
        if (mmio_wr32(memfd, bridge10_writes[i].pa, bridge10_writes[i].val) != 0) {
            close(memfd);
            return 2;
        }
    }

    int fwfd = open(fw_path, O_RDONLY);
    if (fwfd < 0) {
        perror("open ans1_clean.bin");
        close(memfd);
        return 3;
    }

    const uint64_t ans_pa = 0x83f800000ULL;
    const size_t ans_len = 0x800000UL;
    const size_t text_sz = 0x4a000UL;
    const size_t tlv_sz = 0xd0UL;
    const size_t fw_sz = 0x621c4UL;

    void *map = mmap(NULL, ans_len, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, (off_t)ans_pa);
    close(memfd);
    if (map == MAP_FAILED) {
        perror("mmap 0x83f800000");
        close(fwfd);
        return 4;
    }

    volatile uint32_t *ram = (volatile uint32_t *)map;
    uint32_t saved_tlv[0xd0 / 4];
    for (size_t i = 0; i < tlv_sz / 4; i++)
        saved_tlv[i] = ram[(text_sz / 4) + i];

    printf("ANS1_LIVE text0=%#010x stkg=%#010x soc=%#010x rhs0=%#010x\n",
           ram[0], saved_tlv[0], saved_tlv[5], saved_tlv[46]);
    if (saved_tlv[0] != 0x53544b47U) {
        fprintf(stderr, "ANS1_PREP ERR live TLV magic != STKG (0x53544b47); aborting\n");
        munmap(map, ans_len);
        close(fwfd);
        return 5;
    }

    uint32_t buf[1024];
    size_t pos = 0;
    size_t text_diffs = 0;
    while (pos < fw_sz) {
        size_t want = fw_sz - pos;
        if (want > sizeof(buf))
            want = sizeof(buf);
        size_t got = 0;
        while (got < want) {
            ssize_t r = read(fwfd, (char *)buf + got, want - got);
            if (r <= 0)
                break;
            got += (size_t)r;
        }
        if (got != want) {
            fprintf(stderr, "ANS1_PREP ERR short read at %#zx\n", pos);
            munmap(map, ans_len);
            close(fwfd);
            return 6;
        }
        for (size_t i = 0; i < want / 4; i++) {
            size_t woff = (pos / 4) + i;
            if (woff < text_sz / 4) {
                if (ram[woff] != buf[i])
                    text_diffs++;
                ram[woff] = buf[i];
            } else if (woff >= (text_sz + tlv_sz) / 4) {
                ram[woff] = buf[i];
            }
        }
        pos += want;
    }
    close(fwfd);

    for (size_t i = 0; i < tlv_sz / 4; i++)
        ram[(text_sz / 4) + i] = saved_tlv[i];
    for (size_t woff = fw_sz / 4; woff < ans_len / 4; woff++)
        ram[woff] = 0;
    __asm__ volatile("dsb sy" ::: "memory");

    printf("ANS1_PREP_OK text_diffs=%zu post_stkg=%#010x post_stack0=%#010x\n",
           text_diffs, ram[text_sz / 4], ram[(text_sz + tlv_sz) / 4]);
    munmap(map, ans_len);
    return 0;
}

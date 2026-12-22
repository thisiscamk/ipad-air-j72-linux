#include "attempt_lock.h"

#ifdef BO_DARWIN_FREESTANDING
#include <stdint.h>
typedef long long bo_off_t;
typedef unsigned int bo_uid_t;
typedef unsigned int bo_gid_t;
typedef unsigned short bo_mode_t;
typedef int bo_dev_t;
typedef unsigned short bo_nlink_t;
typedef long long bo_blkcnt_t;
typedef int bo_blksize_t;
struct bo_timespec { long tv_sec; long tv_nsec; };
struct bo_stat {
    bo_dev_t st_dev;
    bo_mode_t st_mode;
    bo_nlink_t st_nlink;
    uint64_t st_ino;
    bo_uid_t st_uid;
    bo_gid_t st_gid;
    bo_dev_t st_rdev;
    struct bo_timespec st_atimespec;
    struct bo_timespec st_mtimespec;
    struct bo_timespec st_ctimespec;
    struct bo_timespec st_birthtimespec;
    bo_off_t st_size;
    bo_blkcnt_t st_blocks;
    bo_blksize_t st_blksize;
    uint32_t st_flags;
    uint32_t st_gen;
    int32_t st_lspare;
    int64_t st_qspare[2];
};
_Static_assert(sizeof(struct bo_stat) == 144,
    "Darwin 18 arm64 stat layout changed");
extern int open(const char *, int, ...);
extern int close(int);
extern int fstat(int, struct bo_stat *);
extern bo_uid_t geteuid(void);
extern int flock(int, int);
#define BO_O_RDWR 0x0002
#define BO_O_CREAT 0x0200
#define BO_O_NOFOLLOW 0x0100
#define BO_O_CLOEXEC 0x1000000
#define BO_S_IFMT 0170000
#define BO_S_IFREG 0100000
#define BO_S_IWGRP 0000020
#define BO_S_IWOTH 0000002
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#define bo_stat stat
#define BO_O_RDWR O_RDWR
#define BO_O_CREAT O_CREAT
#define BO_O_NOFOLLOW O_NOFOLLOW
#define BO_O_CLOEXEC O_CLOEXEC
#define BO_S_IFMT S_IFMT
#define BO_S_IFREG S_IFREG
#define BO_S_IWGRP S_IWGRP
#define BO_S_IWOTH S_IWOTH
#endif

#define BO_LOCK_EX 2
#define BO_LOCK_NB 4
#define BO_LOCK_UN 8

static void clear_stat(struct bo_stat *metadata)
{
    unsigned char *bytes = (unsigned char *)metadata;
    size_t index;
    for (index = 0; index < sizeof(*metadata); ++index) bytes[index] = 0;
}

static void set_error(char *output, size_t capacity, const char *message)
{
    size_t index = 0;
    if (output == 0 || capacity == 0) return;
    while (message[index] != 0 && index + 1 < capacity) {
        output[index] = message[index];
        ++index;
    }
    output[index] = 0;
}

void bo_attempt_lock_init(struct bo_attempt_lock *lock)
{
    if (lock != 0) lock->descriptor = -1;
}

int bo_attempt_lock_acquire_path(struct bo_attempt_lock *lock,
    const char *path, char *error, size_t error_bytes)
{
    struct bo_stat metadata;
    int descriptor;
    set_error(error, error_bytes, "invalid handoff lock arguments");
    if (lock == 0 || path == 0 || path[0] != '/' || lock->descriptor != -1)
        return -1;
    descriptor = open(path,
        BO_O_RDWR | BO_O_CREAT | BO_O_NOFOLLOW | BO_O_CLOEXEC, 0600);
    if (descriptor < 0) {
        set_error(error, error_bytes, "cannot open fixed handoff lock");
        return -1;
    }
    clear_stat(&metadata);
    if (fstat(descriptor, &metadata) != 0 ||
        (metadata.st_mode & BO_S_IFMT) != BO_S_IFREG ||
        metadata.st_uid != geteuid() ||
        (metadata.st_mode & (BO_S_IWGRP | BO_S_IWOTH)) != 0) {
        close(descriptor);
        set_error(error, error_bytes, "handoff lock metadata is unsafe");
        return -1;
    }
    if (flock(descriptor, BO_LOCK_EX | BO_LOCK_NB) != 0) {
        close(descriptor);
        set_error(error, error_bytes, "another handoff attempt is active");
        return -1;
    }
    lock->descriptor = descriptor;
    set_error(error, error_bytes, "exclusive handoff attempt lock acquired");
    return 0;
}

int bo_attempt_lock_release(struct bo_attempt_lock *lock)
{
    int descriptor, unlock_result, close_result;
    if (lock == 0 || lock->descriptor < 0) return -1;
    descriptor = lock->descriptor;
    lock->descriptor = -1;
    unlock_result = flock(descriptor, BO_LOCK_UN);
    close_result = close(descriptor);
    return unlock_result == 0 && close_result == 0 ? 0 : -1;
}

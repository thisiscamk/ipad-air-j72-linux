#include "plugin_loader.h"
#include "../common/handoff_manifest.h"
#include "../common/boot_asset.h"
#include "../common/sha256.h"

typedef long ssize_t;
typedef long long off_t;
typedef unsigned int uid_t;
typedef unsigned int gid_t;
typedef unsigned short mode_t;
typedef int dev_t;
typedef unsigned short nlink_t;
typedef long long blkcnt_t;
typedef int blksize_t;

struct bo_timespec { long tv_sec; long tv_nsec; };
struct bo_darwin_stat {
    dev_t st_dev;
    mode_t st_mode;
    nlink_t st_nlink;
    uint64_t st_ino;
    uid_t st_uid;
    gid_t st_gid;
    dev_t st_rdev;
    struct bo_timespec st_atimespec;
    struct bo_timespec st_mtimespec;
    struct bo_timespec st_ctimespec;
    struct bo_timespec st_birthtimespec;
    off_t st_size;
    blkcnt_t st_blocks;
    blksize_t st_blksize;
    uint32_t st_flags;
    uint32_t st_gen;
    int32_t st_lspare;
    int64_t st_qspare[2];
};

_Static_assert(sizeof(struct bo_darwin_stat) == 144,
    "Darwin 18 arm64 stat layout changed");

extern int open(const char *, int, ...);
extern ssize_t read(int, void *, size_t);
extern int close(int);
extern int fstat(int, struct bo_darwin_stat *);
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int dlclose(void *);
extern int memcmp(const void *, const void *, size_t);
extern void *memset(void *, int, size_t);
extern int snprintf(char *, size_t, const char *, ...);

#define O_RDONLY 0x0000
#define O_NOFOLLOW 0x0100
#define O_DIRECTORY 0x100000
#define O_CLOEXEC 0x1000000
#define S_IFMT 0170000
#define S_IFDIR 0040000
#define S_IFREG 0100000
#define S_IWGRP 0000020
#define S_IWOTH 0000002
#define RTLD_NOW 0x2
#define RTLD_LOCAL 0x4

static int secure_metadata(int descriptor, mode_t kind,
                           struct bo_darwin_stat *metadata,
                           char *message, size_t bytes) {
    memset(metadata, 0, sizeof(*metadata));
    if (fstat(descriptor, metadata) != 0) {
        snprintf(message, bytes, "Cannot inspect sealed handoff artifact");
        return -1;
    }
    if ((metadata->st_mode & S_IFMT) != kind || metadata->st_uid != 0 ||
        (metadata->st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        snprintf(message, bytes,
            "Handoff artifact must be root-owned and not writable");
        return -1;
    }
    return 0;
}

static int open_secure(const char *path, int kind,
                       struct bo_darwin_stat *metadata,
                       char *message, size_t bytes) {
    int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC;
    if (kind == S_IFDIR)
        flags |= O_DIRECTORY;
    int descriptor = open(path, flags);
    if (descriptor < 0) {
        snprintf(message, bytes, "Sealed handoff is not installed");
        return -1;
    }
    if (secure_metadata(descriptor, (mode_t)kind, metadata, message, bytes)) {
        close(descriptor);
        return -1;
    }
    return descriptor;
}

static int read_manifest(struct bo_handoff_manifest *manifest,
                         char *message, size_t bytes) {
    struct bo_darwin_stat directory_metadata, manifest_metadata;
    unsigned char trailing;
    int directory = open_secure(BO_HANDOFF_DIRECTORY, S_IFDIR,
        &directory_metadata, message, bytes);
    if (directory < 0)
        return -1;
    close(directory);
    int descriptor = open_secure(BO_HANDOFF_MANIFEST_PATH, S_IFREG,
        &manifest_metadata, message, bytes);
    if (descriptor < 0)
        return -1;
    ssize_t got = read(descriptor, manifest, sizeof(*manifest));
    ssize_t extra = got == (ssize_t)sizeof(*manifest) ?
        read(descriptor, &trailing, 1) : -1;
    close(descriptor);
    if (got != (ssize_t)sizeof(*manifest) || extra != 0 ||
        manifest_metadata.st_size != (off_t)sizeof(*manifest) ||
        manifest->magic != BO_HANDOFF_MANIFEST_MAGIC ||
        manifest->version != BO_HANDOFF_MANIFEST_VERSION ||
        manifest->bytes != sizeof(*manifest)) {
        snprintf(message, bytes, "Handoff manifest is invalid");
        return -1;
    }
    for (size_t index = 0; index < sizeof(manifest->reserved); ++index) {
        if (manifest->reserved[index] != 0) {
            snprintf(message, bytes, "Handoff manifest reserved data is set");
            return -1;
        }
    }
    return 0;
}

static int verify_sealed_file(const char *path, uint64_t expected_bytes,
                              const uint8_t expected_sha256[32],
                              uint64_t maximum_bytes, uint8_t digest[32],
                              const char *subject, char *message, size_t bytes) {
    struct bo_darwin_stat metadata;
    struct bo_sha256 sha;
    unsigned char buffer[4096];
    uint64_t total = 0;
    int descriptor = open_secure(path, S_IFREG, &metadata, message, bytes);
    if (descriptor < 0)
        return -1;
    if (expected_bytes == 0 || expected_bytes > maximum_bytes ||
        metadata.st_size <= 0 || (uint64_t)metadata.st_size != expected_bytes) {
        close(descriptor);
        snprintf(message, bytes, "%s size differs from manifest", subject);
        return -1;
    }
    bo_sha256_init(&sha);
    for (;;) {
        ssize_t got = read(descriptor, buffer, sizeof(buffer));
        if (got < 0) {
            close(descriptor);
            snprintf(message, bytes, "Cannot read sealed %s", subject);
            return -1;
        }
        if (got == 0)
            break;
        bo_sha256_update(&sha, buffer, (size_t)got);
        total += (uint64_t)got;
    }
    close(descriptor);
    bo_sha256_final(&sha, digest);
    if (total != expected_bytes || memcmp(digest, expected_sha256, 32) != 0) {
        snprintf(message, bytes, "%s hash differs from manifest", subject);
        return -1;
    }
    return 0;
}

int bo_plugin_verify_files(uint8_t digest[32], char *message, size_t bytes) {
    struct bo_handoff_manifest manifest;
    struct bo_darwin_stat directory_metadata;
    uint8_t asset_manifest_digest[32], asset_digest[32];
    if (read_manifest(&manifest, message, bytes))
        return -1;
    int directory = open_secure(BO_HANDOFF_PLUGIN_DIRECTORY, S_IFDIR,
        &directory_metadata, message, bytes);
    if (directory < 0)
        return -1;
    close(directory);
    if (manifest.asset_manifest_bytes != BO_BOOT_ASSET_MANIFEST_BYTES) {
        snprintf(message, bytes, "Boot-asset manifest size differs");
        return -1;
    }
    if (verify_sealed_file(BO_HANDOFF_PLUGIN_PATH, manifest.plugin_bytes,
            manifest.plugin_sha256, 64U * 1024U * 1024U, digest,
            "handoff plug-in", message, bytes) ||
        verify_sealed_file(BO_HANDOFF_ASSET_MANIFEST_PATH,
            manifest.asset_manifest_bytes, manifest.asset_manifest_sha256,
            BO_BOOT_ASSET_MANIFEST_BYTES, asset_manifest_digest,
            "boot-asset manifest", message, bytes) ||
        verify_sealed_file(BO_HANDOFF_ASSET_PATH, manifest.asset_bytes,
            manifest.asset_sha256, BO_BOOT_ASSET_MAX_BYTES, asset_digest,
            "boot asset", message, bytes)) return -1;
    snprintf(message, bytes, "J72 verified; sealed handoff hash matches");
    return 0;
}

int bo_plugin_open(struct bo_loaded_plugin *plugin,
                   char *message, size_t bytes) {
    const struct bo_handoff_descriptor *descriptor;
    memset(plugin, 0, sizeof(*plugin));
    if (bo_plugin_verify_files(plugin->sha256, message, bytes))
        return -1;
    plugin->handle = dlopen(BO_HANDOFF_PLUGIN_PATH, RTLD_NOW | RTLD_LOCAL);
    if (plugin->handle == 0) {
        snprintf(message, bytes, "Sealed handoff plug-in cannot be loaded");
        return -1;
    }
    descriptor = (const struct bo_handoff_descriptor *)
        dlsym(plugin->handle, "bo_handoff_descriptor");
    plugin->prepare = (int (*)(struct bo_handoff_status *))
        dlsym(plugin->handle, "bo_handoff_prepare");
    plugin->execute = (int (*)(struct bo_handoff_status *))
        dlsym(plugin->handle, "bo_handoff_execute");
    if (descriptor == 0 || plugin->prepare == 0 || plugin->execute == 0 ||
        descriptor->magic != BO_HANDOFF_ABI_MAGIC ||
        descriptor->version != BO_HANDOFF_ABI_VERSION ||
        descriptor->bytes != sizeof(*descriptor) ||
        descriptor->status_bytes != sizeof(struct bo_handoff_status)) {
        snprintf(message, bytes, "Handoff plug-in ABI differs");
        bo_plugin_close(plugin);
        return -1;
    }
    for (size_t index = 0;
         index < sizeof(descriptor->reserved) / sizeof(descriptor->reserved[0]);
         ++index) {
        if (descriptor->reserved[index] != 0) {
            snprintf(message, bytes, "Handoff plug-in ABI reserved data is set");
            bo_plugin_close(plugin);
            return -1;
        }
    }
    snprintf(message, bytes, "J72 verified; sealed handoff ABI matches");
    return 0;
}

void bo_plugin_close(struct bo_loaded_plugin *plugin) {
    if (plugin->handle != 0)
        dlclose(plugin->handle);
    memset(plugin, 0, sizeof(*plugin));
}

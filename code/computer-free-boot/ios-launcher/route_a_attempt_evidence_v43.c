#ifndef BO_DARWIN_FREESTANDING
#define _GNU_SOURCE 1
#endif

#include "route_a_attempt_evidence.h"
#include "../common/sha256.h"

#ifdef BO_DARWIN_FREESTANDING
typedef long ssize_t;
typedef long long off_t;
extern int open(const char *, int, ...);
extern ssize_t write(int, const void *, size_t);
extern off_t lseek(int, off_t, int);
extern int fsync(int);
extern int fcntl(int, int, ...);
extern int close(int);
extern int *__error(void);
#define BO_ERRNO (*__error())
#define BO_EINTR 4
#define BO_O_RDONLY 0x0000
#define BO_O_WRONLY 0x0001
#define BO_O_APPEND 0x0008
#define BO_O_CREAT 0x0200
#define BO_O_TRUNC 0x0400
#define BO_O_EXCL 0x0800
#define BO_O_NOFOLLOW 0x0100
#define BO_O_CLOEXEC 0x1000000
#define BO_O_DIRECTORY 0x100000
#define BO_SEEK_END 2
#define BO_F_FULLFSYNC 51
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#define BO_ERRNO errno
#define BO_EINTR EINTR
#define BO_O_RDONLY O_RDONLY
#define BO_O_WRONLY O_WRONLY
#define BO_O_APPEND O_APPEND
#define BO_O_CREAT O_CREAT
#define BO_O_TRUNC O_TRUNC
#define BO_O_EXCL O_EXCL
#define BO_O_NOFOLLOW O_NOFOLLOW
#define BO_O_CLOEXEC O_CLOEXEC
#define BO_O_DIRECTORY O_DIRECTORY
#define BO_SEEK_END SEEK_END
#ifdef F_FULLFSYNC
#define BO_F_FULLFSYNC F_FULLFSYNC
#else
#define BO_F_FULLFSYNC 51
#endif
#endif

#define BO_PATH_BYTES 1024U

static struct bo_route_a_evidence_observer global_observer;

static void clear_bytes(void *pointer, size_t bytes)
{
    uint8_t *output = pointer;
    size_t index;
    if (!pointer) return;
    for (index = 0; index < bytes; ++index) output[index] = 0;
}

static void copy_bytes(void *output, const void *input, size_t bytes)
{
    uint8_t *destination = output;
    const uint8_t *source = input;
    size_t index;
    for (index = 0; index < bytes; ++index) destination[index] = source[index];
}

static int any_nonzero(const uint8_t *bytes, size_t count)
{
    uint8_t combined = 0;
    size_t index;
    for (index = 0; index < count; ++index) combined |= bytes[index];
    return combined != 0;
}

static uint64_t load64(const uint8_t *input)
{
    uint64_t value = 0;
    unsigned index;
    for (index = 0; index < 8U; ++index)
        value |= (uint64_t)input[index] << (index * 8U);
    return value;
}

static uint64_t xor64(const void *data, size_t bytes)
{
    const uint8_t *input = data;
    uint64_t value = 0;
    size_t offset;
    if ((bytes & 7U) != 0) return UINT64_MAX;
    for (offset = 0; offset < bytes; offset += 8U)
        value ^= load64(input + offset);
    return value;
}

static int sync_parent_directory(const char *path)
{
    char parent[BO_PATH_BYTES];
    size_t length = 0, last_slash = 0;
    int descriptor, synced, closed;
    if (!path || path[0] != '/') return -1;
    while (path[length] != 0) {
        if (length + 1 >= sizeof(parent)) return -1;
        if (path[length] == '/') last_slash = length;
        parent[length] = path[length];
        ++length;
    }
    if (length < 2 || path[length - 1] == '/') return -1;
    if (last_slash == 0) {
        parent[0] = '/';
        parent[1] = 0;
    } else parent[last_slash] = 0;
    descriptor = open(parent, BO_O_RDONLY | BO_O_DIRECTORY |
        BO_O_NOFOLLOW | BO_O_CLOEXEC);
    if (descriptor < 0) return -1;
    synced = fsync(descriptor) == 0;
    closed = close(descriptor) == 0;
    return synced && closed ? 0 : -1;
}

static int valid_marker(uint32_t domain, uint32_t phase, uint32_t event)
{
    if (domain < BO_ROUTE_A_EVIDENCE_EXECUTE ||
        domain > BO_ROUTE_A_EVIDENCE_ORCHESTRATOR || phase == 0) return 0;
    return event == BO_ROUTE_A_EVIDENCE_ENTER ||
        event == BO_ROUTE_A_EVIDENCE_RETURN;
}

int bo_route_a_evidence_init(struct bo_route_a_evidence_observer *observer,
    const char *path, uint64_t ios_boot_epoch,
    const uint8_t attempt_nonce[BO_ROUTE_A_EVIDENCE_NONCE_BYTES],
    const uint8_t candidate_identity_sha256[32])
{
    if (!observer || !path || path[0] != '/' || !ios_boot_epoch ||
        !attempt_nonce || !any_nonzero(attempt_nonce,
            BO_ROUTE_A_EVIDENCE_NONCE_BYTES) || !candidate_identity_sha256)
        return -1;
    clear_bytes(observer, sizeof(*observer));
    observer->path = path;
    observer->ios_boot_epoch = ios_boot_epoch;
    copy_bytes(observer->attempt_nonce, attempt_nonce,
        sizeof(observer->attempt_nonce));
    copy_bytes(observer->candidate_identity_sha256,
        candidate_identity_sha256,
        sizeof(observer->candidate_identity_sha256));
    observer->initialized = 1;
    return 0;
}

int bo_route_a_evidence_record(struct bo_route_a_evidence_observer *observer,
    uint32_t domain, uint32_t phase, uint32_t event, uint32_t detail)
{
    struct bo_route_a_evidence_record record;
    struct bo_sha256 hash;
    const uint8_t *source;
    size_t index, offset = 0;
    int descriptor, synced = 0, fullsynced = 0, closed;
    off_t expected;
    if (!observer || !observer->initialized || observer->failed ||
        observer->sequence >= 64U ||
        !valid_marker(domain, phase, event)) return -1;
    clear_bytes(&record, sizeof(record));
    record.magic = BO_ROUTE_A_EVIDENCE_MAGIC;
    record.version = BO_ROUTE_A_EVIDENCE_VERSION;
    record.bytes = sizeof(record);
    record.sequence = observer->sequence;
    record.ios_boot_epoch = observer->ios_boot_epoch;
    copy_bytes(record.attempt_nonce, observer->attempt_nonce,
        sizeof(record.attempt_nonce));
    for (index = 0; index < sizeof(record.attempt_nonce); ++index)
        record.attempt_nonce_complement[index] =
            (uint8_t)~record.attempt_nonce[index];
    copy_bytes(record.candidate_identity_sha256,
        observer->candidate_identity_sha256,
        sizeof(record.candidate_identity_sha256));
    record.domain = domain;
    record.phase = phase;
    record.event = event;
    record.detail = detail;
    copy_bytes(record.previous_sha256, observer->previous_sha256,
        sizeof(record.previous_sha256));
    bo_sha256_init(&hash);
    bo_sha256_update(&hash, &record, sizeof(record));
    bo_sha256_final(&hash, record.record_sha256);
    record.record_xor64 = xor64(&record,
        offsetof(struct bo_route_a_evidence_record, record_xor64));
    record.record_xor64_complement = ~record.record_xor64;

    if (observer->sequence == 0) {
        descriptor = open(observer->path, BO_O_WRONLY | BO_O_CREAT |
            BO_O_TRUNC | BO_O_NOFOLLOW | BO_O_CLOEXEC, 0600);
    } else {
        descriptor = open(observer->path, BO_O_WRONLY | BO_O_APPEND |
            BO_O_NOFOLLOW | BO_O_CLOEXEC);
    }
    if (descriptor < 0) goto fail;
    expected = (off_t)(observer->sequence * sizeof(record));
    if (lseek(descriptor, 0, BO_SEEK_END) != expected) {
        (void)close(descriptor);
        goto fail;
    }
    source = (const uint8_t *)&record;
    while (offset < sizeof(record)) {
        ssize_t written = write(descriptor, source + offset,
            sizeof(record) - offset);
        if (written < 0 && BO_ERRNO == BO_EINTR) continue;
        if (written <= 0) break;
        offset += (size_t)written;
    }
    if (offset == sizeof(record) && fsync(descriptor) == 0) synced = 1;
    if (synced && fcntl(descriptor, BO_F_FULLFSYNC) == 0) fullsynced = 1;
    closed = close(descriptor) == 0;
    if (!synced || !fullsynced || !closed ||
        (observer->sequence == 0 &&
         sync_parent_directory(observer->path) != 0)) goto fail;
    copy_bytes(observer->previous_sha256, record.record_sha256,
        sizeof(observer->previous_sha256));
    ++observer->sequence;
    return 0;
fail:
    observer->failed = 1;
    return -1;
}

int bo_route_a_evidence_global_init(const char *path, uint64_t ios_boot_epoch,
    const uint8_t attempt_nonce[BO_ROUTE_A_EVIDENCE_NONCE_BYTES],
    const uint8_t candidate_identity_sha256[32])
{
    return bo_route_a_evidence_init(&global_observer, path, ios_boot_epoch,
        attempt_nonce, candidate_identity_sha256);
}

int bo_route_a_evidence_global_record(uint32_t domain, uint32_t phase,
    uint32_t event, uint32_t detail)
{
    return bo_route_a_evidence_record(&global_observer,
        domain, phase, event, detail);
}

int bo_route_a_evidence_orchestrator_record(uint32_t phase,
    uint32_t event, uint32_t detail)
{
    return bo_route_a_evidence_global_record(
        BO_ROUTE_A_EVIDENCE_ORCHESTRATOR, phase, event, detail);
}

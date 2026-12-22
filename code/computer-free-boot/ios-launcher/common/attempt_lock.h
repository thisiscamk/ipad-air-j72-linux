#ifndef BOOT_OMARCHY_ATTEMPT_LOCK_H
#define BOOT_OMARCHY_ATTEMPT_LOCK_H

#include <stddef.h>

#define BO_ATTEMPT_LOCK_PATH "/var/run/boot-omarchy.handoff.lock"

struct bo_attempt_lock {
    int descriptor;
};

void bo_attempt_lock_init(struct bo_attempt_lock *lock);
int bo_attempt_lock_acquire_path(struct bo_attempt_lock *lock,
    const char *path, char *error, size_t error_bytes);
int bo_attempt_lock_release(struct bo_attempt_lock *lock);

#endif

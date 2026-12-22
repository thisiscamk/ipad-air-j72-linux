#ifndef BOOT_OMARCHY_PLUGIN_LOADER_H
#define BOOT_OMARCHY_PLUGIN_LOADER_H

#include <stddef.h>
#include "../common/handoff_plugin.h"
#include "../common/boot_asset_files.h"

#define BO_HANDOFF_DIRECTORY "/var/db/boot-omarchy"
#define BO_HANDOFF_MANIFEST_PATH BO_HANDOFF_DIRECTORY "/handoff.manifest"
#define BO_HANDOFF_PLUGIN_DIRECTORY BO_BOOT_ASSET_DIRECTORY
#define BO_HANDOFF_PLUGIN_PATH BO_HANDOFF_PLUGIN_DIRECTORY "/boot-omarchy-handoff.dylib"
#define BO_HANDOFF_ASSET_MANIFEST_PATH BO_BOOT_ASSET_MANIFEST_PATH
#define BO_HANDOFF_ASSET_PATH BO_BOOT_ASSET_IMAGE_PATH

struct bo_loaded_plugin {
    void *handle;
    int (*prepare)(struct bo_handoff_status *);
    int (*execute)(struct bo_handoff_status *);
    uint8_t sha256[32];
};

/* Verification is read-only and does not load or execute plug-in code. */
int bo_plugin_verify_files(uint8_t digest[32], char *message, size_t bytes);
int bo_plugin_open(struct bo_loaded_plugin *plugin, char *message, size_t bytes);
void bo_plugin_close(struct bo_loaded_plugin *plugin);

#endif

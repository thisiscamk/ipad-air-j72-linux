#ifndef BOOT_OMARCHY_PROTOCOL_H
#define BOOT_OMARCHY_PROTOCOL_H

#include <stdint.h>

#define BO_MAGIC 0x424f4d41U /* BOMA */
#define BO_PROTOCOL_VERSION 1U
#define BO_MESSAGE_BYTES 192U

enum bo_command {
    BO_COMMAND_STATUS = 1,
    BO_COMMAND_BOOT = 2,
};

enum bo_result {
    BO_RESULT_OK = 0,
    BO_RESULT_BAD_REQUEST = 1,
    BO_RESULT_WRONG_DEVICE = 2,
    BO_RESULT_WRONG_BUILD = 3,
    BO_RESULT_NOT_ROOT = 4,
    BO_RESULT_NOT_ARMED = 5,
    BO_RESULT_BUSY = 6,
    BO_RESULT_INTERNAL = 7,
};

struct bo_message {
    uint32_t magic;
    uint16_t version;
    uint16_t bytes;
    uint32_t command;
    uint32_t result;
    uint32_t flags;
    uint32_t reserved;
    char text[168];
};

_Static_assert(sizeof(struct bo_message) == BO_MESSAGE_BYTES,
    "boot protocol layout changed");

#endif

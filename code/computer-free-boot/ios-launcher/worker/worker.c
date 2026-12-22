#include "../common/protocol.h"
#include "plugin_loader.h"
#ifdef BO_QUALIFICATION_ONCE
#include "../common/qualification_once.h"
#ifndef BO_QUALIFICATION_PLAN_SHA256
#error qualification worker requires an exact plan digest
#endif
#endif

/* Kept freestanding so devbox can build the iOS 12 worker without copying a
 * proprietary SDK into the repository.  These are stable Darwin 18 ABIs. */
typedef __SIZE_TYPE__ size_t;
typedef long ssize_t;
typedef unsigned int uid_t;
typedef unsigned int gid_t;
typedef unsigned char sa_family_t;
typedef unsigned int socklen_t;
typedef void (*signal_handler_t)(int);
struct sockaddr { uint8_t sa_len; sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_un {
    uint8_t sun_len;
    sa_family_t sun_family;
    char sun_path[104];
};
extern int socket(int, int, int);
extern int bind(int, const struct sockaddr *, socklen_t);
extern int listen(int, int);
extern int accept(int, struct sockaddr *, socklen_t *);
extern ssize_t recv(int, void *, size_t, int);
extern ssize_t send(int, const void *, size_t, int);
extern int close(int);
extern int unlink(const char *);
extern int chmod(const char *, unsigned short);
extern int chown(const char *, uid_t, gid_t);
extern uid_t geteuid(void);
extern int sysctlbyname(const char *, void *, size_t *, void *, size_t);
extern signal_handler_t signal(int, signal_handler_t);
extern int *__error(void);
extern int getpeereid(int, uid_t *, gid_t *);
extern void *memset(void *, int, size_t);
extern char *strncpy(char *, const char *, size_t);
extern int strcmp(const char *, const char *);
extern int snprintf(char *, size_t, const char *, ...);

#define errno (*__error())
#define AF_UNIX 1
#define SOCK_STREAM 1
#define MSG_WAITALL 0x40
#define EINTR 4
#define SIGINT 2
#define SIGTERM 15
#ifndef NULL
#define NULL ((void *)0)
#endif
typedef int sig_atomic_t;

#define SOCKET_PATH "/var/run/boot-omarchy.sock"
static volatile sig_atomic_t stopping;

static void stop_handler(int signo) {
    (void)signo;
    stopping = 1;
}

static int exact_sysctl(const char *name, const char *expected) {
    char value[128] = {0};
    size_t bytes = sizeof(value);
    if (sysctlbyname(name, value, &bytes, NULL, 0) != 0 || bytes == 0)
        return 0;
    value[sizeof(value) - 1] = 0;
    return strcmp(value, expected) == 0;
}

static void reply(struct bo_message *message, uint32_t result,
                  const char *text) {
    memset(message, 0, sizeof(*message));
    message->magic = BO_MAGIC;
    message->version = BO_PROTOCOL_VERSION;
    message->bytes = sizeof(*message);
    message->result = result;
    if (text != NULL) {
        strncpy(message->text, text, sizeof(message->text) - 1);
        message->text[sizeof(message->text) - 1] = 0;
    }
}

static uint32_t readiness(char *text, size_t bytes) {
    uint8_t digest[32];
    if (geteuid() != 0) {
        snprintf(text, bytes, "Root worker is not running as root");
        return BO_RESULT_NOT_ROOT;
    }
    if (!exact_sysctl("hw.machine", "iPad4,2")) {
        snprintf(text, bytes, "This launcher supports iPad4,2 only");
        return BO_RESULT_WRONG_DEVICE;
    }
    if (!exact_sysctl("kern.osversion", "16H81") ||
        !exact_sysctl("kern.osrelease", "18.7.0")) {
        snprintf(text, bytes, "Expected iOS 12.5.7 build 16H81");
        return BO_RESULT_WRONG_BUILD;
    }
    if (bo_plugin_verify_files(digest, text, bytes) != 0) {
        return BO_RESULT_NOT_ARMED;
    }
#ifdef BO_QUALIFICATION_ONCE
    {
        int qualification_state = bo_qualification_once_status();
        if (qualification_state > 0) {
            snprintf(text, bytes, "Qualification attempt already consumed");
            return BO_RESULT_BUSY;
        }
        if (qualification_state < 0) {
            snprintf(text, bytes, "Qualification attempt state is unsafe");
            return BO_RESULT_NOT_ARMED;
        }
        snprintf(text, bytes, "One qualification attempt is ready");
    }
#endif
    return BO_RESULT_OK;
}

static uint32_t boot_handoff(char *text, size_t bytes) {
    struct bo_loaded_plugin plugin;
    struct bo_handoff_status status;
    size_t index;
    if (bo_plugin_open(&plugin, text, bytes) != 0)
        return BO_RESULT_NOT_ARMED;
#ifdef BO_QUALIFICATION_ONCE
    if (bo_qualification_once_consume(BO_QUALIFICATION_PLAN_SHA256) != 0) {
        snprintf(text, bytes, "Qualification attempt cannot be consumed safely");
        bo_plugin_close(&plugin);
        return BO_RESULT_BUSY;
    }
#endif
    memset(&status, 0, sizeof(status));
    status.magic = BO_HANDOFF_ABI_MAGIC;
    status.version = BO_HANDOFF_ABI_VERSION;
    status.bytes = sizeof(status);
    for (index = 0; index < sizeof(status.plugin_sha256); ++index)
        status.plugin_sha256[index] = plugin.sha256[index];
    if (plugin.prepare(&status) != 0 ||
        status.magic != BO_HANDOFF_ABI_MAGIC ||
        status.version != BO_HANDOFF_ABI_VERSION ||
        status.bytes != sizeof(status) ||
        status.phase != BO_HANDOFF_STAGED || status.result != 0) {
        status.message[sizeof(status.message) - 1] = 0;
        snprintf(text, bytes, "Handoff preparation refused: %s",
            status.message[0] ? status.message : "invalid plug-in status");
        bo_plugin_close(&plugin);
        return BO_RESULT_INTERNAL;
    }
#ifdef BO_QUALIFICATION_ONCE
    if (status.boot_epoch == 0 ||
        bo_qualification_once_stage(BO_QUALIFICATION_PLAN_SHA256,
            plugin.sha256, status.boot_epoch) != 0) {
        snprintf(text, bytes,
            "Prepared qualification evidence cannot be staged safely");
        bo_plugin_close(&plugin);
        return BO_RESULT_INTERNAL;
    }
#endif
    /* Success is terminal and does not return a socket response.  A return
     * from execute is always an error, even if the plug-in returned zero. */
    (void)plugin.execute(&status);
    status.message[sizeof(status.message) - 1] = 0;
    snprintf(text, bytes, "Terminal handoff returned: %s",
        status.message[0] ? status.message : "no diagnostic");
    bo_plugin_close(&plugin);
    return BO_RESULT_INTERNAL;
}

static void serve(int client) {
    struct bo_message request;
    struct bo_message response;
    uid_t peer_uid = (uid_t)-1;
    gid_t peer_gid = (gid_t)-1;
    if (getpeereid(client, &peer_uid, &peer_gid) != 0 || peer_uid != 501) {
        reply(&response, BO_RESULT_BAD_REQUEST, "Unauthorized local client");
        (void)send(client, &response, sizeof(response), 0);
        return;
    }
    (void)peer_gid;
    ssize_t got = recv(client, &request, sizeof(request), MSG_WAITALL);
    if (got != (ssize_t)sizeof(request) || request.magic != BO_MAGIC ||
        request.version != BO_PROTOCOL_VERSION ||
        request.bytes != sizeof(request) || request.flags != 0 ||
        request.reserved != 0 || request.text[0] != 0) {
        reply(&response, BO_RESULT_BAD_REQUEST, "Invalid request");
    } else {
        char text[168] = {0};
        uint32_t result = readiness(text, sizeof(text));
        if (request.command == BO_COMMAND_STATUS) {
            reply(&response, result, text);
        } else if (request.command == BO_COMMAND_BOOT) {
            if (result != BO_RESULT_OK) {
                reply(&response, result, text);
            } else {
                uint32_t boot_result = boot_handoff(text, sizeof(text));
                reply(&response, boot_result, text);
            }
        } else {
            reply(&response, BO_RESULT_BAD_REQUEST, "Unknown command");
        }
    }
    (void)send(client, &response, sizeof(response), 0);
}

int main(void) {
    signal(SIGTERM, stop_handler);
    signal(SIGINT, stop_handler);
    unlink(SOCKET_PATH);
    int server = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server < 0)
        return 10;
    struct sockaddr_un address;
    memset(&address, 0, sizeof(address));
    address.sun_len = sizeof(address);
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, SOCKET_PATH, sizeof(address.sun_path) - 1);
    if (bind(server, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        chown(SOCKET_PATH, 0, 501) != 0 ||
        chmod(SOCKET_PATH, 0660) != 0 || listen(server, 2) != 0) {
        close(server);
        unlink(SOCKET_PATH);
        return 11;
    }
    while (!stopping) {
        int client = accept(server, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        serve(client);
        close(client);
    }
    close(server);
    unlink(SOCKET_PATH);
    return 0;
}

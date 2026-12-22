#ifndef BOOT_OMARCHY_DARWIN_SOCKET_H
#define BOOT_OMARCHY_DARWIN_SOCKET_H

#include <stdint.h>
typedef __SIZE_TYPE__ size_t;
typedef long ssize_t;
typedef unsigned char sa_family_t;
typedef unsigned int socklen_t;
struct sockaddr { uint8_t sa_len; sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_un {
    uint8_t sun_len;
    sa_family_t sun_family;
    char sun_path[104];
};
extern int socket(int, int, int);
extern int connect(int, const struct sockaddr *, socklen_t);
extern ssize_t recv(int, void *, size_t, int);
extern ssize_t send(int, const void *, size_t, int);
extern int close(int);
extern char *strncpy(char *, const char *, size_t);
#define AF_UNIX 1
#define SOCK_STREAM 1
#define MSG_WAITALL 0x40

#endif

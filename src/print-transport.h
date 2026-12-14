/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef EPSON_PRINT_TRANSPORT_H
#define EPSON_PRINT_TRANSPORT_H
#include "operation-lock.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>

#define EPSON_PRINT_SOCKET EPSON_RUNTIME "/print.sock"
#define EPSON_PRINT_VERSION 0x45434231U
#define EPSON_PRINT_CHUNK 8192U
#define EPSON_BACKEND_HOLD 3
#define EPSON_BACKEND_RETRY 6

/* Length-prefixed frames never treat EOF as an acknowledgement, preventing
 * false job completion if the daemon restarts or disconnects mid-transfer.
 */
static int epson_print_io(int fd, void *buffer, size_t size, int sending) {
    char *cursor = buffer;
    while (size) {
        ssize_t count = sending ? send(fd, cursor, size, MSG_NOSIGNAL)
                                : recv(fd, cursor, size, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            if (count == 0) errno = ECONNRESET;
            return -1;
        }
        cursor += count;
        size -= count;
    }
    return 0;
}

static int epson_print_word(int fd, uint32_t *value, int sending) {
    uint32_t wire = sending ? htonl(*value) : 0;
    if (epson_print_io(fd, &wire, sizeof(wire), sending) < 0) return -1;
    if (!sending) *value = ntohl(wire);
    return 0;
}

static int epson_print_reply(int fd, uint32_t value) {
    return epson_print_word(fd, &value, 1);
}

static int epson_print_ack(int fd) {
    uint32_t status;
    if (epson_print_word(fd, &status, 0) < 0) return -1;
    if (status != 0) { errno = EIO; return -1; }
    return 0;
}

static int epson_print_connect(void) {
    struct sockaddr_un address = { .sun_family = AF_UNIX };
    strcpy(address.sun_path, EPSON_PRINT_SOCKET);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        epson_print_reply(fd, EPSON_PRINT_VERSION) < 0 || epson_print_ack(fd) < 0) {
        int error = errno;
        close(fd);
        errno = error;
        return -1;
    }
    return fd;
}

static int epson_print_send(int fd, char *buffer, size_t size) {
    uint32_t length = size;
    if (size > EPSON_PRINT_CHUNK) { errno = EINVAL; return -1; }
    if (epson_print_word(fd, &length, 1) < 0 ||
        (size && epson_print_io(fd, buffer, size, 1) < 0)) return -1;
    return epson_print_ack(fd);
}
#endif

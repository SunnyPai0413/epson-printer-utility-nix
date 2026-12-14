/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef EPSON_PRINT_SESSION_H
#define EPSON_PRINT_SESSION_H
#include "print-transport.h"
#include "ecbteg.h"
#include "cbtd_thread.h"
#include <poll.h>
#include <stdio.h>
#include <sys/stat.h>

static int epson_print_listen(void) {
    struct sockaddr_un address = { .sun_family = AF_UNIX };
    strcpy(address.sun_path, EPSON_PRINT_SOCKET);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    /* Paired with ecbd.pid single-instance locking; never reuse a stale socket. */
    if (unlink(address.sun_path) < 0 && errno != ENOENT) goto failed;
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        chmod(address.sun_path, 0660) < 0 || listen(fd, 4) < 0) goto failed;
    return fd;
failed:
    close(fd);
    return -1;
}

/* The data thread serializes utility FIFO commands and CUPS print sessions,
 * reusing the existing maintenance lock discipline.
 */
static void epson_print_session(P_CBTD_INFO info, int fd) {
    char buffer[EPSON_PRINT_CHUNK];
    uint32_t length;
    int opened = 0;
    size_t delivered = 0;
    struct timeval timeout = { .tv_sec = 120 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    if (epson_print_word(fd, &length, 0) < 0 || length != EPSON_PRINT_VERSION) goto failed;
    set_sysflags(info, ST_JOB_PRINTING);
    wait_sysflags(info, 0, ST_PRT_CONNECT | ST_SYS_DOWN, 30, WAIT_SYS_AND);
    if (!is_sysflags(info, ST_PRT_CONNECT) || is_sysflags(info, ST_SYS_DOWN | ST_JOB_CANCEL)) goto failed;
    /* Upstream open_port_channel returns -1 on success; use ECBT_OpenChannel directly. */
    enter_critical(info->ecbt_accsess_critical);
    int error = ECBT_OpenChannel(info->ecbt_handle, SID_DATA);
    leave_critical(info->ecbt_accsess_critical);
    if (error != CBT_ERR_NORMAL) goto failed;
    opened = 1;
    if (epson_print_reply(fd, 0) < 0) goto failed;
    for (;;) {
        if (epson_print_word(fd, &length, 0) < 0 || length > sizeof(buffer)) goto failed;
        if (length == 0) break;
        if (epson_print_io(fd, buffer, length, 0) < 0) goto failed;
        size_t offset = 0;
        while (offset < length) {
            struct pollfd peer = { .fd = fd, .events = POLLIN };
            if (poll(&peer, 1, 0) < 0 || (peer.revents & (POLLHUP | POLLERR | POLLNVAL))) goto failed;
            if (!is_sysflags(info, ST_PRT_CONNECT) || is_sysflags(info, ST_SYS_DOWN | ST_JOB_CANCEL)) goto failed;
            int written = length - offset;
            enter_critical(info->ecbt_accsess_critical);
            error = ECBT_Write(info->ecbt_handle, SID_DATA, (LPBYTE)(buffer + offset), &written, info);
            leave_critical(info->ecbt_accsess_critical);
            if (written < 0 || written > length - offset) goto failed;
            offset += written;
            delivered += written;
            /* Temporary credit exhaustion is backpressure; continue only the unconfirmed suffix. */
            if (error == CBT_ERR_FNCDISABLE) { usleep(100000); continue; }
            if (error < 0 || written == 0) goto failed;
        }
        if (epson_print_reply(fd, 0) < 0) goto failed;
    }
    enter_critical(info->ecbt_accsess_critical);
    error = ECBT_CloseChannel(info->ecbt_handle, SID_DATA);
    leave_critical(info->ecbt_accsess_critical);
    opened = 0;
    if (error != CBT_ERR_NORMAL) goto failed;
    fprintf(stderr, "ecbd: USB job delivered %zu bytes; data channel closed\n", delivered);
    epson_print_reply(fd, 0);
    reset_sysflags(info, ST_JOB_PRINTING);
    return;
failed:
    fprintf(stderr, "ecbd: USB job failed after %zu confirmed bytes\n", delivered);
    if (opened) close_port_channel(info, SID_DATA);
    epson_print_reply(fd, 1);
    reset_sysflags(info, ST_JOB_PRINTING);
}
#endif

/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "cbtd.h"
#include "libcbt.h"
#include "print-session.h"
#include <stdlib.h>

static const char *mode;
static FILE *output;
static int calls;

/* Stub only USB/threading primitives so the production print-session.h and
 * ecblp implementations run end-to-end under fault injection.
 */
int is_sysflags(P_CBTD_INFO info, int flags) { return info->sysflags & flags; }
void set_sysflags(P_CBTD_INFO info, int flags) { info->sysflags |= flags; }
void reset_sysflags(P_CBTD_INFO info, int flags) { info->sysflags &= ~flags; }
int wait_sysflags(P_CBTD_INFO info, int set, int reset, int sec, int type) { return 0; }
void enter_critical(void *critical) {}
void leave_critical(void *critical) {}
int ECBT_OpenChannel(HANDLE handle, BYTE sid) {
    return strcmp(mode, "open-failure") ? CBT_ERR_NORMAL : CBT_ERR_WRITEERROR;
}
int ECBT_CloseChannel(HANDLE handle, BYTE sid) {
    return strcmp(mode, "close-failure") ? CBT_ERR_NORMAL : CBT_ERR_WRITEERROR;
}
int close_port_channel(P_CBTD_INFO info, char sid) { return 0; }
int ECBT_Write(HANDLE handle, BYTE sid, LPBYTE data, LPINT size, P_CBTD_INFO info) {
    ++calls;
    if (!strcmp(mode, "slow") || !strcmp(mode, "cancel")) usleep(700000);
    if (!strcmp(mode, "disconnect")) _exit(1);
    if (!strcmp(mode, "usb-failure") && calls > 2) { *size = 0; return CBT_ERR_WRITEERROR; }
    if (!strcmp(mode, "busy") && calls < 3) { *size = 0; return CBT_ERR_FNCDISABLE; }
    if (!strcmp(mode, "short") && *size > 37) *size = 37;
    if (fwrite(data, 1, *size, output) != *size) exit(2);
    fflush(output);
    return *size;
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    mode = argv[1];
    output = fopen(argv[2], "wb");
    if (!output) return 2;
    CBTD_INFO info = { .sysflags = ST_PRT_CONNECT };
    int listener = epson_print_listen();
    if (listener < 0) return 2;
    puts("ready");
    fflush(stdout);
    int fd = accept(listener, NULL, NULL);
    if (fd < 0) return 2;
    epson_print_session(&info, fd);
    close(fd);
    close(listener);
    fclose(output);
    return 0;
}

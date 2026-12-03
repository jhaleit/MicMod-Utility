#import <Cocoa/Cocoa.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "dm40pro.h"

@interface AppDelegate : NSObject <NSApplicationDelegate>
@end

int dm40_usb_helper_main(int argc, const char *argv[]) {
    int in_fd = STDIN_FILENO, out_fd = -1;
    if (argc >= 3 && argv[2][0]) {
        int sock = socket(AF_UNIX, SOCK_STREAM, 0);
        struct sockaddr_un addr = {0}; addr.sun_family = AF_UNIX;
        snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", argv[2]);
        if (sock < 0 || connect(sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) return 1;
        in_fd = out_fd = sock;
    } else {
        out_fd = dup(STDOUT_FILENO); dup2(STDERR_FILENO, STDOUT_FILENO);
    }
    if (!dm40_rw_exact(out_fd, "DM40", 4, true)) return 1;
    uint8_t cmd = 0;
    while (dm40_rw_exact(in_fd, &cmd, 1, false)) {
        if (cmd == 1) {
            bool upd = false; char inq[128] = {0}, err[256] = {0};
            uint8_t hdr[2] = {(uint8_t)dm40_bot_open(&upd, inq, sizeof(inq), err, sizeof(err)), (uint8_t)upd};
            if (!dm40_rw_exact(out_fd, hdr, 2, true) || !dm40_rw_exact(out_fd, inq, 128, true) || !dm40_rw_exact(out_fd, err, 256, true)) break;
        } else if (cmd == 2) {
            uint8_t p[24] = {0}; uint32_t len = 0;
            if (!dm40_rw_exact(in_fd, p, 24, false)) break;
            memcpy(&len, p + 4, 4);
            if (len > (1u << 20)) break;
            uint8_t *buf = len ? calloc(1, len) : NULL;
            if (len && !buf) break;
            if (!p[1] && len && !dm40_rw_exact(in_fd, buf, len, false)) { free(buf); break; }
            char err[256] = {0};
            uint8_t ok = (uint8_t)dm40_bot_xfer(p + 8, p[0], buf, len, p[1] != 0, p[2] != 0, err, sizeof(err));
            bool w = dm40_rw_exact(out_fd, &ok, 1, true) && dm40_rw_exact(out_fd, err, 256, true) &&
                     (!ok || !p[1] || !len || dm40_rw_exact(out_fd, buf, len, true));
            free(buf); if (!w) break;
        } else if (cmd == 3) {
            uint8_t sur = 0, ok = 1;
            if (!dm40_rw_exact(in_fd, &sur, 1, false)) break;
            dm40_bot_close(sur != 0);
            if (!dm40_rw_exact(out_fd, &ok, 1, true)) break;
        } else break;
    }
    dm40_bot_close(false);
    return 0;
}

static void setup_menu(void) {
    NSMenu *bar = [[NSMenu alloc] init];
    NSMenuItem *appItem = [[NSMenuItem alloc] init];
    NSMenu *appMenu = [[NSMenu alloc] init];
    [appMenu addItemWithTitle:@"Quit MicMod Utility" action:@selector(terminate:) keyEquivalent:@"q"];
    appItem.submenu = appMenu;
    [bar addItem:appItem];

    NSMenuItem *editItem = [[NSMenuItem alloc] init];
    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [editMenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    editItem.submenu = editMenu;
    [bar addItem:editItem];

    [NSApp setMainMenu:bar];
}

int main(int argc, const char *argv[]) {
    signal(SIGPIPE, SIG_IGN);
    if (argc >= 2 && strcmp(argv[1], "--usb-helper") == 0) return dm40_usb_helper_main(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--probe-status") == 0) {
        dm40_device_status_t st;
        dm40_probe_status(&st);
        printf("tx_found=%d pid=0x%04X product=\"%s\"\nrx_found=%d pid=0x%04X product=\"%s\"\nscsi_found=%d upd=%d info=\"%s\"\n",
               st.tx_found, st.tx_pid, st.tx_product, st.rx_found, st.rx_pid, st.rx_product,
               st.scsi_found, st.update_from_load, st.scsi_info);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--self-test") == 0) {
        const char *fw_dir = (argc >= 3) ? argv[2] : "extracted_firmware";
        return dm40_run_self_test(fw_dir) ? 0 : 1;
    }
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        setup_menu();
        AppDelegate *del = [[AppDelegate alloc] init];
        [NSApp setDelegate:del];
        [NSApp activateIgnoringOtherApps:YES];
        [NSApp run];
    }
    return 0;
}

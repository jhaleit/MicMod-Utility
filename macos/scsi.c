#include "dm40pro.h"

#include <Security/Authorization.h>
#include <Security/AuthorizationTags.h>
#include <dlfcn.h>
#include <errno.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

typedef OSStatus (*dm40_auth_exec_fn)(AuthorizationRef, const char *, AuthorizationFlags, char * const *, FILE **);

static int s_hfd = -1;
static FILE *s_hfp = NULL;

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

bool dm40_rw_exact(int fd, void *buf, size_t len, bool wr) {
    size_t done = 0; uint8_t *p = (uint8_t *)buf;
    while (done < len) {
        ssize_t n = wr ? write(fd, p + done, len - done) : read(fd, p + done, len - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        done += (size_t)n;
    }
    return true;
}

void dm40_usb_shutdown_helper(void) {
    if (s_hfp) { fclose(s_hfp); s_hfp = NULL; s_hfd = -1; }
    else if (s_hfd >= 0) { close(s_hfd); s_hfd = -1; }
}

static bool resolve_self_exe(char *out, size_t len) {
    char raw[1024] = {0}; uint32_t sz = sizeof(raw);
    if (_NSGetExecutablePath(raw, &sz) != 0) return false;
    return realpath(raw, out) != NULL || snprintf(out, len, "%s", raw) > 0;
}

static bool launch_via_auth_exec(const char *exe, char *err, size_t err_len) {
    AuthorizationRef auth = NULL;
    if (AuthorizationCreate(NULL, kAuthorizationEmptyEnvironment, kAuthorizationFlagDefaults, &auth) != errAuthorizationSuccess) {
        snprintf(err, err_len, "AuthorizationCreate failed."); return false;
    }
    AuthorizationItem item = {kAuthorizationRightExecute, 0, NULL, 0};
    AuthorizationRights rights = {1, &item};
    AuthorizationFlags flags = kAuthorizationFlagDefaults | kAuthorizationFlagInteractionAllowed |
                               kAuthorizationFlagPreAuthorize | kAuthorizationFlagExtendRights;
    OSStatus st = AuthorizationCopyRights(auth, &rights, NULL, flags, NULL);
    if (st == errAuthorizationCanceled) {
        AuthorizationFree(auth, kAuthorizationFlagDefaults);
        snprintf(err, err_len, "Administrator authentication was canceled.");
        return false;
    }
    if (st != errAuthorizationSuccess) {
        AuthorizationFree(auth, kAuthorizationFlagDefaults);
        snprintf(err, err_len, "AuthorizationCopyRights failed (%d).", (int)st);
        return false;
    }
    dm40_auth_exec_fn fn = (dm40_auth_exec_fn)dlsym(RTLD_DEFAULT, "AuthorizationExecuteWithPrivileges");
    FILE *fp = NULL;
    char *args[] = {"--usb-helper", NULL};
    st = fn ? fn(auth, exe, kAuthorizationFlagDefaults, args, &fp) : errAuthorizationInternal;
    AuthorizationFree(auth, kAuthorizationFlagDefaults);
    if (st != errAuthorizationSuccess || !fp) {
        if (fp) fclose(fp);
        snprintf(err, err_len, "AuthorizationExecuteWithPrivileges failed (%d).", (int)st);
        return false;
    }
    char magic[4] = {0};
    int fd = fileno(fp);
    if (!dm40_rw_exact(fd, magic, 4, false) || memcmp(magic, "DM40", 4) != 0) {
        fclose(fp);
        snprintf(err, err_len, "USB helper failed handshake.");
        return false;
    }
    s_hfp = fp; s_hfd = fd;
    return true;
}

static bool launch_via_osascript(const char *exe, char *err, size_t err_len) {
    char spath[104];
    snprintf(spath, sizeof(spath), "/tmp/dm40_usb_%d.sock", (int)getpid());
    unlink(spath);
    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un addr = {0}; addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", spath);
    if (srv < 0 || bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(srv, 1) != 0) {
        if (srv >= 0) close(srv);
        unlink(spath);
        snprintf(err, err_len, "Failed creating USB helper socket."); return false;
    }
    chmod(spath, 0600);
    char script[1400];
    snprintf(script, sizeof(script), "do shell script \"'%s' --usb-helper '%s' >/dev/null 2>&1 &\" with administrator privileges", exe, spath);
    pid_t pid = fork();
    if (pid == 0) {
        execl("/usr/bin/osascript", "osascript", "-e", script, NULL);
        _exit(127);
    }
    int status = 0;
    if (pid > 0) waitpid(pid, &status, 0);
    if (pid < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        close(srv); unlink(spath);
        snprintf(err, err_len, "Administrator authentication canceled or failed."); return false;
    }
    fd_set rfds; FD_ZERO(&rfds); FD_SET(srv, &rfds);
    struct timeval tv = {60, 0};
    int cfd = (select(srv + 1, &rfds, NULL, NULL, &tv) > 0) ? accept(srv, NULL, NULL) : -1;
    close(srv); unlink(spath);
    char magic[4] = {0};
    if (cfd < 0 || !dm40_rw_exact(cfd, magic, 4, false) || memcmp(magic, "DM40", 4) != 0) {
        if (cfd >= 0) close(cfd);
        snprintf(err, err_len, "Timed out waiting for USB helper."); return false;
    }
    s_hfd = cfd;
    return true;
}

bool dm40_usb_ensure_helper(char *err, size_t err_len) {
    if (geteuid() == 0 || s_hfd >= 0) return true;
    char exe[1024] = {0};
    if (!resolve_self_exe(exe, sizeof(exe))) { snprintf(err, err_len, "Cannot resolve executable path."); return false; }
    if (launch_via_auth_exec(exe, err, err_len)) return true;
    if (strstr(err, "canceled")) return false;
    if (strchr(exe, '\'')) return false;
    return launch_via_osascript(exe, err, err_len);
}

bool dm40_scsi_open(dm40_scsi_t *dev, char *err, size_t err_len) {
    if (!dev) return false;
    memset(dev, 0, sizeof(*dev));
    if (geteuid() == 0) {
        dev->is_open = dm40_bot_open(&dev->update_from_load, dev->inquiry, sizeof(dev->inquiry), err, err_len);
        return dev->is_open;
    }
    if (!dm40_usb_ensure_helper(err, err_len)) return false;
    uint8_t cmd = 1, hdr[2] = {0}; char herr[256] = {0};
    if (!dm40_rw_exact(s_hfd, &cmd, 1, true) || !dm40_rw_exact(s_hfd, hdr, 2, false) ||
        !dm40_rw_exact(s_hfd, dev->inquiry, 128, false) || !dm40_rw_exact(s_hfd, herr, 256, false)) {
        dm40_usb_shutdown_helper();
        snprintf(err, err_len, "USB helper communication failed."); return false;
    }
    if (!hdr[0]) { snprintf(err, err_len, "%s", herr[0] ? herr : "Failed opening SMTLINK bootloader."); return false; }
    dev->update_from_load = (hdr[1] != 0);
    dev->is_open = true;
    return true;
}

void dm40_scsi_close(dm40_scsi_t *dev) {
    if (!dev || !dev->is_open) return;
    if (geteuid() == 0) {
        dm40_bot_close(dev->rebooted);
    } else if (s_hfd >= 0) {
        uint8_t req[2] = {3, (uint8_t)(dev->rebooted ? 1 : 0)}, ok = 0;
        if (!dm40_rw_exact(s_hfd, req, 2, true) || !dm40_rw_exact(s_hfd, &ok, 1, false)) dm40_usb_shutdown_helper();
    }
    memset(dev, 0, sizeof(*dev));
}

static bool scsi_xfer(dm40_scsi_t *dev, const uint8_t *cdb, uint8_t cdb_len, void *buf, uint32_t len,
                      bool dir_in, bool allow_disc, char *err, size_t err_len) {
    if (!dev || !dev->is_open) { snprintf(err, err_len, "Bootloader handle is not open."); return false; }
    if (geteuid() == 0) return dm40_bot_xfer(cdb, cdb_len, buf, len, dir_in, allow_disc, err, err_len);
    uint8_t pkt[25] = {2, cdb_len, (uint8_t)dir_in, (uint8_t)allow_disc, 0};
    memcpy(pkt + 5, &len, 4);
    memcpy(pkt + 9, cdb, cdb_len < 16 ? cdb_len : 16);
    uint8_t ok = 0; char herr[256] = {0};
    if (!dm40_rw_exact(s_hfd, pkt, 25, true) || (!dir_in && len && !dm40_rw_exact(s_hfd, buf, len, true)) ||
        !dm40_rw_exact(s_hfd, &ok, 1, false) || !dm40_rw_exact(s_hfd, herr, 256, false) ||
        (ok && dir_in && len && !dm40_rw_exact(s_hfd, buf, len, false))) {
        dm40_usb_shutdown_helper();
        snprintf(err, err_len, "USB helper transfer interrupted."); return false;
    }
    if (!ok) snprintf(err, err_len, "%s", herr[0] ? herr : "USB BOT transfer failed.");
    return ok != 0;
}

static bool cdb_addr(dm40_scsi_t *d, uint8_t op, uint32_t a, bool disc, char *e, size_t el) {
    uint8_t cdb[16] = {0xC0, op}; put_le32(cdb + 6, a);
    return scsi_xfer(d, cdb, 16, NULL, 0, false, disc, e, el);
}
static bool cdb_wr(dm40_scsi_t *d, uint8_t op, const void *b, uint32_t l, uint32_t a, char *e, size_t el) {
    uint8_t cdb[16] = {0xC0, op}; put_le32(cdb + 2, l); put_le32(cdb + 6, a);
    return scsi_xfer(d, cdb, 16, (void *)b, l, false, false, e, el);
}

bool dm40_erase_4k(dm40_scsi_t *d, uint32_t a, char *e, size_t el) { return cdb_addr(d, 0x03, a, false, e, el); }
bool dm40_erase_64k(dm40_scsi_t *d, uint32_t a, char *e, size_t el) { return cdb_addr(d, 0x05, a, false, e, el); }
bool dm40_write_flash(dm40_scsi_t *d, const uint8_t *b, uint32_t l, uint32_t a, char *e, size_t el) { return cdb_wr(d, 0x02, b, l, a, e, el); }
bool dm40_write_ram(dm40_scsi_t *d, uint32_t ra, const uint8_t *b, uint32_t l, char *e, size_t el) { return cdb_wr(d, 0x09, b, l, ra, e, el); }
bool dm40_run_ram(dm40_scsi_t *d, uint32_t ra, char *e, size_t el) {
    bool ok = cdb_addr(d, 0x0A, ra, true, e, el);
    if (ok && d) d->rebooted = true;
    return ok;
}
bool dm40_get_flash_crc(dm40_scsi_t *d, uint32_t a, uint32_t l, uint16_t *crc, char *e, size_t el) {
    uint8_t cdb[16] = {0xC0, 0x82}, resp[2] = {0, 0};
    put_le32(cdb + 2, l); put_le32(cdb + 6, a);
    if (!scsi_xfer(d, cdb, 16, resp, 2, true, false, e, el)) return false;
    *crc = (uint16_t)(resp[0] | ((uint16_t)resp[1] << 8));
    return true;
}

#include "dm40pro.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <scsi/sg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int s_sg_fd = -1;

bool dm40_usb_ensure_helper(char *err, size_t err_len) { (void)err; (void)err_len; return true; }
void dm40_usb_shutdown_helper(void) {}
bool dm40_rw_exact(int fd, void *buf, size_t len, bool wr) { (void)fd; (void)buf; (void)len; (void)wr; return false; }

static dm40_role_t role_for_pid(uint16_t pid) {
    if (pid == MAONO_PID_PRO_TX || pid == MAONO_PID_TX) return DM40_ROLE_TX;
    if (pid == MAONO_PID_PRO_RX || pid == MAONO_PID_RX) return DM40_ROLE_RX;
    return DM40_ROLE_UNKNOWN;
}

static bool read_line_file(const char *path, char *buf, size_t cap) {
    FILE *fp = fopen(path, "r");
    if (!fp) return false;
    size_t n = fread(buf, 1, cap - 1, fp);
    buf[n] = '\0';
    fclose(fp);
    return n > 0;
}

static bool rdesc_has_report_4b(int fd, int *usage_page_out) {
    int sz = 0;
    if (ioctl(fd, HIDIOCGRDESCSIZE, &sz) < 0 || sz <= 0 || sz > HID_MAX_DESCRIPTOR_SIZE) return false;
    struct hidraw_report_descriptor rd = { .size = (uint32_t)sz };
    if (ioctl(fd, HIDIOCGRDESC, &rd) < 0) return false;
    bool has4b = false;
    if (usage_page_out) *usage_page_out = 0;
    for (int i = 0; i + 1 < sz;) {
        uint8_t b = rd.value[i];
        int len = (b == 0xFE) ? 0 : (b & 3);
        if (len == 3) len = 4;
        if (i + 1 + len > sz) break;
        if ((b & 0xFC) == 0x04 && len >= 1 && usage_page_out && !*usage_page_out) *usage_page_out = rd.value[i + 1];
        if (b == 0x85 && len >= 1 && rd.value[i + 1] == 0x4B) has4b = true;
        i += 1 + len;
    }
    return has4b;
}

static bool find_hidraw(dm40_role_t want, char *dev_out, size_t dev_len, uint16_t *pid_out,
                        dm40_role_t *role_out, char *prod_out, size_t prod_len, bool *use_4b_out) {
    DIR *d = opendir("/sys/class/hidraw");
    if (!d) return false;
    struct dirent *de;
    int best_sc = -1;
    while ((de = readdir(d)) != NULL) {
        if (strncmp(de->d_name, "hidraw", 6) != 0) continue;
        char uep[256], ue[1024];
        snprintf(uep, sizeof(uep), "/sys/class/hidraw/%s/device/uevent", de->d_name);
        if (!read_line_file(uep, ue, sizeof(ue))) continue;
        unsigned bus = 0, vid = 0, pid = 0; char name[64] = "";
        char *hid_id = strstr(ue, "HID_ID=");
        if (!hid_id || sscanf(hid_id, "HID_ID=%x:%x:%x", &bus, &vid, &pid) != 3) continue;
        (void)bus;
        if (vid != MAONO_VID) continue;
        dm40_role_t r = role_for_pid((uint16_t)pid);
        if (r == DM40_ROLE_UNKNOWN || (want != DM40_ROLE_UNKNOWN && r != want)) continue;
        char *hn = strstr(ue, "HID_NAME=");
        if (hn) { sscanf(hn + 9, "%63[^\n]", name); }
        char dpath[128]; snprintf(dpath, sizeof(dpath), "/dev/%s", de->d_name);
        int fd = open(dpath, O_RDWR | O_NONBLOCK);
        int up = 0; bool has4b = false;
        if (fd >= 0) { has4b = rdesc_has_report_4b(fd, &up); close(fd); }
        int sc = 1 + (up == 0x0C ? 10 : 0) + (has4b ? 20 : 0);
        if (sc > best_sc) {
            best_sc = sc;
            if (dev_out) snprintf(dev_out, dev_len, "%s", dpath);
            if (pid_out) *pid_out = (uint16_t)pid;
            if (role_out) *role_out = r;
            if (prod_out) snprintf(prod_out, prod_len, "%s", name);
            if (use_4b_out) *use_4b_out = has4b;
        }
    }
    closedir(d);
    return best_sc >= 0;
}

void dm40_hid_probe(dm40_device_status_t *st) {
    if (find_hidraw(DM40_ROLE_TX, NULL, 0, &st->tx_pid, NULL, st->tx_product, sizeof(st->tx_product), NULL))
        st->tx_found = true;
    if (find_hidraw(DM40_ROLE_RX, NULL, 0, &st->rx_pid, NULL, st->rx_product, sizeof(st->rx_product), NULL))
        st->rx_found = true;
}

bool dm40_hid_enter_bootloader(dm40_role_t role, char *err, size_t err_len) {
    static const uint8_t tx_cmd[11] = {0xC4, 0x0B, 0x00, 0x00, 0x03, 0x88, 0x20, 0x02, 0x00, 0x84, 0xFE};
    static const uint8_t rx_cmd[11] = {0xC4, 0x0B, 0x00, 0x00, 0x03, 0x88, 0x20, 0x01, 0x00, 0x85, 0xFE};
    char dpath[128]; uint16_t pid = 0; dm40_role_t found = DM40_ROLE_UNKNOWN; bool use4b = false;
    if (!find_hidraw(role, dpath, sizeof(dpath), &pid, &found, NULL, 0, &use4b)) {
        snprintf(err, err_len, "No HID device found for %s.", dm40_role_name(role)); return false;
    }
    int fd = open(dpath, O_RDWR);
    if (fd < 0) {
        snprintf(err, err_len, "Cannot open %s (%s). Install 99-micmod-dm40.rules or run with sudo.", dpath, strerror(errno));
        return false;
    }
    uint8_t pkt[64] = {0};
    const uint8_t *pl = (found == DM40_ROLE_RX) ? rx_cmd : tx_cmd;
    if (use4b) { pkt[0] = 0x4B; memcpy(pkt + 1, pl, 11); } else memcpy(pkt, pl, 11);
    ssize_t w = -1;
    for (int i = 0; i < 3; i++) {
        w = write(fd, pkt, sizeof(pkt));
        if (w == (ssize_t)sizeof(pkt)) break;
        dm40_sleep_ms(64);
    }
    int se = errno; close(fd);
    if (w != (ssize_t)sizeof(pkt)) { snprintf(err, err_len, "HID write failed: %s", strerror(se)); return false; }
    return true;
}

static bool sg_xfer(int fd, const uint8_t *cdb, uint8_t cdb_len, void *buf, uint32_t len,
                    bool dir_in, bool allow_disc, char *err, size_t err_len) {
    uint8_t sense[32] = {0};
    sg_io_hdr_t io = {0};
    io.interface_id = 'S';
    io.cmd_len = cdb_len;
    io.mx_sb_len = sizeof(sense);
    io.dxfer_direction = (len == 0) ? SG_DXFER_NONE : (dir_in ? SG_DXFER_FROM_DEV : SG_DXFER_TO_DEV);
    io.dxfer_len = len;
    io.dxferp = buf;
    io.cmdp = (unsigned char *)cdb;
    io.sbp = sense;
    io.timeout = 10000;
    if (ioctl(fd, SG_IO, &io) < 0) {
        if (allow_disc) return true;
        snprintf(err, err_len, "SG_IO failed for 0x%02X (%s).", cdb[0], strerror(errno));
        return false;
    }
    if ((io.info & SG_INFO_OK_MASK) != SG_INFO_OK) {
        if (allow_disc) return true;
        snprintf(err, err_len, "SCSI error status=0x%02X for 0x%02X.", io.status, cdb[0]);
        return false;
    }
    return true;
}

static bool find_sg_smtlink(char *dev_out, size_t dev_len, char *info_out, size_t info_len) {
    DIR *d = opendir("/sys/class/scsi_generic");
    if (!d) return false;
    struct dirent *de; bool found = false;
    while ((de = readdir(d)) != NULL) {
        if (strncmp(de->d_name, "sg", 2) != 0) continue;
        char vp[256], mp[256], vend[64] = "", mod[64] = "";
        snprintf(vp, sizeof(vp), "/sys/class/scsi_generic/%s/device/vendor", de->d_name);
        snprintf(mp, sizeof(mp), "/sys/class/scsi_generic/%s/device/model", de->d_name);
        read_line_file(vp, vend, sizeof(vend)); read_line_file(mp, mod, sizeof(mod));
        if (dm40_strcasestr_has(vend, "SMTLINK") || dm40_strcasestr_has(mod, "SMTLINK")) {
            if (dev_out) snprintf(dev_out, dev_len, "/dev/%s", de->d_name);
            if (info_out) snprintf(info_out, info_len, "%s %s", vend, mod);
            for (char *p = info_out; p && *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
            found = true; break;
        }
    }
    closedir(d);
    return found;
}

bool dm40_scsi_probe(dm40_device_status_t *st) {
    char dpath[128], info[128] = "";
    if (!find_sg_smtlink(dpath, sizeof(dpath), info, sizeof(info))) return false;
    st->scsi_found = true;
    st->update_from_load = dm40_strcasestr_has(info, "UPDATE");
    snprintf(st->scsi_info, sizeof(st->scsi_info), "%s", info);
    return true;
}
void dm40_scsi_debug_summary(char *out, size_t out_len) { snprintf(out, out_len, "Ensure /dev/sg* permissions (udev rule or sudo)."); }

bool dm40_scsi_open(dm40_scsi_t *dev, char *err, size_t err_len) {
    memset(dev, 0, sizeof(*dev));
    if (s_sg_fd >= 0) { close(s_sg_fd); s_sg_fd = -1; }
    char dpath[128];
    if (!find_sg_smtlink(dpath, sizeof(dpath), dev->inquiry, sizeof(dev->inquiry))) {
        snprintf(err, err_len, "SMTLINK /dev/sg* device not found."); return false;
    }
    s_sg_fd = open(dpath, O_RDWR);
    if (s_sg_fd < 0) { snprintf(err, err_len, "Cannot open %s (%s). Install 99-micmod-dm40.rules or run with sudo.", dpath, strerror(errno)); return false; }
    dev->update_from_load = dm40_strcasestr_has(dev->inquiry, "UPDATE");
    uint8_t open_cdb[16] = {0xC0, 0x81, dev->update_from_load ? 0x08u : 0x04u};
    if (!sg_xfer(s_sg_fd, open_cdb, 16, NULL, 0, false, false, err, err_len)) { dm40_scsi_close(dev); return false; }
    dev->is_open = true;
    return true;
}
void dm40_scsi_close(dm40_scsi_t *dev) {
    if (s_sg_fd >= 0) { close(s_sg_fd); s_sg_fd = -1; }
    if (dev) memset(dev, 0, sizeof(*dev));
}

static bool scsi_cmd(dm40_scsi_t *d, uint8_t op, const void *b, uint32_t l, uint32_t a, bool disc, char *e, size_t el) {
    if (!d || !d->is_open || s_sg_fd < 0) { snprintf(e, el, "Bootloader not open."); return false; }
    uint8_t cdb[16] = {0xC0, op};
    cdb[2]=(uint8_t)l; cdb[3]=(uint8_t)(l>>8); cdb[4]=(uint8_t)(l>>16); cdb[5]=(uint8_t)(l>>24);
    cdb[6]=(uint8_t)a; cdb[7]=(uint8_t)(a>>8); cdb[8]=(uint8_t)(a>>16); cdb[9]=(uint8_t)(a>>24);
    return sg_xfer(s_sg_fd, cdb, 16, (void *)b, l, false, disc, e, el);
}
bool dm40_erase_4k(dm40_scsi_t *d, uint32_t a, char *e, size_t el) { return scsi_cmd(d, 0x03, NULL, 0, a, false, e, el); }
bool dm40_erase_64k(dm40_scsi_t *d, uint32_t a, char *e, size_t el) { return scsi_cmd(d, 0x05, NULL, 0, a, false, e, el); }
bool dm40_write_flash(dm40_scsi_t *d, const uint8_t *b, uint32_t l, uint32_t a, char *e, size_t el) { return scsi_cmd(d, 0x02, b, l, a, false, e, el); }
bool dm40_write_ram(dm40_scsi_t *d, uint32_t ra, const uint8_t *b, uint32_t l, char *e, size_t el) { return scsi_cmd(d, 0x09, b, l, ra, false, e, el); }
bool dm40_run_ram(dm40_scsi_t *d, uint32_t ra, char *e, size_t el) { bool ok = scsi_cmd(d, 0x0A, NULL, 0, ra, true, e, el); if (ok && d) d->rebooted = true; return ok; }
bool dm40_get_flash_crc(dm40_scsi_t *d, uint32_t a, uint32_t l, uint16_t *crc, char *e, size_t el) {
    uint8_t cdb[16] = {0xC0, 0x82}, resp[2] = {0};
    cdb[2]=(uint8_t)l; cdb[3]=(uint8_t)(l>>8); cdb[4]=(uint8_t)(l>>16); cdb[5]=(uint8_t)(l>>24);
    cdb[6]=(uint8_t)a; cdb[7]=(uint8_t)(a>>8); cdb[8]=(uint8_t)(a>>16); cdb[9]=(uint8_t)(a>>24);
    if (!sg_xfer(s_sg_fd, cdb, 16, resp, 2, true, false, e, el)) return false;
    *crc = (uint16_t)(resp[0] | ((uint16_t)resp[1] << 8));
    return true;
}

#include "dm40pro.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <winioctl.h>
#include <ntddscsi.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const GUID kGuidDisk  = {0x53f56307u, 0xb6bfu, 0x11d0u, {0x94u,0xf2u,0x00u,0xa0u,0xc9u,0x1eu,0xfbu,0x8bu}};
static const GUID kGuidCdrom = {0x53f56308u, 0xb6bfu, 0x11d0u, {0x94u,0xf2u,0x00u,0xa0u,0xc9u,0x1eu,0xfbu,0x8bu}};

typedef struct {
    SCSI_PASS_THROUGH_DIRECT spt;
    ULONG filler;
    UCHAR sense[32];
} sptd_wb_t;

static HANDLE s_scsi_h = INVALID_HANDLE_VALUE;

bool dm40_usb_ensure_helper(char *err, size_t err_len) { (void)err; (void)err_len; return true; }
void dm40_usb_shutdown_helper(void) {}
bool dm40_rw_exact(int fd, void *buf, size_t len, bool wr) { (void)fd; (void)buf; (void)len; (void)wr; return false; }

static bool sptd_xfer(HANDLE h, const uint8_t *cdb, uint8_t cdb_len, void *buf, uint32_t len,
                      bool dir_in, bool allow_disc, char *err, size_t err_len) {
    sptd_wb_t wb; memset(&wb, 0, sizeof(wb));
    wb.spt.Length = sizeof(SCSI_PASS_THROUGH_DIRECT);
    wb.spt.CdbLength = cdb_len;
    wb.spt.SenseInfoLength = sizeof(wb.sense);
    wb.spt.DataIn = (len == 0) ? SCSI_IOCTL_DATA_UNSPECIFIED : (dir_in ? SCSI_IOCTL_DATA_IN : SCSI_IOCTL_DATA_OUT);
    wb.spt.DataTransferLength = len;
    wb.spt.TimeOutValue = 10;
    wb.spt.DataBuffer = buf;
    wb.spt.SenseInfoOffset = offsetof(sptd_wb_t, sense);
    memcpy(wb.spt.Cdb, cdb, cdb_len < 16 ? cdb_len : 16);
    DWORD ret = 0;
    if (!DeviceIoControl(h, IOCTL_SCSI_PASS_THROUGH_DIRECT, &wb, sizeof(wb), &wb, sizeof(wb), &ret, NULL)) {
        if (allow_disc) return true;
        snprintf(err, err_len, "SCSI IOCTL failed for 0x%02X (error %lu).", cdb[0], (unsigned long)GetLastError());
        return false;
    }
    if (wb.spt.ScsiStatus != 0) {
        if (allow_disc) return true;
        snprintf(err, err_len, "SCSI status 0x%02X for 0x%02X.", wb.spt.ScsiStatus, cdb[0]);
        return false;
    }
    return true;
}

static bool probe_scsi_handle(const wchar_t *path, char *inq_out, size_t inq_len, HANDLE *keep) {
    HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    uint8_t cdb[6] = {0x12, 0, 0, 0, 36, 0}, buf[36] = {0};
    char ig[64];
    if (!sptd_xfer(h, cdb, 6, buf, 36, true, false, ig, sizeof(ig))) { CloseHandle(h); return false; }
    char inq[32] = {0};
    for (int i = 8; i < 36; i++) inq[i - 8] = (buf[i] >= 0x20 && buf[i] < 0x7F) ? (char)buf[i] : ' ';
    if (!dm40_strcasestr_has(inq, "SMTLINK")) { CloseHandle(h); return false; }
    if (inq_out && inq_len) snprintf(inq_out, inq_len, "%s", inq);
    if (keep) *keep = h; else CloseHandle(h);
    return true;
}

static HANDLE find_smtlink_handle(char *inq_out, size_t inq_len, bool keep_open) {
    HANDLE out = INVALID_HANDLE_VALUE;
    const GUID *guids[2] = {&kGuidDisk, &kGuidCdrom};
    for (int g = 0; g < 2 && out == INVALID_HANDLE_VALUE; g++) {
        HDEVINFO devs = SetupDiGetClassDevsW(guids[g], NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (devs == INVALID_HANDLE_VALUE) continue;
        SP_DEVICE_INTERFACE_DATA ifd = { .cbSize = sizeof(ifd) };
        for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devs, NULL, guids[g], i, &ifd); i++) {
            DWORD need = 0; SetupDiGetDeviceInterfaceDetailW(devs, &ifd, NULL, 0, &need, NULL);
            PSP_DEVICE_INTERFACE_DETAIL_DATA_W det = need ? calloc(1, need) : NULL;
            if (det) {
                det->cbSize = sizeof(*det);
                if (SetupDiGetDeviceInterfaceDetailW(devs, &ifd, det, need, NULL, NULL) &&
                    probe_scsi_handle(det->DevicePath, inq_out, inq_len, keep_open ? &out : NULL)) {
                    if (!keep_open) out = (HANDLE)1;
                    free(det); break;
                }
                free(det);
            }
        }
        SetupDiDestroyDeviceInfoList(devs);
    }
    if (out != INVALID_HANDLE_VALUE) return out;
    DWORD mask = GetLogicalDrives();
    for (wchar_t c = L'D'; c <= L'Z'; c++) {
        if (!(mask & (1u << (c - L'A')))) continue;
        wchar_t root[8] = {c, L':', L'\\', 0}, dev[16] = {L'\\', L'\\', L'.', L'\\', c, L':', 0};
        UINT dt = GetDriveTypeW(root);
        if ((dt == DRIVE_REMOVABLE || dt == DRIVE_CDROM) && probe_scsi_handle(dev, inq_out, inq_len, keep_open ? &out : NULL))
            return keep_open ? out : (HANDLE)1;
    }
    return INVALID_HANDLE_VALUE;
}

bool dm40_scsi_probe(dm40_device_status_t *st) {
    char inq[64] = "";
    if (find_smtlink_handle(inq, sizeof(inq), false) == INVALID_HANDLE_VALUE) return false;
    st->scsi_found = true;
    st->update_from_load = dm40_strcasestr_has(inq, "UPDATE");
    snprintf(st->scsi_info, sizeof(st->scsi_info), "%s", inq);
    return true;
}
void dm40_scsi_debug_summary(char *out, size_t out_len) { snprintf(out, out_len, "Ensure device is in SMTLINK bootloader mode."); }

bool dm40_scsi_open(dm40_scsi_t *dev, char *err, size_t err_len) {
    memset(dev, 0, sizeof(*dev));
    if (s_scsi_h != INVALID_HANDLE_VALUE) { CloseHandle(s_scsi_h); s_scsi_h = INVALID_HANDLE_VALUE; }
    s_scsi_h = find_smtlink_handle(dev->inquiry, sizeof(dev->inquiry), true);
    if (s_scsi_h == INVALID_HANDLE_VALUE) { snprintf(err, err_len, "Failed opening SMTLINK bootloader (try running as Administrator)."); return false; }
    dev->update_from_load = dm40_strcasestr_has(dev->inquiry, "UPDATE");
    uint8_t open_cdb[16] = {0xC0, 0x81, dev->update_from_load ? 0x08u : 0x04u};
    if (!sptd_xfer(s_scsi_h, open_cdb, 16, NULL, 0, false, false, err, err_len)) { dm40_scsi_close(dev); return false; }
    dev->is_open = true;
    return true;
}
void dm40_scsi_close(dm40_scsi_t *dev) {
    if (s_scsi_h != INVALID_HANDLE_VALUE) { CloseHandle(s_scsi_h); s_scsi_h = INVALID_HANDLE_VALUE; }
    if (dev) memset(dev, 0, sizeof(*dev));
}

static bool scsi_cmd(dm40_scsi_t *d, uint8_t op, const void *b, uint32_t l, uint32_t a, bool disc, char *e, size_t el) {
    if (!d || !d->is_open || s_scsi_h == INVALID_HANDLE_VALUE) { snprintf(e, el, "Bootloader not open."); return false; }
    uint8_t cdb[16] = {0xC0, op};
    cdb[2] = (uint8_t)l; cdb[3] = (uint8_t)(l>>8); cdb[4] = (uint8_t)(l>>16); cdb[5] = (uint8_t)(l>>24);
    cdb[6] = (uint8_t)a; cdb[7] = (uint8_t)(a>>8); cdb[8] = (uint8_t)(a>>16); cdb[9] = (uint8_t)(a>>24);
    return sptd_xfer(s_scsi_h, cdb, 16, (void *)b, l, false, disc, e, el);
}
bool dm40_erase_4k(dm40_scsi_t *d, uint32_t a, char *e, size_t el) { return scsi_cmd(d, 0x03, NULL, 0, a, false, e, el); }
bool dm40_erase_64k(dm40_scsi_t *d, uint32_t a, char *e, size_t el) { return scsi_cmd(d, 0x05, NULL, 0, a, false, e, el); }
bool dm40_write_flash(dm40_scsi_t *d, const uint8_t *b, uint32_t l, uint32_t a, char *e, size_t el) { return scsi_cmd(d, 0x02, b, l, a, false, e, el); }
bool dm40_write_ram(dm40_scsi_t *d, uint32_t ra, const uint8_t *b, uint32_t l, char *e, size_t el) { return scsi_cmd(d, 0x09, b, l, ra, false, e, el); }
bool dm40_run_ram(dm40_scsi_t *d, uint32_t ra, char *e, size_t el) { bool ok = scsi_cmd(d, 0x0A, NULL, 0, ra, true, e, el); if (ok && d) d->rebooted = true; return ok; }
bool dm40_get_flash_crc(dm40_scsi_t *d, uint32_t a, uint32_t l, uint16_t *crc, char *e, size_t el) {
    (void)d;
    uint8_t cdb[16] = {0xC0, 0x82}, resp[2] = {0};
    cdb[2] = (uint8_t)l; cdb[3] = (uint8_t)(l>>8); cdb[4] = (uint8_t)(l>>16); cdb[5] = (uint8_t)(l>>24);
    cdb[6] = (uint8_t)a; cdb[7] = (uint8_t)(a>>8); cdb[8] = (uint8_t)(a>>16); cdb[9] = (uint8_t)(a>>24);
    if (!sptd_xfer(s_scsi_h, cdb, 16, resp, 2, true, false, e, el)) return false;
    *crc = (uint16_t)(resp[0] | ((uint16_t)resp[1] << 8));
    return true;
}

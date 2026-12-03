#include "dm40pro.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static dm40_role_t role_for_pid(uint16_t pid) {
    if (pid == MAONO_PID_PRO_TX || pid == MAONO_PID_TX) return DM40_ROLE_TX;
    if (pid == MAONO_PID_PRO_RX || pid == MAONO_PID_RX) return DM40_ROLE_RX;
    return DM40_ROLE_UNKNOWN;
}

static bool has_out_report_id(HANDLE h, UCHAR id) {
    PHIDP_PREPARSED_DATA ppd = NULL;
    if (!HidD_GetPreparsedData(h, &ppd) || !ppd) return false;
    HIDP_CAPS caps;
    bool found = false;
    if (HidP_GetCaps(ppd, &caps) == HIDP_STATUS_SUCCESS) {
        if (caps.NumberOutputValueCaps > 0) {
            USHORT n = caps.NumberOutputValueCaps;
            HIDP_VALUE_CAPS *vc = calloc(n, sizeof(HIDP_VALUE_CAPS));
            if (vc && HidP_GetValueCaps(HidP_Output, vc, &n, ppd) == HIDP_STATUS_SUCCESS) {
                for (USHORT i = 0; i < n; i++) if (vc[i].ReportID == id) { found = true; break; }
            }
            free(vc);
        }
        if (!found && caps.NumberOutputButtonCaps > 0) {
            USHORT n = caps.NumberOutputButtonCaps;
            HIDP_BUTTON_CAPS *bc = calloc(n, sizeof(HIDP_BUTTON_CAPS));
            if (bc && HidP_GetButtonCaps(HidP_Output, bc, &n, ppd) == HIDP_STATUS_SUCCESS) {
                for (USHORT i = 0; i < n; i++) if (bc[i].ReportID == id) { found = true; break; }
            }
            free(bc);
        }
    }
    HidD_FreePreparsedData(ppd);
    return found;
}

static int hid_score(HANDLE h, uint16_t pid, dm40_role_t want) {
    dm40_role_t r = role_for_pid(pid);
    if (r == DM40_ROLE_UNKNOWN || (want != DM40_ROLE_UNKNOWN && r != want)) return -1;
    int score = 1;
    PHIDP_PREPARSED_DATA ppd = NULL;
    if (HidD_GetPreparsedData(h, &ppd) && ppd) {
        HIDP_CAPS caps;
        if (HidP_GetCaps(ppd, &caps) == HIDP_STATUS_SUCCESS) {
            if (caps.UsagePage == 0x0Cu) score += 10;
            if (caps.OutputReportByteLength >= 64) score += 20;
        }
        HidD_FreePreparsedData(ppd);
    }
    return score;
}

static HANDLE open_best_hid(dm40_role_t want, uint16_t *out_pid, dm40_role_t *out_role,
                            char *prod_out, size_t prod_len, bool for_write) {
    GUID guid; HidD_GetHidGuid(&guid);
    HDEVINFO devs = SetupDiGetClassDevsW(&guid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devs == INVALID_HANDLE_VALUE) return INVALID_HANDLE_VALUE;
    SP_DEVICE_INTERFACE_DATA ifd = { .cbSize = sizeof(ifd) };
    wchar_t best_path[MAX_PATH] = L"";
    int best_sc = -1;
    uint16_t best_pid = 0;

    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devs, NULL, &guid, i, &ifd); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(devs, &ifd, NULL, 0, &need, NULL);
        PSP_DEVICE_INTERFACE_DETAIL_DATA_W det = need ? calloc(1, need) : NULL;
        if (!det) continue;
        det->cbSize = sizeof(*det);
        if (SetupDiGetDeviceInterfaceDetailW(devs, &ifd, det, need, NULL, NULL)) {
            HANDLE h = CreateFileW(det->DevicePath, GENERIC_READ | GENERIC_WRITE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
            if (h == INVALID_HANDLE_VALUE)
                h = CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                HIDD_ATTRIBUTES attr = { .Size = sizeof(attr) };
                if (HidD_GetAttributes(h, &attr) && attr.VendorID == MAONO_VID) {
                    int sc = hid_score(h, attr.ProductID, want);
                    if (sc > best_sc) {
                        best_sc = sc; best_pid = attr.ProductID;
                        wcsncpy(best_path, det->DevicePath, MAX_PATH - 1);
                        if (prod_out && prod_len) {
                            wchar_t wp[128] = L"";
                            if (HidD_GetProductString(h, wp, sizeof(wp)))
                                WideCharToMultiByte(CP_UTF8, 0, wp, -1, prod_out, (int)prod_len, NULL, NULL);
                        }
                    }
                }
                CloseHandle(h);
            }
        }
        free(det);
    }
    SetupDiDestroyDeviceInfoList(devs);
    if (best_sc < 0) return INVALID_HANDLE_VALUE;
    if (out_pid) *out_pid = best_pid;
    if (out_role) *out_role = role_for_pid(best_pid);
    if (!for_write) return (HANDLE)1;
    return CreateFileW(best_path, GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
}

void dm40_hid_probe(dm40_device_status_t *st) {
    if (open_best_hid(DM40_ROLE_TX, &st->tx_pid, NULL, st->tx_product, sizeof(st->tx_product), false) != INVALID_HANDLE_VALUE)
        st->tx_found = true;
    if (open_best_hid(DM40_ROLE_RX, &st->rx_pid, NULL, st->rx_product, sizeof(st->rx_product), false) != INVALID_HANDLE_VALUE)
        st->rx_found = true;
}

bool dm40_hid_enter_bootloader(dm40_role_t role, char *err, size_t err_len) {
    static const uint8_t tx_cmd[11] = {0xC4, 0x0B, 0x00, 0x00, 0x03, 0x88, 0x20, 0x02, 0x00, 0x84, 0xFE};
    static const uint8_t rx_cmd[11] = {0xC4, 0x0B, 0x00, 0x00, 0x03, 0x88, 0x20, 0x01, 0x00, 0x85, 0xFE};
    uint16_t pid = 0; dm40_role_t found = DM40_ROLE_UNKNOWN;
    HANDLE h = open_best_hid(role, &pid, &found, NULL, 0, true);
    if (h == INVALID_HANDLE_VALUE) { snprintf(err, err_len, "No HID device found for %s.", dm40_role_name(role)); return false; }

    bool use_4b = has_out_report_id(h, 0x4B);
    uint8_t pkt[64] = {0};
    const uint8_t *pl = (found == DM40_ROLE_RX) ? rx_cmd : tx_cmd;
    if (use_4b) { pkt[0] = 0x4B; memcpy(pkt + 1, pl, 11); }
    else memcpy(pkt, pl, 11);

    BOOL ok = FALSE;
    for (int i = 0; i < 3 && !ok; i++) {
        DWORD wr = 0;
        ok = WriteFile(h, pkt, sizeof(pkt), &wr, NULL) || HidD_SetOutputReport(h, pkt, sizeof(pkt));
        if (!ok) dm40_sleep_ms(64);
    }
    DWORD le = GetLastError();
    CloseHandle(h);
    if (!ok) snprintf(err, err_len, "HID bootloader command failed (Win32 error %lu).", (unsigned long)le);
    return ok != FALSE;
}

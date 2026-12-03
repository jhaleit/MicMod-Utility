#include "dm40pro.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int hid_int_prop(IOHIDDeviceRef dev, CFStringRef key) {
    CFTypeRef val = IOHIDDeviceGetProperty(dev, key);
    int out = 0;
    if (val && CFGetTypeID(val) == CFNumberGetTypeID()) {
        CFNumberGetValue((CFNumberRef)val, kCFNumberIntType, &out);
    }
    return out;
}

static void hid_str_prop(IOHIDDeviceRef dev, CFStringRef key, char *buf, size_t len) {
    buf[0] = '\0';
    CFTypeRef val = IOHIDDeviceGetProperty(dev, key);
    if (val && CFGetTypeID(val) == CFStringGetTypeID()) {
        CFStringGetCString((CFStringRef)val, buf, (CFIndex)len, kCFStringEncodingUTF8);
    }
}

static dm40_role_t role_for_pid(uint16_t pid) {
    if (pid == MAONO_PID_PRO_TX || pid == MAONO_PID_TX) return DM40_ROLE_TX;
    if (pid == MAONO_PID_PRO_RX || pid == MAONO_PID_RX) return DM40_ROLE_RX;
    return DM40_ROLE_UNKNOWN;
}

static int interface_score(IOHIDDeviceRef dev, dm40_role_t want_role) {
    uint16_t pid = (uint16_t)hid_int_prop(dev, CFSTR(kIOHIDProductIDKey));
    dm40_role_t r = role_for_pid(pid);
    if (r == DM40_ROLE_UNKNOWN) return -1;
    if (want_role != DM40_ROLE_UNKNOWN && r != want_role) return -1;

    int score = 1;
    int usage_page = hid_int_prop(dev, CFSTR(kIOHIDPrimaryUsagePageKey));
    int out_max = hid_int_prop(dev, CFSTR(kIOHIDMaxOutputReportSizeKey));
    if (usage_page == 0x0C) score += 10;
    if (out_max >= 64) score += 20;
    return score;
}

static IOHIDDeviceRef find_best_hid_device(IOHIDManagerRef mgr, dm40_role_t want_role,
                                           uint16_t *out_pid, dm40_role_t *out_role) {
    int vid = (int)MAONO_VID;
    CFNumberRef vid_num = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &vid);
    CFMutableDictionaryRef match = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(match, CFSTR(kIOHIDVendorIDKey), vid_num);
    IOHIDManagerSetDeviceMatching(mgr, match);
    CFRelease(match);
    CFRelease(vid_num);

    CFSetRef set = IOHIDManagerCopyDevices(mgr);
    if (!set) return NULL;

    CFIndex n = CFSetGetCount(set);
    IOHIDDeviceRef *list = calloc((size_t)(n > 0 ? n : 1), sizeof(IOHIDDeviceRef));
    IOHIDDeviceRef best = NULL;
    int best_score = -1;
    if (list) {
        CFSetGetValues(set, (const void **)list);
        for (CFIndex i = 0; i < n; i++) {
            int sc = interface_score(list[i], want_role);
            if (sc > best_score) {
                best_score = sc;
                best = list[i];
            }
        }
        if (best) {
            uint16_t pid = (uint16_t)hid_int_prop(best, CFSTR(kIOHIDProductIDKey));
            if (out_pid) *out_pid = pid;
            if (out_role) *out_role = role_for_pid(pid);
            CFRetain(best);
        }
        free(list);
    }
    CFRelease(set);
    return best;
}

static bool has_output_report_id(IOHIDDeviceRef dev, uint32_t target_id) {
    CFArrayRef elems = IOHIDDeviceCopyMatchingElements(dev, NULL, kIOHIDOptionsTypeNone);
    if (!elems) return false;
    bool found = false;
    CFIndex n = CFArrayGetCount(elems);
    for (CFIndex i = 0; i < n; i++) {
        IOHIDElementRef el = (IOHIDElementRef)CFArrayGetValueAtIndex(elems, i);
        if (IOHIDElementGetType(el) == kIOHIDElementTypeOutput &&
            IOHIDElementGetReportID(el) == target_id) {
            found = true;
            break;
        }
    }
    CFRelease(elems);
    return found;
}

void dm40_hid_probe(dm40_device_status_t *st) {
    IOHIDManagerRef mgr = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    if (!mgr) return;
    if (IOHIDManagerOpen(mgr, kIOHIDOptionsTypeNone) == kIOReturnSuccess) {
        IOHIDDeviceRef tx = find_best_hid_device(mgr, DM40_ROLE_TX, &st->tx_pid, NULL);
        if (tx) {
            st->tx_found = true;
            hid_str_prop(tx, CFSTR(kIOHIDProductKey), st->tx_product, sizeof(st->tx_product));
            CFRelease(tx);
        }
        IOHIDDeviceRef rx = find_best_hid_device(mgr, DM40_ROLE_RX, &st->rx_pid, NULL);
        if (rx) {
            st->rx_found = true;
            hid_str_prop(rx, CFSTR(kIOHIDProductKey), st->rx_product, sizeof(st->rx_product));
            CFRelease(rx);
        }
        IOHIDManagerClose(mgr, kIOHIDOptionsTypeNone);
    }
    CFRelease(mgr);
}

bool dm40_hid_enter_bootloader(dm40_role_t role, char *err, size_t err_len) {
    /* TX and RX use distinct Maono HID reboot frames; checksum covers bytes from 0xC4 onward. */
    static const uint8_t tx_cmd[11] = {0xC4, 0x0B, 0x00, 0x00, 0x03, 0x88, 0x20, 0x02, 0x00, 0x84, 0xFE};
    static const uint8_t rx_cmd[11] = {0xC4, 0x0B, 0x00, 0x00, 0x03, 0x88, 0x20, 0x01, 0x00, 0x85, 0xFE};

    IOHIDManagerRef mgr = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    if (!mgr) {
        snprintf(err, err_len, "Failed to initialize HID manager.");
        return false;
    }

    IOReturn mr = IOHIDManagerOpen(mgr, kIOHIDOptionsTypeNone);
    if (mr != kIOReturnSuccess) {
        CFRelease(mgr);
        snprintf(err, err_len, "Cannot open HID manager (IOReturn 0x%x).", mr);
        return false;
    }

    uint16_t pid = 0;
    dm40_role_t found_role = DM40_ROLE_UNKNOWN;
    IOHIDDeviceRef dev = find_best_hid_device(mgr, role, &pid, &found_role);
    if (!dev) {
        IOHIDManagerClose(mgr, kIOHIDOptionsTypeNone);
        CFRelease(mgr);
        snprintf(err, err_len, "No Maono DM40 HID device found for %s.", dm40_role_name(role));
        return false;
    }

    IOReturn or_ret = IOHIDDeviceOpen(dev, kIOHIDOptionsTypeNone);
    if (or_ret == kIOReturnNotPermitted) {
        CFRelease(dev);
        IOHIDManagerClose(mgr, kIOHIDOptionsTypeNone);
        CFRelease(mgr);
        snprintf(err, err_len,
                 "macOS blocked HID access. Allow Input Monitoring in System Settings -> Privacy & Security, or unplug/replug in bootloader mode.");
        return false;
    }
    if (or_ret != kIOReturnSuccess) {
        CFRelease(dev);
        IOHIDManagerClose(mgr, kIOHIDOptionsTypeNone);
        CFRelease(mgr);
        snprintf(err, err_len, "Failed to open HID interface (IOReturn 0x%x).", or_ret);
        return false;
    }

    bool use_id_4b = has_output_report_id(dev, 0x4B);
    uint8_t pkt[64];
    memset(pkt, 0, sizeof(pkt));
    const uint8_t *payload = (found_role == DM40_ROLE_RX) ? rx_cmd : tx_cmd;
    if (use_id_4b) {
        pkt[0] = 0x4B;
        memcpy(pkt + 1, payload, 11);
    } else {
        memcpy(pkt, payload, 11);
    }

    IOReturn sr = kIOReturnError;
    for (int attempt = 0; attempt < 3; attempt++) {
        sr = IOHIDDeviceSetReport(dev, kIOHIDReportTypeOutput, use_id_4b ? 0x4B : 0, pkt, sizeof(pkt));
        if (sr == kIOReturnSuccess) break;
        usleep(64000);
    }

    IOHIDDeviceClose(dev, kIOHIDOptionsTypeNone);
    CFRelease(dev);
    IOHIDManagerClose(mgr, kIOHIDOptionsTypeNone);
    CFRelease(mgr);

    if (sr != kIOReturnSuccess) {
        snprintf(err, err_len, "HID bootloader command failed (IOReturn 0x%x).", sr);
        return false;
    }
    return true;
}

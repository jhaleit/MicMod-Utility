#include "dm40pro.h"

#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#import <IOUSBHost/IOUSBHost.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void read_entry_str(io_registry_entry_t entry, const char *key, char *out, size_t len) {
    out[0] = '\0';
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
    if (!k) return;
    CFTypeRef val = IORegistryEntrySearchCFProperty(entry, kIOServicePlane, k, kCFAllocatorDefault, kIORegistryIterateRecursively);
    if (!val) {
        CFTypeRef dc = IORegistryEntrySearchCFProperty(entry, kIOServicePlane, CFSTR("Device Characteristics"), kCFAllocatorDefault, kIORegistryIterateRecursively);
        if (dc && CFGetTypeID(dc) == CFDictionaryGetTypeID()) {
            val = CFDictionaryGetValue((CFDictionaryRef)dc, k);
            if (val) CFRetain(val);
        }
        if (dc) CFRelease(dc);
    }
    if (val) {
        if (CFGetTypeID(val) == CFStringGetTypeID()) CFStringGetCString((CFStringRef)val, out, (CFIndex)len, kCFStringEncodingUTF8);
        else if (CFGetTypeID(val) == CFDataGetTypeID()) {
            CFIndex dlen = CFDataGetLength((CFDataRef)val);
            if (dlen > (CFIndex)(len - 1)) dlen = (CFIndex)(len - 1);
            CFDataGetBytes((CFDataRef)val, CFRangeMake(0, dlen), (UInt8 *)out);
            out[dlen] = '\0';
        }
        CFRelease(val);
    }
    CFRelease(k);
}

static io_service_t scan_scsi_nubs(char *prod_out, size_t prod_len, char *rev_out, size_t rev_len, char *sum_out, size_t sum_len) {
    static const char *classes[] = { "IOSCSIPeripheralDeviceNub", "IOSCSILogicalUnitNub" };
    size_t used = 0;
    if (sum_out && sum_len) sum_out[0] = '\0';
    for (int c = 0; c < 2; c++) {
        CFMutableDictionaryRef m = IOServiceMatching(classes[c]);
        io_iterator_t it = IO_OBJECT_NULL;
        if (!m || IOServiceGetMatchingServices(kIOMainPortDefault, m, &it) != KERN_SUCCESS) continue;
        io_service_t svc = IO_OBJECT_NULL;
        while ((svc = IOIteratorNext(it)) != IO_OBJECT_NULL) {
            char vid[64] = {0}, pid[64] = {0};
            read_entry_str(svc, "Vendor Identification", vid, sizeof(vid));
            read_entry_str(svc, "Product Identification", pid, sizeof(pid));
            if (!vid[0]) read_entry_str(svc, "Vendor Name", vid, sizeof(vid));
            if (!pid[0]) read_entry_str(svc, "Product Name", pid, sizeof(pid));
            if (sum_out && sum_len && (vid[0] || pid[0])) {
                used += snprintf(sum_out + used, (used < sum_len) ? sum_len - used : 0, "[%s: %s/%s] ", classes[c], vid, pid);
            }
            if (!sum_out && (strcasestr(vid, "SMTLINK") || strcasestr(pid, "SMTLINK"))) {
                if (prod_out && prod_len) snprintf(prod_out, prod_len, "%s", pid);
                if (rev_out && rev_len) read_entry_str(svc, "Product Revision Level", rev_out, rev_len);
                IOObjectRelease(it);
                return svc;
            }
            IOObjectRelease(svc);
        }
        IOObjectRelease(it);
    }
    if (sum_out && sum_len && !sum_out[0]) snprintf(sum_out, sum_len, "[No SCSI nubs in registry]");
    return IO_OBJECT_NULL;
}

static io_service_t match_smtlink_usb(void) {
    CFMutableDictionaryRef m = [IOUSBHostDevice createMatchingDictionaryWithVendorID:@(SMTLINK_VID)
        productID:@(SMTLINK_PID) bcdDevice:nil deviceClass:nil deviceSubclass:nil deviceProtocol:nil speed:nil productIDArray:nil];
    return m ? IOServiceGetMatchingService(kIOMainPortDefault, m) : IO_OBJECT_NULL;
}

bool dm40_scsi_probe(dm40_device_status_t *st) {
    char prod[64] = {0}, rev[32] = {0};
    io_service_t svc = scan_scsi_nubs(prod, sizeof(prod), rev, sizeof(rev), NULL, 0);
    if (svc != IO_OBJECT_NULL) {
        IOObjectRelease(svc);
        st->scsi_found = true;
        st->update_from_load = (strcasestr(prod, "UPDATE") != NULL);
        snprintf(st->scsi_info, sizeof(st->scsi_info), "SMTLINK %s (%s)", prod[0] ? prod : "DEVICE", rev[0] ? rev : "bootloader");
        return true;
    }
    io_service_t usvc = match_smtlink_usb();
    if (usvc == IO_OBJECT_NULL) return false;
    IOObjectRelease(usvc);
    st->scsi_found = true;
    snprintf(st->scsi_info, sizeof(st->scsi_info), "SMTLINK USB Bootloader (0x301A:0x2800)");
    return true;
}

void dm40_scsi_debug_summary(char *out, size_t out_len) {
    if (out && out_len) scan_scsi_nubs(NULL, 0, NULL, 0, out, out_len);
}

static IOUSBHostDevice *s_hdev = nil;
static IOUSBHostInterface *s_hifc = nil;
static IOUSBHostPipe *s_in_pipe = nil;
static IOUSBHostPipe *s_out_pipe = nil;
static uint32_t s_tag = 0;

static io_service_t find_bootloader_usb_device(void) {
    io_service_t dev = match_smtlink_usb();
    if (dev != IO_OBJECT_NULL) return dev;
    io_service_t cur = scan_scsi_nubs(NULL, 0, NULL, 0, NULL, 0);
    while (cur != IO_OBJECT_NULL) {
        if (IOObjectConformsTo(cur, "IOUSBHostDevice")) return cur;
        io_service_t parent = IO_OBJECT_NULL;
        kern_return_t kr = IORegistryEntryGetParentEntry(cur, kIOServicePlane, &parent);
        IOObjectRelease(cur);
        cur = (kr == KERN_SUCCESS) ? parent : IO_OBJECT_NULL;
    }
    return IO_OBJECT_NULL;
}

static bool open_interface_and_pipes(io_service_t devSvc, NSError **uerr) {
    io_service_t ifcSvc = IO_OBJECT_NULL;
    for (int w = 0; w < 15 && ifcSvc == IO_OBJECT_NULL; w++) {
        io_iterator_t it = IO_OBJECT_NULL;
        if (IORegistryEntryGetChildIterator(devSvc, kIOServicePlane, &it) == KERN_SUCCESS) {
            io_service_t child = IO_OBJECT_NULL;
            while ((child = IOIteratorNext(it)) != IO_OBJECT_NULL) {
                if (IOObjectConformsTo(child, "IOUSBHostInterface")) { ifcSvc = child; break; }
                IOObjectRelease(child);
            }
            IOObjectRelease(it);
        }
        if (ifcSvc == IO_OBJECT_NULL) usleep(20000);
    }
    if (ifcSvc == IO_OBJECT_NULL) return false;
    s_hifc = [[IOUSBHostInterface alloc] initWithIOService:ifcSvc options:IOUSBHostObjectInitOptionsDeviceSeize queue:nil error:uerr interestHandler:nil];
    if (!s_hifc) s_hifc = [[IOUSBHostInterface alloc] initWithIOService:ifcSvc options:IOUSBHostObjectInitOptionsNone queue:nil error:uerr interestHandler:nil];
    IOObjectRelease(ifcSvc);
    if (!s_hifc) return false;
    const IOUSBConfigurationDescriptor *cd = s_hifc.configurationDescriptor;
    const IOUSBInterfaceDescriptor *idsc = s_hifc.interfaceDescriptor;
    const IOUSBEndpointDescriptor *ep = NULL;
    uint8_t inAddr = 0, outAddr = 0;
    while (cd && idsc && (ep = IOUSBGetNextEndpointDescriptor(cd, idsc, (const IOUSBDescriptorHeader *)ep)) != NULL) {
        if ((ep->bmAttributes & 0x03u) == kIOUSBEndpointTypeBulk) {
            if (ep->bEndpointAddress & 0x80u) inAddr = ep->bEndpointAddress;
            else outAddr = ep->bEndpointAddress;
        }
    }
    if (inAddr) s_in_pipe = [s_hifc copyPipeWithAddress:inAddr error:uerr];
    if (outAddr) s_out_pipe = [s_hifc copyPipeWithAddress:outAddr error:uerr];
    return (s_in_pipe && s_out_pipe);
}

void dm40_bot_close(bool surrendered) {
    @autoreleasepool {
        s_in_pipe = nil; s_out_pipe = nil;
        if (s_hifc) { [s_hifc destroy]; s_hifc = nil; }
        if (s_hdev) {
            if (surrendered) [s_hdev destroyWithOptions:IOUSBHostObjectDestroyOptionsDeviceSurrender];
            else [s_hdev destroy];
            s_hdev = nil;
        }
    }
}

bool dm40_bot_xfer(const uint8_t *cdb, uint8_t cdb_len, void *buf, uint32_t len,
                   bool dir_in, bool allow_disc, char *err, size_t err_len) {
    @autoreleasepool {
        if (!s_in_pipe || !s_out_pipe || cdb_len == 0 || cdb_len > 16) {
            snprintf(err, err_len, "USB BOT pipes not open."); return false;
        }
        uint8_t cbw[31] = {'U', 'S', 'B', 'C'};
        uint32_t tag = ++s_tag;
        memcpy(cbw + 4, &tag, 4); memcpy(cbw + 8, &len, 4);
        cbw[12] = (len > 0 && dir_in) ? 0x80u : 0x00u; cbw[14] = cdb_len;
        memcpy(cbw + 15, cdb, cdb_len);
        NSError *uerr = nil; NSUInteger xfer = 0;
        if (![s_out_pipe sendIORequestWithData:[NSMutableData dataWithBytes:cbw length:31] bytesTransferred:&xfer completionTimeout:10.0 error:&uerr]) {
            if (allow_disc) return true;
            snprintf(err, err_len, "BOT CBW failed (0x%x): %s", cdb[0], uerr ? uerr.localizedDescription.UTF8String : "error");
            return false;
        }
        if (len > 0) {
            NSMutableData *dbuf = dir_in ? [NSMutableData dataWithLength:len] : [NSMutableData dataWithBytes:buf length:len];
            IOUSBHostPipe *p = dir_in ? s_in_pipe : s_out_pipe;
            if (![p sendIORequestWithData:dbuf bytesTransferred:&xfer completionTimeout:10.0 error:&uerr]) {
                if (allow_disc) return true;
                [p clearStallWithError:nil];
                if (!dir_in) { snprintf(err, err_len, "BOT Data OUT failed (0x%x): %s", cdb[0], uerr ? uerr.localizedDescription.UTF8String : "error"); return false; }
            } else if (dir_in && buf) {
                memcpy(buf, dbuf.bytes, xfer < len ? xfer : len);
            }
        }
        NSMutableData *cswData = [NSMutableData dataWithLength:13];
        if (![s_in_pipe sendIORequestWithData:cswData bytesTransferred:&xfer completionTimeout:10.0 error:&uerr]) {
            if (allow_disc) return true;
            [s_in_pipe clearStallWithError:nil];
            if (![s_in_pipe sendIORequestWithData:cswData bytesTransferred:&xfer completionTimeout:10.0 error:&uerr]) {
                snprintf(err, err_len, "BOT CSW failed (0x%x): %s", cdb[0], uerr ? uerr.localizedDescription.UTF8String : "error");
                return false;
            }
        }
        const uint8_t *csw = (const uint8_t *)cswData.bytes;
        if (xfer != 13 || memcmp(csw, "USBS", 4) != 0 || csw[12] != 0) {
            if (allow_disc) return true;
            snprintf(err, err_len, "BOT status error for 0x%02X (status=%u).", cdb[0], (unsigned)csw[12]);
            return false;
        }
        return true;
    }
}

bool dm40_bot_open(bool *out_upd, char *inq_out, size_t inq_len, char *err, size_t err_len) {
    @autoreleasepool {
        dm40_bot_close(false);
        NSError *uerr = nil;
        for (int attempt = 0; attempt < 4; attempt++) {
            io_service_t devSvc = find_bootloader_usb_device();
            if (devSvc == IO_OBJECT_NULL) { snprintf(err, err_len, "SMTLINK USB bootloader not found."); return false; }
            uerr = nil;
            s_hdev = [[IOUSBHostDevice alloc] initWithIOService:devSvc options:IOUSBHostObjectInitOptionsDeviceCapture queue:nil error:&uerr interestHandler:nil];
            if (s_hdev && (([s_hdev configureWithValue:1 matchInterfaces:YES error:&uerr] && open_interface_and_pipes(devSvc, &uerr)) ||
                           ([s_hdev configureWithValue:1 matchInterfaces:NO error:&uerr] && open_interface_and_pipes(devSvc, &uerr)))) {
                IOObjectRelease(devSvc); break;
            }
            IOObjectRelease(devSvc); dm40_bot_close(false); usleep(200000);
        }
        if (!s_in_pipe || !s_out_pipe) {
            snprintf(err, err_len, "Failed capturing SMTLINK USB: %s", uerr ? uerr.localizedDescription.UTF8String : "no endpoints");
            return false;
        }
        uint8_t inq_cdb[6] = {0x12, 0, 0, 0, 36, 0}, inq_buf[36] = {0};
        if (!dm40_bot_xfer(inq_cdb, 6, inq_buf, 36, true, false, err, err_len)) { dm40_bot_close(false); return false; }
        for (size_t i = 8; i < 36 && i - 8 + 1 < inq_len; i++) {
            inq_out[i - 8] = (inq_buf[i] >= 0x20 && inq_buf[i] < 0x7F) ? (char)inq_buf[i] : ' ';
        }
        inq_out[(36 - 8 + 1 < inq_len) ? 36 - 8 : inq_len - 1] = '\0';
        *out_upd = (strstr(inq_out, "UPDATE") != NULL);
        uint8_t open_cdb[16] = {0xC0, 0x81, *out_upd ? 0x08u : 0x04u};
        if (!dm40_bot_xfer(open_cdb, 16, NULL, 0, false, false, err, err_len)) { dm40_bot_close(false); return false; }
        return true;
    }
}

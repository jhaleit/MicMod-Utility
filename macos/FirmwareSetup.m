#import "FirmwareSetup.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static NSString *const kTxFile = @"DM40_Pro_TX_V1.0.6_20250423.up";
static NSString *const kRxFile = @"DM40_Pro_RX_V1.0.6_20250423.up";
static NSString *const kRstFile = @"reset_6801.bin";

static uint16_t rd_le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
NSString *DM40FirmwareDirectory(void) { return [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/DM40 Pro Firmware"]; }

static BOOL valid_up_role(NSString *path, dm40_role_t expected) {
    dm40_up_image_t img; char err[128] = "";
    if (!dm40_load_up(path.UTF8String, &img, err, sizeof(err))) return NO;
    BOOL ok = (img.role == expected);
    dm40_free_up(&img);
    return ok;
}

BOOL DM40HasValidFirmware(NSString *dir) {
    if (!dir.length) return NO;
    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:[dir stringByAppendingPathComponent:kRstFile] error:nil];
    if (!attrs || [attrs fileSize] != 0x2000u) return NO;
    return valid_up_role([dir stringByAppendingPathComponent:kTxFile], DM40_ROLE_TX) &&
           valid_up_role([dir stringByAppendingPathComponent:kRxFile], DM40_ROLE_RX);
}

static BOOL run_extract_tool(NSString *exe, NSArray<NSString *> *args) {
    NSTask *t = [[NSTask alloc] init];
    t.executableURL = [NSURL fileURLWithPath:exe]; t.arguments = args;
    t.standardOutput = [NSFileHandle fileHandleWithNullDevice]; t.standardError = [NSFileHandle fileHandleWithNullDevice];
    if (![t launchAndReturnError:nil]) return NO;
    [t waitUntilExit];
    return t.terminationStatus == 0;
}

static void scan_bytes_for_firmware(NSData *data, NSString *fileName, NSString *candPath,
                                    NSData **txOut, NSData **rxOut, NSData **rstOut) {
    const uint8_t *base = (const uint8_t *)data.bytes;
    size_t len = (size_t)data.length;
    if (!base || len < 0x2000u) return;

    if (!*rstOut && [fileName isEqualToString:kRstFile] && len == 0x2000u) {
        *rstOut = data;
    }
    if (!*rstOut) {
        static const uint8_t rst_hdr[16] = {
            0xF0, 0x8D, 0x83, 0x00, 0x0D, 0x02, 0x82, 0x00,
            0xF1, 0x14, 0x82, 0x00, 0xF1, 0x14, 0x82, 0x00
        };
        size_t pos = 0;
        while (pos + 0x2000u <= len) {
            const uint8_t *m = memmem(base + pos, len - pos, rst_hdr, sizeof(rst_hdr));
            if (!m) break;
            size_t off = (size_t)(m - base);
            if (off + 0x2000u <= len && dm40_crc16(m, 0x2000u) == 0x83CEu) {
                *rstOut = [NSData dataWithBytes:m length:0x2000u];
                break;
            }
            pos = off + 1u;
        }
    }

    size_t pos = 0;
    while ((!*txOut || !*rxOut) && pos + 0x5000u <= len) {
        const uint8_t *m = memmem(base + pos, len - pos, "CONFIG\0", 7);
        if (!m) break;
        size_t off = (size_t)(m - base);
        if (off + 0x100u <= len && memcmp(m + 0x16u, "SL6801", 6) == 0 && rd_le16(m + 0xFEu) == 0xAA55u) {
            uint32_t plen = rd_le32(m + 0x10u);
            size_t total = (size_t)plen + 0x100u;
            if (plen >= 0x4F00u && off + total <= len && dm40_crc16(m + 0x100u, plen) == rd_le16(m + 0x14u)) {
                NSData *cand = [NSData dataWithBytes:m length:total];
                if ([cand writeToFile:candPath atomically:NO]) {
                    dm40_up_image_t img; char ignore[64];
                    if (dm40_load_up(candPath.UTF8String, &img, ignore, sizeof(ignore))) {
                        if (img.role == DM40_ROLE_TX && !*txOut) *txOut = cand;
                        else if (img.role == DM40_ROLE_RX && !*rxOut) *rxOut = cand;
                        dm40_free_up(&img);
                    }
                }
                pos = off + total;
                continue;
            }
        }
        pos = off + 1u;
    }
}

BOOL DM40ExtractFirmwareFromZip(NSString *zipPath, NSString *destDir,
                                dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx,
                                char *err, size_t errLen) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *tmpDir = [NSString stringWithFormat:@"/tmp/dm40_fw_extract_%d_%u", (int)getpid(), arc4random()];
    if (![fm createDirectoryAtPath:tmpDir withIntermediateDirectories:YES attributes:nil error:nil]) {
        snprintf(err, errLen, "Failed creating temporary extraction folder.");
        return NO;
    }
    if (pfn) pfn(0.84, "Extracting downloaded archive...", ctx);
    if (lfn) lfn("Unzipping official Maono archive...", ctx);
    BOOL okZip = run_extract_tool(@"/usr/bin/ditto", @[@"-xk", zipPath, tmpDir]) ||
                 run_extract_tool(@"/usr/bin/unzip", @[@"-oq", zipPath, @"-d", tmpDir]);
    if (!okZip) {
        [fm removeItemAtPath:tmpDir error:nil];
        snprintf(err, errLen, "Failed extracting downloaded ZIP archive.");
        return NO;
    }

    if (pfn) pfn(0.90, "Scanning archive for TX, RX, and reset firmware...", ctx);
    if (lfn) lfn("Extracting TX, RX, and reset_6801.bin firmware images...", ctx);
    NSData *txData = nil, *rxData = nil, *rstData = nil;
    NSString *candPath = [tmpDir stringByAppendingPathComponent:@"_cand.up"];
    NSDirectoryEnumerator *en = [fm enumeratorAtPath:tmpDir];
    NSString *rel = nil;
    while ((rel = [en nextObject]) != nil) {
        if (txData && rxData && rstData) break;
        if ([rel isEqualToString:@"_cand.up"]) continue;
        NSString *full = [tmpDir stringByAppendingPathComponent:rel];
        BOOL isDir = NO;
        if (![fm fileExistsAtPath:full isDirectory:&isDir] || isDir) continue;
        NSData *d = [NSData dataWithContentsOfFile:full options:NSDataReadingMappedIfSafe error:nil];
        if (d) scan_bytes_for_firmware(d, rel.lastPathComponent, candPath, &txData, &rxData, &rstData);
    }

    BOOL ok = NO;
    if (!txData || !rxData || !rstData) {
        snprintf(err, errLen, "Archive did not contain valid TX, RX, and reset_6801.bin images (missing:%s%s%s).",
                 txData ? "" : " TX", rxData ? "" : " RX", rstData ? "" : " reset");
    } else if (![fm createDirectoryAtPath:destDir withIntermediateDirectories:YES attributes:nil error:nil] ||
               ![txData writeToFile:[destDir stringByAppendingPathComponent:kTxFile] atomically:YES] ||
               ![rxData writeToFile:[destDir stringByAppendingPathComponent:kRxFile] atomically:YES] ||
               ![rstData writeToFile:[destDir stringByAppendingPathComponent:kRstFile] atomically:YES] ||
               !DM40HasValidFirmware(destDir)) {
        snprintf(err, errLen, "Failed writing verified firmware into %s.", destDir.UTF8String);
    } else {
        ok = YES;
    }
    [fm removeItemAtPath:tmpDir error:nil];
    return ok;
}

@interface DM40FirmwareDownloader ()
@property (copy) NSString *destDir;
@property (copy) void (^onProgress)(double, NSString *);
@property (copy) void (^onLog)(NSString *);
@property (copy) void (^onDone)(BOOL, NSString *);
@property (strong) NSURLSession *session;
@end

@implementation DM40FirmwareDownloader

static void dl_prog_cb(double frac, const char *status, void *ctx) {
    DM40FirmwareDownloader *self = (__bridge DM40FirmwareDownloader *)ctx;
    NSString *s = status ? [NSString stringWithUTF8String:status] : @"";
    if (self.onProgress) dispatch_async(dispatch_get_main_queue(), ^{ self.onProgress(frac, s); });
}

static void dl_log_cb(const char *line, void *ctx) {
    DM40FirmwareDownloader *self = (__bridge DM40FirmwareDownloader *)ctx;
    NSString *s = line ? [NSString stringWithUTF8String:line] : @"";
    if (self.onLog) dispatch_async(dispatch_get_main_queue(), ^{ self.onLog(s); });
}

- (void)downloadToDir:(NSString *)destDir progress:(void (^)(double, NSString *))onProgress
                  log:(void (^)(NSString *))onLog completion:(void (^)(BOOL, NSString *))onDone {
    self.destDir = destDir; self.onProgress = onProgress; self.onLog = onLog; self.onDone = onDone;
    self.session = [NSURLSession sessionWithConfiguration:[NSURLSessionConfiguration defaultSessionConfiguration] delegate:self delegateQueue:nil];
    [[self.session downloadTaskWithURL:[NSURL URLWithString:@DM40_OFFICIAL_FW_URL]] resume];
}

- (void)finishWithOk:(BOOL)ok err:(NSString *)err {
    [self.session finishTasksAndInvalidate]; self.session = nil;
    void (^done)(BOOL, NSString *) = self.onDone; self.onDone = nil;
    if (done) dispatch_async(dispatch_get_main_queue(), ^{ done(ok, err); });
}

- (void)URLSession:(NSURLSession *)s downloadTask:(NSURLSessionDownloadTask *)t
      didWriteData:(int64_t)bw totalBytesWritten:(int64_t)tw totalBytesExpectedToWrite:(int64_t)te {
    (void)s; (void)t; (void)bw;
    double frac = (te > 0) ? 0.80 * ((double)tw / (double)te) : 0.1;
    NSString *msg = (te > 0)
        ? [NSString stringWithFormat:@"Downloading firmware (%.1f / %.1f MB)...", tw / 1048576.0, te / 1048576.0]
        : [NSString stringWithFormat:@"Downloading firmware (%.1f MB)...", tw / 1048576.0];
    if (self.onProgress) dispatch_async(dispatch_get_main_queue(), ^{ self.onProgress(frac, msg); });
}

- (void)URLSession:(NSURLSession *)s downloadTask:(NSURLSessionDownloadTask *)t didFinishDownloadingToURL:(NSURL *)loc {
    (void)s;
    NSHTTPURLResponse *resp = [t.response isKindOfClass:[NSHTTPURLResponse class]] ? (NSHTTPURLResponse *)t.response : nil;
    if (resp && (resp.statusCode < 200 || resp.statusCode >= 300)) {
        [self finishWithOk:NO err:[NSString stringWithFormat:@"Download failed (HTTP %ld).", (long)resp.statusCode]];
        return;
    }
    NSString *tmpZip = [NSString stringWithFormat:@"/tmp/dm40_fw_dl_%d.zip", (int)getpid()];
    NSFileManager *fm = [NSFileManager defaultManager];
    [fm removeItemAtPath:tmpZip error:nil];
    NSError *mvErr = nil;
    if (![fm moveItemAtURL:loc toURL:[NSURL fileURLWithPath:tmpZip] error:&mvErr]) {
        [self finishWithOk:NO err:(mvErr.localizedDescription ?: @"Failed saving downloaded archive.")];
        return;
    }
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        char err[256] = "";
        BOOL ok = DM40ExtractFirmwareFromZip(tmpZip, self.destDir, dl_prog_cb, dl_log_cb, (__bridge void *)self, err, sizeof(err));
        [fm removeItemAtPath:tmpZip error:nil];
        [self finishWithOk:ok err:(ok ? nil : [NSString stringWithUTF8String:err])];
    });
}

- (void)URLSession:(NSURLSession *)s task:(NSURLSessionTask *)t didCompleteWithError:(NSError *)error {
    (void)s; (void)t;
    if (error) [self finishWithOk:NO err:error.localizedDescription];
}

@end

#import <Cocoa/Cocoa.h>
#include "dm40pro.h"

#define DM40_OFFICIAL_FW_URL @"https://update.maono.com/limit/DM40Pro_Upgrade_Tool.zip"

NSString *DM40FirmwareDirectory(void);
BOOL DM40HasValidFirmware(NSString *dir);
BOOL DM40ExtractFirmwareFromZip(NSString *zipPath, NSString *destDir,
                                dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx,
                                char *err, size_t errLen);
NSView *DM40MakeFirmwareSetupView(NSRect frame, id target, SEL openLinkSel, SEL downloadSel, SEL selectZipSel,
                                   NSButton *__autoreleasing *outDownloadBtn,
                                   NSButton *__autoreleasing *outSelectBtn);
NSString *DM40ChooseZipPath(void);
BOOL DM40RunLegalDisclaimer(void);

@interface DM40FirmwareDownloader : NSObject <NSURLSessionDownloadDelegate>
- (void)downloadToDir:(NSString *)destDir
             progress:(void (^)(double frac, NSString *status))onProgress
                  log:(void (^)(NSString *line))onLog
           completion:(void (^)(BOOL ok, NSString *err))onDone;
@end

#import <Cocoa/Cocoa.h>
#include "dm40pro.h"
#import "ModPanel.h"
#import "FirmwareSetup.h"

@interface AppDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@property (strong) NSWindow *window;
@property (strong) NSTextField *dotLabel, *deviceLabel, *progressLabel;
@property (strong) NSProgressIndicator *progressBar;
@property (strong) NSTextView *logView;
@property (strong) ModPanel *modPanel;
@property (strong) NSArray<NSButton *> *actionButtons;
@property (strong) NSButton *refreshBtn, *fwDownloadBtn, *fwSelectBtn;
@property (strong) NSView *fwSetupView;
@property (strong) DM40FirmwareDownloader *fwDownloader;
@property (strong) NSTimer *pollTimer;
@property (strong) dispatch_queue_t usbQueue;
@property (assign) BOOL busy, firmwareReady;
@property (assign) dm40_device_status_t lastStatus;
@end

static void on_progress_c(double frac, const char *status, void *ctx) {
    AppDelegate *app = (__bridge AppDelegate *)ctx;
    NSString *str = status ? [NSString stringWithUTF8String:status] : @"";
    dispatch_async(dispatch_get_main_queue(), ^{ app.progressBar.doubleValue = frac; app.progressLabel.stringValue = str; });
}

static void on_log_c(const char *line, void *ctx) {
    AppDelegate *app = (__bridge AppDelegate *)ctx;
    NSString *str = line ? [NSString stringWithUTF8String:line] : @"";
    dispatch_async(dispatch_get_main_queue(), ^{
        NSDictionary *a = @{NSFontAttributeName: app.logView.font, NSForegroundColorAttributeName: [NSColor labelColor]};
        [app.logView.textStorage appendAttributedString:[[NSAttributedString alloc] initWithString:[str stringByAppendingString:@"\n"] attributes:a]];
        [app.logView scrollRangeToVisible:NSMakeRange(app.logView.string.length, 0)];
    });
}

@implementation AppDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    if (!DM40RunLegalDisclaimer()) {
        [NSApp terminate:nil];
        return;
    }
    self.usbQueue = dispatch_queue_create("org.micmod.utility.usb", DISPATCH_QUEUE_SERIAL);
    [self buildWindow];
    self.firmwareReady = DM40HasValidFirmware([self firmwareDir]);
    [self applyAppState];
    if (self.firmwareReady) {
        on_log_c("Ready. Connect DM40 Pro Mic (TX) or Receiver (RX) via USB-C, pick options above, then flash.", (__bridge void *)self);
        [self refreshStatus];
    } else {
        self.dotLabel.textColor = [NSColor systemGrayColor];
        self.deviceLabel.stringValue = @"Firmware required — download official firmware below to enable app";
        self.progressLabel.stringValue = @"Official firmware not found in ~/Documents/DM40 Pro Firmware";
        on_log_c("Official firmware not found in ~/Documents/DM40 Pro Firmware. Click Download Firmware below to fetch and extract it.", (__bridge void *)self);
    }
    self.pollTimer = [NSTimer scheduledTimerWithTimeInterval:2.0 target:self selector:@selector(refreshStatus) userInfo:nil repeats:YES];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)s { (void)s; return YES; }
- (void)applicationWillTerminate:(NSNotification *)n { (void)n; [self.modPanel saveSettings]; dm40_usb_shutdown_helper(); }
- (void)windowWillClose:(NSNotification *)n { (void)n; [self.modPanel saveSettings]; }
- (BOOL)windowShouldClose:(NSWindow *)s {
    (void)s;
    if (!self.busy) return YES;
    DM40Prompt(@"Operation in Progress", @"Wait until the current operation completes.", @[@"OK"], NO);
    return NO;
}

- (void)buildWindow {
    NSUInteger sm = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 680, 750) styleMask:sm backing:NSBackingStoreBuffered defer:NO];
    self.window.title = @"MicMod Utility — Unofficial Patcher for DM40 Pro"; self.window.delegate = self;
    NSView *cv = self.window.contentView;
    [cv addSubview:DM40MakeLabel(@"MicMod Utility", NSMakeRect(20, 708, 640, 24), 16, YES, nil)];
    [cv addSubview:DM40MakeLabel(@"Unofficial firmware customizer for DM40 Pro — DSP, 14-Band SLEQ, Filters, RGB & USB", NSMakeRect(20, 686, 640, 18), 12, NO, [NSColor secondaryLabelColor])];
    NSBox *box = [[NSBox alloc] initWithFrame:NSMakeRect(20, 630, 640, 48)]; box.titlePosition = NSNoTitle;
    self.dotLabel = DM40MakeLabel(@"●", NSMakeRect(12, 13, 18, 20), 14, YES, [NSColor systemGrayColor]);
    self.deviceLabel = DM40MakeLabel(@"Scanning USB devices...", NSMakeRect(34, 14, 490, 18), 13, NO, nil);
    NSButton *refBtn = DM40MakeButton(@"Refresh", NSMakeRect(538, 9, 88, 28), self, @selector(refreshStatus));
    [box addSubview:self.dotLabel]; [box addSubview:self.deviceLabel]; [box addSubview:refBtn]; [cv addSubview:box];
    self.modPanel = [[ModPanel alloc] initWithFrame:NSMakeRect(20, 336, 640, 284)]; [cv addSubview:self.modPanel];
    self.actionButtons = @[
        DM40MakeButton(@"Backup Current", NSMakeRect(20, 294, 206, 32), self, @selector(onBackup:)),
        DM40MakeButton(@"Modify & Flash Firmware", NSMakeRect(237, 294, 206, 32), self, @selector(onModifyAndFlash:)),
        DM40MakeButton(@"Restore Stock...", NSMakeRect(454, 294, 206, 32), self, @selector(onRestoreStock:)),
        DM40MakeButton(@"Export Modified .up...", NSMakeRect(20, 254, 206, 30), self, @selector(onExportModified:)),
        DM40MakeButton(@"Flash Custom .up...", NSMakeRect(237, 254, 206, 30), self, @selector(onFlashCustom:)),
        DM40MakeButton(@"Open Backups Folder", NSMakeRect(454, 254, 206, 30), self, @selector(onOpenBackups:)),
        refBtn
    ];
    for (NSButton *b in self.actionButtons) if (b != refBtn) [cv addSubview:b];
    self.refreshBtn = refBtn;
    DM40ApplyButtonTooltips(self.actionButtons);
    NSButton *dlBtn = nil, *selBtn = nil;
    self.fwSetupView = DM40MakeFirmwareSetupView(NSMakeRect(20, 254, 640, 72), self,
                                                 @selector(onOpenFirmwareLink:),
                                                 @selector(onDownloadFirmware:),
                                                 @selector(onSelectFirmwareZip:),
                                                 &dlBtn, &selBtn);
    self.fwDownloadBtn = dlBtn;
    self.fwSelectBtn = selBtn;
    [cv addSubview:self.fwSetupView];
    self.progressBar = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(20, 226, 640, 16)];
    self.progressBar.indeterminate = NO; self.progressBar.maxValue = 1.0;
    self.progressLabel = DM40MakeLabel(@"Ready", NSMakeRect(20, 204, 640, 18), 12, NO, [NSColor secondaryLabelColor]);
    [cv addSubview:self.progressBar]; [cv addSubview:self.progressLabel];
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(20, 20, 640, 178)];
    sv.hasVerticalScroller = YES; sv.borderType = NSBezelBorder;
    self.logView = [[NSTextView alloc] initWithFrame:sv.bounds]; self.logView.editable = NO;
    self.logView.font = [NSFont monospacedSystemFontOfSize:11.5 weight:NSFontWeightRegular];
    sv.documentView = self.logView; [cv addSubview:sv]; [self.window center]; [self.window makeKeyAndOrderFront:nil];
}
- (NSString *)firmwareDir {
    return DM40FirmwareDirectory();
}
- (NSString *)stockPathForRole:(dm40_role_t)r {
    return [[self firmwareDir] stringByAppendingPathComponent:(r == DM40_ROLE_RX ? @"DM40_Pro_RX_V1.0.6_20250423.up" : @"DM40_Pro_TX_V1.0.6_20250423.up")];
}
- (NSString *)backupsDir {
    NSString *p = [[[NSBundle mainBundle] bundlePath] stringByDeletingLastPathComponent];
    return [[NSFileManager defaultManager] isWritableFileAtPath:p] ? [p stringByAppendingPathComponent:@"backups"]
                                                                   : [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/DM40Pro_Backups"];
}
- (void)applyAppState {
    BOOL active = self.firmwareReady && !self.busy;
    self.fwSetupView.hidden = self.firmwareReady;
    for (NSButton *b in self.actionButtons) {
        b.enabled = active;
        if (b != self.refreshBtn) b.hidden = !self.firmwareReady;
    }
    [self.modPanel setControlsEnabled:active];
    self.fwDownloadBtn.enabled = !self.busy;
    self.fwSelectBtn.enabled = !self.busy;
}
- (void)setUiBusy:(BOOL)busy {
    self.busy = busy;
    [self applyAppState];
}

- (IBAction)onOpenFirmwareLink:(id)sender {
    (void)sender;
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:@DM40_OFFICIAL_FW_URL]];
}

- (void)finishFirmwareInstall:(BOOL)ok err:(NSString *)err failTitle:(NSString *)failTitle {
    self.fwDownloader = nil;
    self.firmwareReady = DM40HasValidFirmware([self firmwareDir]);
    self.busy = NO;
    [self applyAppState];
    if (ok && self.firmwareReady) {
        self.progressBar.doubleValue = 1.0;
        self.progressLabel.stringValue = @"Firmware ready.";
        on_log_c("Firmware installed to ~/Documents/DM40 Pro Firmware. All features enabled.", (__bridge void *)self);
        [self refreshStatus];
    } else {
        self.progressBar.doubleValue = 0.0;
        self.progressLabel.stringValue = @"Firmware setup failed.";
        NSString *msg = err.length ? err : @"Failed to download or extract firmware.";
        on_log_c([@"ERROR: " stringByAppendingString:msg].UTF8String, (__bridge void *)self);
        DM40Prompt(failTitle, msg, @[@"OK"], YES);
    }
}

- (IBAction)onDownloadFirmware:(id)sender {
    (void)sender;
    if (self.busy) return;
    [self setUiBusy:YES];
    self.progressBar.doubleValue = 0.0;
    self.progressLabel.stringValue = @"Connecting to Maono download server...";
    on_log_c("=== Downloading Official Maono Firmware ===", (__bridge void *)self);
    self.fwDownloader = [[DM40FirmwareDownloader alloc] init];
    [self.fwDownloader downloadToDir:[self firmwareDir]
                            progress:^(double frac, NSString *status) {
        self.progressBar.doubleValue = frac;
        self.progressLabel.stringValue = status;
    } log:^(NSString *line) {
        on_log_c(line.UTF8String, (__bridge void *)self);
    } completion:^(BOOL ok, NSString *err) {
        [self finishFirmwareInstall:ok err:err failTitle:@"Download Failed"];
    }];
}

- (IBAction)onSelectFirmwareZip:(id)sender {
    (void)sender;
    if (self.busy) return;
    NSString *zipPath = DM40ChooseZipPath();
    if (!zipPath) return;
    [self setUiBusy:YES];
    self.progressBar.doubleValue = 0.2;
    self.progressLabel.stringValue = @"Importing firmware archive...";
    on_log_c([NSString stringWithFormat:@"=== Importing Firmware ZIP: %@ ===", zipPath.lastPathComponent].UTF8String, (__bridge void *)self);
    NSString *dst = [self firmwareDir];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        char err[256] = "";
        BOOL ok = DM40ExtractFirmwareFromZip(zipPath, dst, on_progress_c, on_log_c, (__bridge void *)self, err, sizeof(err));
        NSString *errStr = ok ? nil : [NSString stringWithUTF8String:err];
        dispatch_async(dispatch_get_main_queue(), ^{
            [self finishFirmwareInstall:ok err:errStr failTitle:@"Import Failed"];
        });
    });
}

- (void)refreshStatus {
    if (self.busy || !self.firmwareReady) return;
    dispatch_async(self.usbQueue, ^{
        dm40_device_status_t st;
        dm40_probe_status(&st);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self.busy) return;
            self.lastStatus = st;
            if (st.scsi_found && (st.tx_found || st.rx_found)) {
                self.dotLabel.textColor = [NSColor systemOrangeColor];
                self.deviceLabel.stringValue = [NSString stringWithFormat:@"Bootloader: %s | Also: %@%@", st.scsi_info,
                    st.tx_found ? [NSString stringWithFormat:@"Mic TX (0x%04X)", st.tx_pid] : @"",
                    st.rx_found ? [NSString stringWithFormat:@"%@Adapter RX (0x%04X)", st.tx_found ? @" + " : @"", st.rx_pid] : @""];
            } else if (st.scsi_found) {
                self.dotLabel.textColor = [NSColor systemOrangeColor];
                self.deviceLabel.stringValue = [NSString stringWithFormat:@"Bootloader mode: %s (ready)", st.scsi_info];
            } else if (st.tx_found && st.rx_found) {
                self.dotLabel.textColor = [NSColor systemGreenColor];
                self.deviceLabel.stringValue = [NSString stringWithFormat:@"Both connected: Mic (TX, 0x%04X) + Wireless Adapter (RX, 0x%04X)", st.tx_pid, st.rx_pid];
            } else if (st.tx_found || st.rx_found) {
                self.dotLabel.textColor = [NSColor systemGreenColor];
                const char *p = st.tx_found ? (st.tx_product[0] ? st.tx_product : "Maono DM40 TX") : (st.rx_product[0] ? st.rx_product : "Maono DM40 RX");
                self.deviceLabel.stringValue = [NSString stringWithFormat:@"Connected: %s (%s, 0x%04X)", p,
                    st.tx_found ? "Microphone TX" : "Wireless Adapter RX", st.tx_found ? st.tx_pid : st.rx_pid];
            } else {
                self.dotLabel.textColor = [NSColor systemGrayColor];
                self.deviceLabel.stringValue = @"No DM40 Pro device detected over USB-C";
            }
        });
    });
}

- (dm40_role_t)resolveRoleWithTitle:(NSString *)title {
    dm40_device_status_t st = self.lastStatus;
    if (!st.scsi_found && st.tx_found && !st.rx_found) return DM40_ROLE_TX;
    if (!st.scsi_found && st.rx_found && !st.tx_found) return DM40_ROLE_RX;
    NSString *msg = (st.tx_found && st.rx_found)
        ? @"Both Microphone (TX) and Wireless Adapter (RX) are connected. Select which unit to target:"
        : @"Select which hardware unit to target:";
    NSModalResponse r = DM40Prompt(title, msg, @[@"Microphone (TX)", @"Wireless Adapter (RX)", @"Cancel"], NO);
    return r == NSAlertFirstButtonReturn ? DM40_ROLE_TX : (r == NSAlertSecondButtonReturn ? DM40_ROLE_RX : DM40_ROLE_UNKNOWN);
}

- (void)finishOp:(BOOL)ok title:(NSString *)title okBody:(NSString *)okBody err:(NSString *)err failStatus:(NSString *)fs {
    [self setUiBusy:NO];
    on_log_c((ok ? okBody : [@"ERROR: " stringByAppendingString:err]).UTF8String, (__bridge void *)self);
    if (!ok) on_progress_c(0.0, fs.UTF8String, (__bridge void *)self);
    DM40Prompt(title, (ok ? okBody : err), @[@"OK"], !ok);
    [self refreshStatus];
}

- (void)runFlashPath:(NSString *)upPath label:(NSString *)label removeTemp:(BOOL)unlinkAfter {
    NSString *msg = [NSString stringWithFormat:@"Target: %@\n\nBootloader and wireless pairing are preserved. Keep USB-C connected.", label];
    if (DM40Prompt(@"Confirm Firmware Flash", msg, @[@"Continue", @"Cancel"], NO) != NSAlertFirstButtonReturn) {
        if (unlinkAfter) [[NSFileManager defaultManager] removeItemAtPath:upPath error:nil];
        return;
    }
    [self setUiBusy:YES];
    on_progress_c(0.0, [NSString stringWithFormat:@"Starting %@...", label].UTF8String, (__bridge void *)self);
    on_log_c([NSString stringWithFormat:@"=== Flash: %@ ===", label].UTF8String, (__bridge void *)self);
    NSString *rst = [[self firmwareDir] stringByAppendingPathComponent:@"reset_6801.bin"];
    dispatch_async(self.usbQueue, ^{
        char err[256] = "";
        BOOL ok = dm40_flash_firmware(upPath.UTF8String, rst.UTF8String, on_progress_c, on_log_c, (__bridge void *)self, err, sizeof(err));
        if (unlinkAfter) [[NSFileManager defaultManager] removeItemAtPath:upPath error:nil];
        NSString *errStr = [NSString stringWithUTF8String:err];
        dispatch_async(dispatch_get_main_queue(), ^{
            [self finishOp:ok title:(ok ? @"Flash Complete" : @"Flash Failed")
                    okBody:@"Firmware flashed, verified, and device rebooted." err:errStr failStatus:@"Failed"];
        });
    });
}

- (IBAction)onBackup:(id)sender {
    (void)sender;
    dm40_role_t role = DM40_ROLE_UNKNOWN;
    if (!self.lastStatus.scsi_found && self.lastStatus.tx_found && self.lastStatus.rx_found) {
        role = [self resolveRoleWithTitle:@"Backup Connected Unit"];
        if (role == DM40_ROLE_UNKNOWN) return;
    }
    [self setUiBusy:YES];
    on_progress_c(0.0, "Starting device backup...", (__bridge void *)self);
    on_log_c("=== Backup Current Device ===", (__bridge void *)self);
    NSString *fw = [self firmwareDir], *bk = [self backupsDir], *rst = [fw stringByAppendingPathComponent:@"reset_6801.bin"];
    dispatch_async(self.usbQueue, ^{
        char outDir[512] = "", err[256] = "";
        BOOL ok = dm40_backup_device(role, fw.UTF8String, bk.UTF8String, rst.UTF8String, on_progress_c, on_log_c, (__bridge void *)self, outDir, sizeof(outDir), err, sizeof(err));
        NSString *dirStr = [NSString stringWithUTF8String:outDir], *errStr = [NSString stringWithUTF8String:err];
        dispatch_async(dispatch_get_main_queue(), ^{
            [self finishOp:ok title:(ok ? @"Backup Complete" : @"Backup Failed")
                    okBody:[@"Saved backup to:\n" stringByAppendingString:dirStr] err:errStr failStatus:@"Backup Failed"];
        });
    });
}

- (BOOL)buildModifiedForRole:(dm40_role_t)role outPath:(NSString *)outPath errTitle:(NSString *)errTitle {
    dm40_mod_opts_t opts = [self.modPanel currentOptions];
    char err[256] = "";
    if (!dm40_build_modified_up([self stockPathForRole:role].UTF8String, outPath.UTF8String, &opts, err, sizeof(err))) {
        DM40Prompt(errTitle, [NSString stringWithUTF8String:err], @[@"OK"], YES);
        return NO;
    }
    return YES;
}
- (IBAction)onModifyAndFlash:(id)sender {
    (void)sender;
    dm40_role_t role = [self resolveRoleWithTitle:@"Select Target Device"];
    if (role == DM40_ROLE_UNKNOWN) return;
    NSString *tmpPath = @"/tmp/dm40pro_modified.up";
    if (![self buildModifiedForRole:role outPath:tmpPath errTitle:@"Patch Error"]) return;
    NSString *summary = [self.modPanel summaryText];
    on_log_c([NSString stringWithFormat:@"Built modified %s firmware: %@", dm40_role_name(role), summary].UTF8String, (__bridge void *)self);
    [self runFlashPath:tmpPath label:[NSString stringWithFormat:@"%s [%@]", dm40_role_name(role), summary] removeTemp:YES];
}
- (IBAction)onExportModified:(id)sender {
    (void)sender;
    dm40_role_t role = [self resolveRoleWithTitle:@"Select Firmware Base to Export"];
    if (role == DM40_ROLE_UNKNOWN) return;
    NSString *dst = DM40ChooseUpPath(YES, (role == DM40_ROLE_RX ? @"DM40_Pro_RX_custom.up" : @"DM40_Pro_TX_custom.up"), nil);
    if (!dst || ![self buildModifiedForRole:role outPath:dst errTitle:@"Export Failed"]) return;
    NSString *msg = [NSString stringWithFormat:@"Exported %s (%@) to:\n%@", dm40_role_name(role), [self.modPanel summaryText], dst];
    on_log_c(msg.UTF8String, (__bridge void *)self);
    DM40Prompt(@"Export Complete", msg, @[@"OK"], NO);
}
- (IBAction)onRestoreStock:(id)sender {
    (void)sender;
    dm40_role_t role = [self resolveRoleWithTitle:@"Select Stock Firmware Target"];
    if (role != DM40_ROLE_UNKNOWN) [self runFlashPath:[self stockPathForRole:role] label:[NSString stringWithFormat:@"Stock %s V1.0.6", dm40_role_name(role)] removeTemp:NO];
}
- (IBAction)onFlashCustom:(id)sender {
    (void)sender;
    NSString *p = DM40ChooseUpPath(NO, nil, [self backupsDir]);
    if (p) [self runFlashPath:p label:p.lastPathComponent removeTemp:NO];
}
- (IBAction)onOpenBackups:(id)sender {
    (void)sender;
    NSString *dir = [self backupsDir];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:dir]];
}
@end

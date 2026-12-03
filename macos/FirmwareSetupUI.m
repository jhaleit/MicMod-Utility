#import "FirmwareSetup.h"
#import "ModPanel.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

NSView *DM40MakeFirmwareSetupView(NSRect frame, id target, SEL openLinkSel, SEL downloadSel, SEL selectZipSel,
                                   NSButton *__autoreleasing *outDownloadBtn,
                                   NSButton *__autoreleasing *outSelectBtn) {
    NSView *v = [[NSView alloc] initWithFrame:frame];
    NSButton *linkBtn = [[NSButton alloc] initWithFrame:NSMakeRect(10, 44, frame.size.width - 20, 22)];
    linkBtn.buttonType = NSButtonTypeMomentaryChange;
    linkBtn.bordered = NO;
    linkBtn.target = target;
    linkBtn.action = openLinkSel;

    NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
    ps.alignment = NSTextAlignmentCenter;
    NSFont *font = [NSFont systemFontOfSize:12];
    NSMutableAttributedString *attr = [[NSMutableAttributedString alloc]
        initWithString:@"Firmware download link: "
            attributes:@{NSFontAttributeName: font, NSForegroundColorAttributeName: [NSColor secondaryLabelColor], NSParagraphStyleAttributeName: ps}];
    [attr appendAttributedString:[[NSAttributedString alloc]
        initWithString:@DM40_OFFICIAL_FW_URL
            attributes:@{NSFontAttributeName: font, NSForegroundColorAttributeName: [NSColor linkColor],
                         NSUnderlineStyleAttributeName: @(NSUnderlineStyleSingle), NSParagraphStyleAttributeName: ps}]];
    linkBtn.attributedTitle = attr;
    linkBtn.toolTip = @"Opens the official Maono DM40 Pro firmware archive URL in your web browser.";

    NSButton *dlBtn = DM40MakeButton(@"Download Firmware", NSMakeRect(95, 6, 215, 32), target, downloadSel);
    dlBtn.toolTip = @"Downloads the official Maono DM40 Pro ZIP, extracts TX, RX, and reset_6801.bin into ~/Documents/DM40 Pro Firmware, and enables the app.";

    NSButton *selBtn = DM40MakeButton(@"Select Firmware ZIP...", NSMakeRect(330, 6, 215, 32), target, selectZipSel);
    selBtn.toolTip = @"Lets you choose a locally downloaded DM40Pro_Upgrade_Tool.zip archive and extracts TX, RX, and reset_6801.bin into ~/Documents/DM40 Pro Firmware.";

    [v addSubview:linkBtn];
    [v addSubview:dlBtn];
    [v addSubview:selBtn];
    if (outDownloadBtn) *outDownloadBtn = dlBtn;
    if (outSelectBtn) *outSelectBtn = selBtn;
    return v;
}

NSString *DM40ChooseZipPath(void) {
    NSOpenPanel *p = [NSOpenPanel openPanel];
    UTType *t = [UTType typeWithFilenameExtension:@"zip"];
    if (t) p.allowedContentTypes = @[t];
    p.message = @"Select the official Maono DM40Pro_Upgrade_Tool.zip archive:";
    NSString *dlDir = [NSHomeDirectory() stringByAppendingPathComponent:@"Downloads"];
    if ([[NSFileManager defaultManager] fileExistsAtPath:dlDir]) p.directoryURL = [NSURL fileURLWithPath:dlDir];
    return ([p runModal] == NSModalResponseOK && p.URL) ? p.URL.path : nil;
}

BOOL DM40RunLegalDisclaimer(void) {
    [NSApp activateIgnoringOtherApps:YES];
    NSAlert *a = [[NSAlert alloc] init];
    a.alertStyle = NSAlertStyleWarning;
    a.messageText = @"Legal Disclaimer & Risk Notice";
    a.informativeText =
        @"• Unofficial Utility: This is an independent third-party tool and is not affiliated with, endorsed by, or supported by Maono or SmartLink. All trademarks belong to their respective owners.\n\n"
        @"• No Bundled Firmware: No proprietary firmware binaries are included or redistributed. Official firmware is downloaded directly from Maono or imported from a local archive you provide.\n\n"
        @"• Hardware & Warranty Risk: Modifying or flashing firmware carries inherent risk of malfunction or permanent hardware bricking and may void your manufacturer warranty.\n\n"
        @"• No Warranty: This software is provided strictly \"AS IS\" without warranty of any kind. By clicking \"I Accept\", you acknowledge and assume all risk and responsibility.";
    [a addButtonWithTitle:@"I Accept"];
    NSButton *declineBtn = [a addButtonWithTitle:@"Decline & Quit"];
    declineBtn.keyEquivalent = @"\033";
    return ([a runModal] == NSAlertFirstButtonReturn);
}

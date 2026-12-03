#import <Cocoa/Cocoa.h>
#include "dm40pro.h"

NSTextField *DM40MakeLabel(NSString *t, NSRect r, CGFloat sz, BOOL bold, NSColor *c);
NSButton *DM40MakeButton(NSString *title, NSRect r, id target, SEL action);
NSModalResponse DM40Prompt(NSString *title, NSString *body, NSArray<NSString *> *btns, BOOL isErr);
NSString *DM40ChooseUpPath(BOOL save, NSString *defaultName, NSString *startDir);
void DM40ApplyButtonTooltips(NSArray<NSButton *> *buttons);

@interface ModPanel : NSBox <NSTextFieldDelegate>
@property (strong) NSTabView *tabs;
@property (strong) NSPopUpButton *denoisePop, *hpMaxPop, *lpfPop, *eqPop, *sleqPop;
@property (strong) NSPopUpButton *drcPop, *drcThreshPop, *rgbModePop, *rgbColPop;
@property (strong) NSPopUpButton *tonePop, *sleepPop, *lowBatPop, *rfBufPop;
@property (strong) NSSlider *denoiseSlider, *knobSlider, *digSlider, *bassSlider;
@property (strong) NSSlider *midSlider, *trebSlider, *preampSlider, *rgbBrSlider;
@property (strong) NSTextField *denoiseLbl, *knobLbl, *digLbl, *bassLbl, *midLbl;
@property (strong) NSTextField *trebLbl, *preampLbl, *rgbBrLbl;
@property (strong) NSTextField *micField, *hpField, *hpfField, *usbField, *serialField;
@property (strong) NSButton *micMuteChk, *sidetoneOffChk, *noGateChk, *rgbOffChk, *bypassDspChk;
@property (strong) NSButton *lockVcChk, *nvramChk, *rxSyncChk, *resetBtn;

- (instancetype)initWithFrame:(NSRect)frameRect;
- (dm40_mod_opts_t)currentOptions;
- (NSString *)summaryText;
- (void)setControlsEnabled:(BOOL)enabled;
- (void)syncBypassState;
- (void)onSlider:(id)sender;
- (void)onPresetCtrl:(id)sender;
- (void)onNoOp:(id)sender;
@end

@interface ModPanel (Tabs)
- (NSPopUpButton *)dm40Pop:(NSArray<NSString *> *)items frame:(NSRect)r act:(SEL)sel;
- (NSSlider *)dm40Slider:(double)val min:(double)lo max:(double)hi frame:(NSRect)r act:(SEL)sel;
- (NSTextField *)dm40Input:(NSString *)val ph:(NSString *)ph frame:(NSRect)r;
- (NSView *)buildAudioTab;
- (NSView *)buildEqTab;
- (NSView *)buildSystemTab;
- (void)refreshSliderLabels;
- (void)saveSettings;
- (void)loadSettings;
@end

@interface ModPanel (Tooltips)
- (void)applyTooltips;
@end

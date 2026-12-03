#import "ModPanel.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

NSTextField *DM40MakeLabel(NSString *t, NSRect r, CGFloat sz, BOOL bold, NSColor *c) {
    NSTextField *f = [NSTextField labelWithString:t];
    f.frame = r;
    f.font = bold ? [NSFont boldSystemFontOfSize:sz] : [NSFont systemFontOfSize:sz];
    if (c) f.textColor = c;
    return f;
}

NSButton *DM40MakeButton(NSString *title, NSRect r, id target, SEL action) {
    NSButton *b = [NSButton buttonWithTitle:title target:target action:action];
    b.frame = r;
    return b;
}

NSModalResponse DM40Prompt(NSString *title, NSString *body, NSArray<NSString *> *btns, BOOL isErr) {
    NSAlert *a = [[NSAlert alloc] init];
    a.alertStyle = isErr ? NSAlertStyleCritical : NSAlertStyleInformational;
    a.messageText = title; a.informativeText = body;
    for (NSString *b in btns) [a addButtonWithTitle:b];
    return [a runModal];
}

NSString *DM40ChooseUpPath(BOOL save, NSString *defaultName, NSString *startDir) {
    NSSavePanel *p = save ? [NSSavePanel savePanel] : [NSOpenPanel openPanel];
    UTType *t = [UTType typeWithFilenameExtension:@"up"];
    if (t) p.allowedContentTypes = @[t];
    if (save && defaultName) p.nameFieldStringValue = defaultName;
    else if (startDir) p.directoryURL = [NSURL fileURLWithPath:startDir];
    return ([p runModal] == NSModalResponseOK && p.URL) ? p.URL.path : nil;
}

static int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void toggle_view_controls(NSView *v, BOOL enabled) {
    for (NSView *s in v.subviews) {
        if ([s isKindOfClass:[NSTextField class]]) {
            NSTextField *tf = (NSTextField *)s;
            if (tf.isEditable) tf.enabled = enabled;
        } else if ([s isKindOfClass:[NSControl class]]) {
            ((NSControl *)s).enabled = enabled;
        }
        toggle_view_controls(s, enabled);
    }
}

@implementation ModPanel

- (void)addTabWithLabel:(NSString *)lbl view:(NSView *)view {
    NSTabViewItem *item = [[NSTabViewItem alloc] initWithIdentifier:lbl];
    item.label = lbl;
    item.view = view;
    [self.tabs addTabViewItem:item];
}

- (instancetype)initWithFrame:(NSRect)frame {
    if (!(self = [super initWithFrame:frame])) return nil;
    self.title = @"Firmware Modifications (Applied Before Flashing)";
    self.titleFont = [NSFont boldSystemFontOfSize:12];
    NSView *v = self.contentView;

    self.tabs = [[NSTabView alloc] initWithFrame:NSMakeRect(8, 36, 614, 224)];
    self.tabs.font = [NSFont systemFontOfSize:12];
    [self addTabWithLabel:@"Audio & Gain" view:[self buildAudioTab]];
    [self addTabWithLabel:@"EQ, SLEQ & Dynamics" view:[self buildEqTab]];
    [self addTabWithLabel:@"Lighting, Prompts & System" view:[self buildSystemTab]];
    [v addSubview:self.tabs];

    self.nvramChk = [NSButton checkboxWithTitle:@"Override NVRAM on boot" target:self action:@selector(onNoOp:)];
    self.nvramChk.frame = NSMakeRect(10, 10, 185, 20);
    self.rxSyncChk = [NSButton checkboxWithTitle:@"Apply DSP/Prompts to RX" target:self action:@selector(onNoOp:)];
    self.rxSyncChk.frame = NSMakeRect(205, 10, 210, 20);
    self.rxSyncChk.state = NSControlStateValueOn;
    self.resetBtn = DM40MakeButton(@"Reset All Options", NSMakeRect(472, 6, 150, 26), self, @selector(onReset:));
    [v addSubview:self.nvramChk]; [v addSubview:self.rxSyncChk]; [v addSubview:self.resetBtn];
    [self applyTooltips];
    [self loadSettings];
    return self;
}

- (void)onNoOp:(id)sender { (void)sender; }

- (void)onSlider:(id)sender {
    [self refreshSliderLabels];
    [self onPresetCtrl:sender];
}

- (void)controlTextDidChange:(NSNotification *)note {
    if (note.object == self.hpfField) [self onPresetCtrl:note.object];
}

- (void)syncBypassState {
    if (!self.resetBtn.enabled) return;
    BOOL on = (self.bypassDspChk.state == NSControlStateValueOff);
    NSArray<NSControl *> *ctrls = @[
        self.denoisePop, self.denoiseSlider, self.hpfField, self.lpfPop, self.eqPop,
        self.bassSlider, self.midSlider, self.trebSlider, self.sleqPop, self.preampSlider,
        self.drcPop, self.drcThreshPop, self.noGateChk
    ];
    for (NSControl *c in ctrls) c.enabled = on;
}

- (void)onPresetCtrl:(id)sender {
    (void)sender;
    BOOL has_preset = self.bypassDspChk.state == NSControlStateValueOn ||
                      self.lpfPop.indexOfSelectedItem > 0 || self.eqPop.indexOfSelectedItem > 0 ||
                      self.drcPop.indexOfSelectedItem > 0 || llround(self.denoiseSlider.doubleValue) != 40 ||
                      llround(self.bassSlider.doubleValue) != 0 || llround(self.midSlider.doubleValue) != 0 ||
                      llround(self.trebSlider.doubleValue) != 0 || llround(self.rgbBrSlider.doubleValue) != 40 ||
                      self.rgbModePop.indexOfSelectedItem != 1 || self.rgbColPop.indexOfSelectedItem > 0 ||
                      self.micMuteChk.state == NSControlStateValueOn || self.sidetoneOffChk.state == NSControlStateValueOn ||
                      self.noGateChk.state == NSControlStateValueOn || self.rgbOffChk.state == NSControlStateValueOn ||
                      self.lockVcChk.state == NSControlStateValueOn ||
                      (self.hpfField.stringValue.length > 0 && self.hpfField.intValue > 20);
    if (has_preset) self.nvramChk.state = NSControlStateValueOn;
    [self syncBypassState];
}

- (IBAction)onReset:(id)sender {
    (void)sender;
    NSArray<NSPopUpButton *> *pops = @[
        self.denoisePop, self.hpMaxPop, self.lpfPop, self.eqPop, self.sleqPop,
        self.drcPop, self.drcThreshPop, self.rgbModePop, self.rgbColPop, self.tonePop,
        self.sleepPop, self.lowBatPop, self.rfBufPop
    ];
    for (NSPopUpButton *p in pops) [p selectItemAtIndex:0];
    [self.rgbModePop selectItemAtIndex:1];

    self.denoiseSlider.doubleValue = 40; self.knobSlider.doubleValue = 100;
    self.digSlider.doubleValue = 0;      self.bassSlider.doubleValue = 0;
    self.midSlider.doubleValue = 0;      self.trebSlider.doubleValue = 0;
    self.preampSlider.doubleValue = 0;   self.rgbBrSlider.doubleValue = 40;

    self.micField.stringValue = @"87";   self.hpField.stringValue = @"87";
    self.hpfField.stringValue = @"20";   self.usbField.stringValue = @""; self.serialField.stringValue = @"";
    self.bypassDspChk.state = NSControlStateValueOff;
    self.micMuteChk.state = NSControlStateValueOff;   self.sidetoneOffChk.state = NSControlStateValueOff;
    self.noGateChk.state = NSControlStateValueOff;    self.rgbOffChk.state = NSControlStateValueOff;
    self.lockVcChk.state = NSControlStateValueOff;    self.nvramChk.state = NSControlStateValueOff;
    self.rxSyncChk.state = NSControlStateValueOn;
    [self syncBypassState];
    [self refreshSliderLabels];
}

- (dm40_mod_opts_t)currentOptions {
    static const int lpf_map[5] = {20000, 16000, 14000, 12000, 10000};
    static const int rgb_hw_map[8] = {0, 3, 4, 5, 7, 1, 2, 6};
    dm40_mod_opts_t o;
    dm40_mod_opts_default(&o);
    o.bypass_all_dsp = (self.bypassDspChk.state == NSControlStateValueOn);
    o.denoise = (dm40_denoise_mode_t)self.denoisePop.indexOfSelectedItem;
    o.denoise_strength = clamp_int((int)llround(self.denoiseSlider.doubleValue), 0, 100);
    o.knob_gain_pct = clamp_int((int)llround(self.knobSlider.doubleValue), 50, 130);
    o.digital_gain_db = clamp_int((int)llround(self.digSlider.doubleValue), -12, 12);
    o.hp_max = (dm40_hp_max_t)self.hpMaxPop.indexOfSelectedItem;
    o.boot_mic_gain = clamp_int(self.micField.stringValue.length ? self.micField.intValue : 87, 0, 100);
    o.boot_hp_vol = clamp_int(self.hpField.stringValue.length ? self.hpField.intValue : 87, 0, 100);
    o.boot_mic_mute = (self.micMuteChk.state == NSControlStateValueOn);
    o.boot_sidetone_off = (self.sidetoneOffChk.state == NSControlStateValueOn);
    o.ignore_nvram_preset = (self.nvramChk.state == NSControlStateValueOn);

    o.hpf_hz = clamp_int(self.hpfField.stringValue.length ? self.hpfField.intValue : 20, 20, 300);
    NSInteger li = self.lpfPop.indexOfSelectedItem;
    o.lpf_hz = (li >= 0 && li < 5) ? lpf_map[li] : 20000;
    o.eq = (dm40_eq_preset_t)self.eqPop.indexOfSelectedItem;
    o.bass_db = clamp_int((int)llround(self.bassSlider.doubleValue), -12, 12);
    o.mid_db = clamp_int((int)llround(self.midSlider.doubleValue), -12, 12);
    o.treble_db = clamp_int((int)llround(self.trebSlider.doubleValue), -12, 12);
    o.sleq_mode = (dm40_sleq_mode_t)self.sleqPop.indexOfSelectedItem;
    o.sleq_preamp_offset_db = clamp_int((int)llround(self.preampSlider.doubleValue), -6, 8);
    o.drc = (dm40_drc_mode_t)self.drcPop.indexOfSelectedItem;
    o.drc_thresh = (dm40_drc_thresh_t)self.drcThreshPop.indexOfSelectedItem;
    o.disable_gate = (self.noGateChk.state == NSControlStateValueOn);

    o.rgb_off = (self.rgbOffChk.state == NSControlStateValueOn);
    o.rgb_brightness = clamp_int((int)llround(self.rgbBrSlider.doubleValue), 0, 100);
    o.rgb_mode = (int)self.rgbModePop.indexOfSelectedItem;
    NSInteger ci = self.rgbColPop.indexOfSelectedItem;
    o.rgb_color = (ci >= 0 && ci < 8) ? rgb_hw_map[ci] : 0;
    o.tone_mode = (dm40_tone_mode_t)self.tonePop.indexOfSelectedItem;
    o.lock_voice_changer = (self.lockVcChk.state == NSControlStateValueOn);
    o.sleep_mode = (dm40_sleep_mode_t)self.sleepPop.indexOfSelectedItem;
    o.lowbat_mode = (dm40_lowbat_mode_t)self.lowBatPop.indexOfSelectedItem;
    o.rf_buf = (dm40_rf_buf_t)self.rfBufPop.indexOfSelectedItem;
    o.apply_dsp_to_rx = (self.rxSyncChk.state == NSControlStateValueOn);

    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSString *nm = [self.usbField.stringValue stringByTrimmingCharactersInSet:ws];
    NSString *sn = [self.serialField.stringValue stringByTrimmingCharactersInSet:ws];
    if (nm.length > 0) snprintf(o.usb_name, sizeof(o.usb_name), "%s", nm.UTF8String);
    if (sn.length > 0) snprintf(o.usb_serial, sizeof(o.usb_serial), "%s", sn.UTF8String);
    return o;
}

- (NSString *)summaryText {
    static NSString *const eqNames[4] = {@"Stock", @"EQ=Flat", @"EQ=Broadcast", @"EQ=Warm"};
    static NSString *const sleqNames[4] = {@"Stock", @"SLEQ=DeHarsh", @"SLEQ=SmoothTop", @"SLEQ=Flat"};
    static NSString *const colNames[8] = {@"White", @"Cyan", @"Blue", @"Red", @"Orange", @"Yellow", @"Purple", @"Green"};
    dm40_mod_opts_t o = [self currentOptions];
    NSMutableArray *p = [NSMutableArray array];
    if (o.bypass_all_dsp) {
        [p addObject:@"DSP=BypassAll(ZeroLatency)"];
    } else {
        if (o.denoise == DM40_DENOISE_ON_DEMAND) [p addObject:@"Denoise=OnDemand"];
        else if (o.denoise == DM40_DENOISE_ALWAYS_OFF) [p addObject:@"Denoise=Off"];
        if (o.denoise_strength != 40) [p addObject:[NSString stringWithFormat:@"NC=%d%%", o.denoise_strength]];
        if (o.hpf_hz != 20) [p addObject:[NSString stringWithFormat:@"HPF=%dHz", o.hpf_hz]];
        if (o.lpf_hz != 20000) [p addObject:[NSString stringWithFormat:@"LPF=%dk", o.lpf_hz / 1000]];
        if (o.eq > 0 && o.eq < 4) [p addObject:eqNames[o.eq]];
        if (o.bass_db || o.mid_db || o.treble_db) [p addObject:[NSString stringWithFormat:@"Tone=%+d/%+d/%+d", o.bass_db, o.mid_db, o.treble_db]];
        if (o.sleq_mode > 0 && o.sleq_mode < 4) [p addObject:sleqNames[o.sleq_mode]];
        if (o.sleq_preamp_offset_db != 0) [p addObject:[NSString stringWithFormat:@"Preamp=%+ddB", o.sleq_preamp_offset_db]];
        if (o.drc != DM40_DRC_STOCK) [p addObject:(o.drc == DM40_DRC_LIMITER ? @"DRC=Limiter" : @"DRC=Comp")];
        if (o.disable_gate) [p addObject:@"Gate=Off"];
        if (o.lock_voice_changer) [p addObject:@"VC=Locked"];
    }
    if (o.knob_gain_pct != 100) [p addObject:[NSString stringWithFormat:@"Knob=%d%%", o.knob_gain_pct]];
    if (o.digital_gain_db != 0) [p addObject:[NSString stringWithFormat:@"Trim=%+ddB", o.digital_gain_db]];
    if (o.hp_max != DM40_HP_MAX_STOCK) [p addObject:(o.hp_max == DM40_HP_MAX_BOOST ? @"HP=+1.5dB" : @"HP=-6dB")];
    if (o.boot_mic_mute) [p addObject:@"BootMute"];
    if (o.boot_sidetone_off) [p addObject:@"Sidetone=Off"];
    if (o.boot_mic_gain != 87 || o.boot_hp_vol != 87) [p addObject:[NSString stringWithFormat:@"Boot=%d/%d", o.boot_mic_gain, o.boot_hp_vol]];
    if (o.rgb_off) [p addObject:@"RGB=Off"];
    else if (o.rgb_mode == 0) [p addObject:[NSString stringWithFormat:@"RGB=Solid-%@(%d%%)", colNames[o.rgb_color & 7], o.rgb_brightness]];
    else if (o.rgb_brightness != 40 || o.rgb_mode != 1 || o.rgb_color != 0) [p addObject:[NSString stringWithFormat:@"RGB=%d%%(M%d)", o.rgb_brightness, o.rgb_mode]];
    if (o.tone_mode != DM40_TONE_STOCK) [p addObject:(o.tone_mode == DM40_TONE_ENABLE_ALL ? @"Prompts=Enabled" : @"Prompts=LowBatOnly")];
    if (o.sleep_mode == DM40_SLEEP_DISABLED) [p addObject:@"Sleep=Never"];
    else if (o.sleep_mode != DM40_SLEEP_STOCK) [p addObject:(o.sleep_mode == DM40_SLEEP_60MIN ? @"Sleep=60m" : @"Sleep=5m")];
    if (o.lowbat_mode != DM40_LOWBAT_STOCK) [p addObject:(o.lowbat_mode == DM40_LOWBAT_LATE ? @"LowBat=Late" : @"LowBat=Early")];
    if (o.rf_buf != DM40_RF_BUF_STOCK) [p addObject:(o.rf_buf == DM40_RF_BUF_TIGHT ? @"RFBuf=Tight" : @"RFBuf=Min")];
    if (o.ignore_nvram_preset) [p addObject:@"NVRAM=Override"];
    if (o.usb_name[0]) [p addObject:[NSString stringWithFormat:@"USB=\"%s\"", o.usb_name]];
    if (o.usb_serial[0]) [p addObject:[NSString stringWithFormat:@"SN=\"%s\"", o.usb_serial]];
    return p.count ? [p componentsJoinedByString:@", "] : @"Stock V1.0.6 (no modifications)";
}

- (void)setControlsEnabled:(BOOL)enabled {
    toggle_view_controls(self.contentView, enabled);
    for (NSTabViewItem *it in self.tabs.tabViewItems) {
        if (it.view) toggle_view_controls(it.view, enabled);
    }
    if (enabled) [self syncBypassState];
}

@end

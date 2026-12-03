#import "ModPanel.h"

@implementation ModPanel (Tabs)

- (NSPopUpButton *)dm40Pop:(NSArray<NSString *> *)items frame:(NSRect)r act:(SEL)sel {
    NSPopUpButton *p = [[NSPopUpButton alloc] initWithFrame:r pullsDown:NO];
    [p addItemsWithTitles:items];
    p.target = self; p.action = sel;
    return p;
}

- (NSSlider *)dm40Slider:(double)val min:(double)lo max:(double)hi frame:(NSRect)r act:(SEL)sel {
    NSSlider *s = [NSSlider sliderWithValue:val minValue:lo maxValue:hi target:self action:sel];
    s.frame = r;
    return s;
}

- (NSTextField *)dm40Input:(NSString *)val ph:(NSString *)ph frame:(NSRect)r {
    NSTextField *f = [[NSTextField alloc] initWithFrame:r];
    f.stringValue = val; f.placeholderString = ph; f.font = [NSFont systemFontOfSize:12];
    return f;
}

- (NSButton *)dm40Chk:(NSString *)title frame:(NSRect)r sel:(SEL)sel {
    NSButton *b = [NSButton checkboxWithTitle:title target:self action:sel];
    b.frame = r;
    return b;
}

- (NSView *)buildAudioTab {
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 600, 186)];

    [v addSubview:DM40MakeLabel(@"Denoise (TX):", NSMakeRect(8, 150, 88, 18), 12, NO, nil)];
    self.denoisePop = [self dm40Pop:@[@"Stock (Always On)", @"Off When NC Off (Keep Button)", @"Always Disabled (Raw Mic)"]
                              frame:NSMakeRect(98, 146, 212, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:DM40MakeLabel(@"NC Strength:", NSMakeRect(322, 150, 86, 18), 12, NO, nil)];
    self.denoiseSlider = [self dm40Slider:40 min:0 max:100 frame:NSMakeRect(410, 149, 128, 20) act:@selector(onSlider:)];
    self.denoiseLbl = DM40MakeLabel(@"40%", NSMakeRect(544, 150, 44, 18), 12, NO, nil);
    [v addSubview:self.denoisePop]; [v addSubview:self.denoiseSlider]; [v addSubview:self.denoiseLbl];

    [v addSubview:DM40MakeLabel(@"Knob Gain Scale:", NSMakeRect(8, 116, 108, 18), 12, NO, nil)];
    self.knobSlider = [self dm40Slider:100 min:50 max:130 frame:NSMakeRect(118, 115, 124, 20) act:@selector(onSlider:)];
    self.knobLbl = DM40MakeLabel(@"100%", NSMakeRect(248, 116, 46, 18), 12, NO, nil);
    [v addSubview:DM40MakeLabel(@"Digital Boost/Cut:", NSMakeRect(304, 116, 112, 18), 12, NO, nil)];
    self.digSlider = [self dm40Slider:0 min:-12 max:12 frame:NSMakeRect(418, 115, 120, 20) act:@selector(onSlider:)];
    self.digLbl = DM40MakeLabel(@"0 dB", NSMakeRect(544, 116, 46, 18), 12, NO, nil);
    [v addSubview:self.knobSlider]; [v addSubview:self.knobLbl];
    [v addSubview:self.digSlider]; [v addSubview:self.digLbl];

    [v addSubview:DM40MakeLabel(@"Headphone Max:", NSMakeRect(8, 80, 108, 18), 12, NO, nil)];
    self.hpMaxPop = [self dm40Pop:@[@"Stock (-1.5 dB)", @"Max Boost (0 dBFS / +1.5 dB)", @"Safe Cap (-6 dB)"]
                            frame:NSMakeRect(118, 76, 218, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:DM40MakeLabel(@"Boot Gain / HP:", NSMakeRect(352, 80, 96, 18), 12, NO, nil)];
    self.micField = [self dm40Input:@"87" ph:@"87" frame:NSMakeRect(452, 78, 44, 22)];
    [v addSubview:DM40MakeLabel(@"/", NSMakeRect(500, 80, 10, 18), 12, NO, nil)];
    self.hpField = [self dm40Input:@"87" ph:@"87" frame:NSMakeRect(514, 78, 44, 22)];
    [v addSubview:self.hpMaxPop]; [v addSubview:self.micField]; [v addSubview:self.hpField];

    self.micMuteChk = [self dm40Chk:@"Mute Mic on Boot" frame:NSMakeRect(10, 42, 180, 20) sel:@selector(onPresetCtrl:)];
    self.sidetoneOffChk = [self dm40Chk:@"Disable Direct Sidetone (Monitoring) on Boot" frame:NSMakeRect(210, 42, 340, 20) sel:@selector(onPresetCtrl:)];
    [v addSubview:self.micMuteChk]; [v addSubview:self.sidetoneOffChk];

    self.bypassDspChk = [self dm40Chk:@"Bypass All Built-In Effects (Zero-Latency Raw Mode — Disables Denoise, EQ, Limiter & Comp)"
                                frame:NSMakeRect(10, 12, 578, 20) sel:@selector(onPresetCtrl:)];
    [v addSubview:self.bypassDspChk];
    return v;
}

- (NSView *)buildEqTab {
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 600, 186)];

    [v addSubview:DM40MakeLabel(@"HPF (Hz):", NSMakeRect(8, 150, 62, 18), 12, NO, nil)];
    self.hpfField = [self dm40Input:@"20" ph:@"20..300" frame:NSMakeRect(72, 148, 50, 22)];
    self.hpfField.delegate = self;
    [v addSubview:DM40MakeLabel(@"LPF:", NSMakeRect(134, 150, 32, 18), 12, NO, nil)];
    self.lpfPop = [self dm40Pop:@[@"Stock (20 kHz)", @"16 kHz", @"14 kHz", @"12 kHz", @"10 kHz"]
                          frame:NSMakeRect(168, 146, 134, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:DM40MakeLabel(@"EQ:", NSMakeRect(314, 150, 26, 18), 12, NO, nil)];
    self.eqPop = [self dm40Pop:@[@"Stock Curve", @"Flat Studio", @"Broadcast Voice", @"Warm Podcast"]
                         frame:NSMakeRect(344, 146, 240, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:self.hpfField]; [v addSubview:self.lpfPop]; [v addSubview:self.eqPop];

    [v addSubview:DM40MakeLabel(@"Tone:", NSMakeRect(8, 118, 40, 18), 12, NO, nil)];
    [v addSubview:DM40MakeLabel(@"Bass", NSMakeRect(50, 118, 34, 18), 12, NO, nil)];
    self.bassSlider = [self dm40Slider:0 min:-12 max:12 frame:NSMakeRect(86, 117, 94, 20) act:@selector(onSlider:)];
    self.bassLbl = DM40MakeLabel(@"0 dB", NSMakeRect(184, 118, 46, 18), 12, NO, nil);
    [v addSubview:DM40MakeLabel(@"Mid", NSMakeRect(234, 118, 28, 18), 12, NO, nil)];
    self.midSlider = [self dm40Slider:0 min:-12 max:12 frame:NSMakeRect(264, 117, 94, 20) act:@selector(onSlider:)];
    self.midLbl = DM40MakeLabel(@"0 dB", NSMakeRect(362, 118, 46, 18), 12, NO, nil);
    [v addSubview:DM40MakeLabel(@"Air", NSMakeRect(412, 118, 22, 18), 12, NO, nil)];
    self.trebSlider = [self dm40Slider:0 min:-12 max:12 frame:NSMakeRect(436, 117, 94, 20) act:@selector(onSlider:)];
    self.trebLbl = DM40MakeLabel(@"0 dB", NSMakeRect(534, 118, 48, 18), 12, NO, nil);
    [v addSubview:self.bassSlider]; [v addSubview:self.bassLbl];
    [v addSubview:self.midSlider]; [v addSubview:self.midLbl];
    [v addSubview:self.trebSlider]; [v addSubview:self.trebLbl];

    [v addSubview:DM40MakeLabel(@"Hardware SLEQ:", NSMakeRect(8, 86, 102, 18), 12, NO, nil)];
    self.sleqPop = [self dm40Pop:@[@"Stock 14-Band Cal", @"Tame Sibilance (-4 dB 7-19k)",
                                   @"Smooth Top (0 dB 7-19k)", @"Bypass All 14 Bands (0 dB)"]
                           frame:NSMakeRect(112, 82, 232, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:DM40MakeLabel(@"Preamp:", NSMakeRect(356, 86, 54, 18), 12, NO, nil)];
    self.preampSlider = [self dm40Slider:0 min:-6 max:8 frame:NSMakeRect(412, 85, 118, 20) act:@selector(onSlider:)];
    self.preampLbl = DM40MakeLabel(@"0 dB", NSMakeRect(534, 86, 52, 18), 12, NO, nil);
    [v addSubview:self.sleqPop]; [v addSubview:self.preampSlider]; [v addSubview:self.preampLbl];

    [v addSubview:DM40MakeLabel(@"Dynamics (DRC):", NSMakeRect(8, 52, 102, 18), 12, NO, nil)];
    self.drcPop = [self dm40Pop:@[@"Stock (Off)", @"Peak Limiter", @"Broadcast Compressor"]
                          frame:NSMakeRect(112, 48, 186, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:DM40MakeLabel(@"DRC Ceiling:", NSMakeRect(310, 52, 84, 18), 12, NO, nil)];
    self.drcThreshPop = [self dm40Pop:@[@"Stock", @"Gentle (+ headroom)", @"Tight (- threshold)"]
                                frame:NSMakeRect(396, 48, 188, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:self.drcPop]; [v addSubview:self.drcThreshPop];

    self.noGateChk = [self dm40Chk:@"Disable Hidden Noise Gate / Downward Expander" frame:NSMakeRect(10, 18, 380, 20) sel:@selector(onPresetCtrl:)];
    [v addSubview:self.noGateChk];
    return v;
}

- (NSView *)buildSystemTab {
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 600, 186)];

    self.rgbOffChk = [self dm40Chk:@"Boot RGB Off" frame:NSMakeRect(10, 150, 108, 20) sel:@selector(onPresetCtrl:)];
    [v addSubview:DM40MakeLabel(@"Bright:", NSMakeRect(122, 150, 46, 18), 12, NO, nil)];
    self.rgbBrSlider = [self dm40Slider:40 min:0 max:100 frame:NSMakeRect(170, 149, 86, 20) act:@selector(onSlider:)];
    self.rgbBrLbl = DM40MakeLabel(@"40%", NSMakeRect(260, 150, 38, 18), 12, NO, nil);
    self.rgbModePop = [self dm40Pop:@[@"Solid Color", @"Rainbow (Stock)", @"Breathing"]
                              frame:NSMakeRect(302, 146, 134, 24) act:@selector(onPresetCtrl:)];
    [self.rgbModePop selectItemAtIndex:1];
    self.rgbColPop = [self dm40Pop:@[@"White (Stock)", @"Red", @"Orange", @"Yellow", @"Green", @"Cyan", @"Blue", @"Purple"]
                             frame:NSMakeRect(442, 146, 142, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:self.rgbOffChk]; [v addSubview:self.rgbBrSlider]; [v addSubview:self.rgbBrLbl];
    [v addSubview:self.rgbModePop]; [v addSubview:self.rgbColPop];

    [v addSubview:DM40MakeLabel(@"Voice Prompts:", NSMakeRect(8, 114, 96, 18), 12, NO, nil)];
    self.tonePop = [self dm40Pop:@[@"Stock (Muted in V1.0.6)", @"Enable All Prompts (TX)", @"Low-Battery Alert Only (TX)"]
                           frame:NSMakeRect(106, 110, 250, 24) act:@selector(onPresetCtrl:)];
    self.lockVcChk = [self dm40Chk:@"Lock Voice Changer Off" frame:NSMakeRect(374, 112, 206, 20) sel:@selector(onPresetCtrl:)];
    [v addSubview:self.tonePop]; [v addSubview:self.lockVcChk];

    [v addSubview:DM40MakeLabel(@"Auto-Sleep (TX):", NSMakeRect(8, 78, 106, 18), 12, NO, nil)];
    self.sleepPop = [self dm40Pop:@[@"Stock (20 min)", @"Never Auto-Sleep", @"60 min", @"5 min"]
                            frame:NSMakeRect(116, 74, 166, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:DM40MakeLabel(@"Low-Bat Alert:", NSMakeRect(294, 78, 92, 18), 12, NO, nil)];
    self.lowBatPop = [self dm40Pop:@[@"Stock (3.46V)", @"Late (3.40V)", @"Early (3.58V)"]
                             frame:NSMakeRect(388, 74, 196, 24) act:@selector(onPresetCtrl:)];
    [v addSubview:self.sleepPop]; [v addSubview:self.lowBatPop];

    [v addSubview:DM40MakeLabel(@"USB Name:", NSMakeRect(8, 40, 74, 18), 12, NO, nil)];
    self.usbField = [self dm40Input:@"" ph:@"DM40 Studio (optional)" frame:NSMakeRect(84, 38, 192, 22)];
    [v addSubview:DM40MakeLabel(@"USB Serial:", NSMakeRect(288, 40, 76, 18), 12, NO, nil)];
    self.serialField = [self dm40Input:@"" ph:@"Max 20 chars (optional)" frame:NSMakeRect(366, 38, 218, 22)];
    [v addSubview:self.usbField]; [v addSubview:self.serialField];
    [v addSubview:DM40MakeLabel(@"Wireless Buffer:", NSMakeRect(8, 10, 106, 18), 12, NO, nil)];
    self.rfBufPop = [self dm40Pop:@[@"Stock (Safe — 2 RF + 3 PCM)", @"Low Latency (Tight — 1 RF + 2 PCM)", @"Minimum (Experimental — 1 RF + 1 PCM)"] frame:NSMakeRect(116, 6, 266, 24) act:@selector(onNoOp:)];
    [v addSubview:DM40MakeLabel(@"(TX & RX; may click if RF weak)", NSMakeRect(388, 10, 198, 18), 11, NO, [NSColor secondaryLabelColor])];
    [v addSubview:self.rfBufPop];
    return v;
}

static NSString *fmt_db(NSInteger v) {
    return v > 0 ? [NSString stringWithFormat:@"+%ld dB", (long)v] : [NSString stringWithFormat:@"%ld dB", (long)v];
}

- (void)refreshSliderLabels {
    NSInteger ds = (NSInteger)llround(self.denoiseSlider.doubleValue);
    NSInteger kp = (NSInteger)llround(self.knobSlider.doubleValue);
    NSInteger db = (NSInteger)llround(self.digSlider.doubleValue);
    NSInteger bs = (NSInteger)llround(self.bassSlider.doubleValue);
    NSInteger md = (NSInteger)llround(self.midSlider.doubleValue);
    NSInteger tr = (NSInteger)llround(self.trebSlider.doubleValue);
    NSInteger pr = (NSInteger)llround(self.preampSlider.doubleValue);
    NSInteger br = (NSInteger)llround(self.rgbBrSlider.doubleValue);

    self.denoiseSlider.doubleValue = (double)ds; self.knobSlider.doubleValue = (double)kp;
    self.digSlider.doubleValue = (double)db;     self.bassSlider.doubleValue = (double)bs;
    self.midSlider.doubleValue = (double)md;     self.trebSlider.doubleValue = (double)tr;
    self.preampSlider.doubleValue = (double)pr;  self.rgbBrSlider.doubleValue = (double)br;

    self.denoiseLbl.stringValue = [NSString stringWithFormat:@"%ld%%", (long)ds];
    self.knobLbl.stringValue = [NSString stringWithFormat:@"%ld%%", (long)kp];
    self.digLbl.stringValue = fmt_db(db);
    self.bassLbl.stringValue = fmt_db(bs);
    self.midLbl.stringValue = fmt_db(md);
    self.trebLbl.stringValue = fmt_db(tr);
    self.preampLbl.stringValue = fmt_db(pr);
    self.rgbBrLbl.stringValue = [NSString stringWithFormat:@"%ld%%", (long)br];
}

- (NSDictionary<NSString *, id> *)dm40SettingsMap {
    return @{
        @"denoise": self.denoisePop, @"hpMax": self.hpMaxPop, @"lpf": self.lpfPop,
        @"eq": self.eqPop, @"sleq": self.sleqPop, @"drc": self.drcPop,
        @"drcThresh": self.drcThreshPop, @"rgbMode": self.rgbModePop, @"rgbCol": self.rgbColPop,
        @"tone": self.tonePop, @"sleep": self.sleepPop, @"lowBat": self.lowBatPop, @"rfBuf": self.rfBufPop,
        @"denoiseStr": self.denoiseSlider, @"knob": self.knobSlider, @"dig": self.digSlider,
        @"bass": self.bassSlider, @"mid": self.midSlider, @"treb": self.trebSlider,
        @"preamp": self.preampSlider, @"rgbBr": self.rgbBrSlider,
        @"micGain": self.micField, @"hpVol": self.hpField, @"hpf": self.hpfField,
        @"usbName": self.usbField, @"usbSerial": self.serialField,
        @"bypassDsp": self.bypassDspChk, @"micMute": self.micMuteChk,
        @"sidetoneOff": self.sidetoneOffChk, @"noGate": self.noGateChk,
        @"rgbOff": self.rgbOffChk, @"lockVc": self.lockVcChk,
        @"nvram": self.nvramChk, @"rxSync": self.rxSyncChk
    };
}

- (void)saveSettings {
    NSMutableDictionary *d = [NSMutableDictionary dictionary];
    NSDictionary<NSString *, id> *map = [self dm40SettingsMap];
    for (NSString *k in map) {
        id c = map[k];
        if ([c isKindOfClass:[NSPopUpButton class]]) d[k] = @(((NSPopUpButton *)c).indexOfSelectedItem);
        else if ([c isKindOfClass:[NSSlider class]]) d[k] = @(((NSSlider *)c).doubleValue);
        else if ([c isKindOfClass:[NSTextField class]]) d[k] = ((NSTextField *)c).stringValue ?: @"";
        else if ([c isKindOfClass:[NSButton class]]) d[k] = @(((NSButton *)c).state == NSControlStateValueOn);
    }
    d[@"selectedTab"] = @([self.tabs indexOfTabViewItem:self.tabs.selectedTabViewItem]);
    [[NSUserDefaults standardUserDefaults] setObject:d forKey:@"DM40ModPanelSettings"];
    [[NSUserDefaults standardUserDefaults] synchronize];
}

- (void)loadSettings {
    NSDictionary *d = [[NSUserDefaults standardUserDefaults] dictionaryForKey:@"DM40ModPanelSettings"];
    if (![d isKindOfClass:[NSDictionary class]]) return;
    NSDictionary<NSString *, id> *map = [self dm40SettingsMap];
    for (NSString *k in map) {
        id c = map[k], v = d[k];
        if ([c isKindOfClass:[NSPopUpButton class]] && [v isKindOfClass:[NSNumber class]]) {
            NSPopUpButton *p = c; NSInteger i = [v integerValue];
            if (i >= 0 && i < p.numberOfItems) [p selectItemAtIndex:i];
        } else if ([c isKindOfClass:[NSSlider class]] && [v isKindOfClass:[NSNumber class]]) {
            NSSlider *s = c; double val = [v doubleValue];
            s.doubleValue = val < s.minValue ? s.minValue : (val > s.maxValue ? s.maxValue : val);
        } else if ([c isKindOfClass:[NSTextField class]] && [v isKindOfClass:[NSString class]]) {
            ((NSTextField *)c).stringValue = v;
        } else if ([c isKindOfClass:[NSButton class]] && [v isKindOfClass:[NSNumber class]]) {
            ((NSButton *)c).state = [v boolValue] ? NSControlStateValueOn : NSControlStateValueOff;
        }
    }
    id tab = d[@"selectedTab"];
    if ([tab isKindOfClass:[NSNumber class]]) {
        NSInteger t = [tab integerValue];
        if (t >= 0 && t < self.tabs.numberOfTabViewItems) [self.tabs selectTabViewItemAtIndex:t];
    }
    [self refreshSliderLabels];
    [self syncBypassState];
}

@end

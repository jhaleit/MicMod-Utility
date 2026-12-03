#import "ModPanel.h"

static void set_tip(NSArray<NSView *> *views, NSString *tip) {
    for (NSView *v in views) v.toolTip = tip;
}

static void set_label_tips(NSView *root, NSDictionary<NSString *, NSString *> *tips) {
    for (NSView *sub in root.subviews) {
        if ([sub isKindOfClass:[NSTextField class]]) {
            NSTextField *tf = (NSTextField *)sub;
            if (!tf.isEditable) {
                NSString *t = tips[tf.stringValue];
                if (t) tf.toolTip = t;
            }
        }
    }
}

void DM40ApplyButtonTooltips(NSArray<NSButton *> *buttons) {
    NSDictionary<NSString *, NSString *> *tips = @{
        @"Refresh": @"Re-scans USB-C ports for connected DM40 Pro TX microphone,\nRX wireless adapter, or bootloader devices.",
        @"Backup Current": @"Saves a backup copy of the currently connected device's\nfirmware into the backups folder.",
        @"Modify & Flash Firmware": @"Patches stock V1.0.6 firmware with your selected options,\nverifies CRCs, and flashes the target device (preserving\nbootloader and wireless pairing).",
        @"Restore Stock...": @"Flashes unmodified factory V1.0.6 firmware back to the\nchosen TX or RX unit.",
        @"Export Modified .up...": @"Saves a patched .up firmware image to disk without\nflashing any hardware.",
        @"Flash Custom .up...": @"Picks an existing .up firmware file (such as a backup or\nexported custom build) and flashes it directly to the connected device.",
        @"Open Backups Folder": @"Opens the local firmware backups directory in Finder."
    };
    for (NSButton *b in buttons) {
        NSString *t = tips[b.title];
        if (t) b.toolTip = t;
    }
}

@implementation ModPanel (Tooltips)

- (void)applyAudioTabTooltips:(NSView *)tabView {
    NSString *denoise =
        @"Controls the microphone's built-in TX noise cancellation.\n"
        @"• Stock (Always On): Denoise stays active even when the mic NC button is off.\n"
        @"• Off When NC Off: Completely disables denoise when NC is off while keeping the physical NC button working.\n"
        @"• Always Disabled (Raw Mic): Permanently disables TX noise reduction for an unprocessed signal.\n"
        @"Applies to TX. Overridden when DSP Bypass is checked.";
    NSString *ncStr =
        @"Boot default noise-cancellation intensity (0–100%, stock 40%).\n"
        @"Higher values remove more background noise but can add voice artifacts.\n"
        @"Ignored when Denoise is Always Disabled or DSP Bypass is checked. Auto-enables NVRAM override when changed.";
    NSString *knob =
        @"Scales the physical gain knob's hardware analog preamp (PGA) lookup curve (50–130%, stock 100%, clamped to hardware max register 63).\n"
        @"Above 100% gives more analog gain for quiet voices; below 100% reduces sensitivity to avoid clipping loud sources.\n"
        @"Applies to TX (stays active in DSP Bypass mode).";
    NSString *dig =
        @"Fixed digital gain trim (-12 to +12 dB, stock 0 dB) applied in the TX audio path after the ADC.\n"
        @"Fine-tunes USB/wireless output level without changing the analog knob curve; high boost can clip loud peaks.\n"
        @"Applies to TX (stays active in DSP Bypass mode).";
    NSString *hpMax =
        @"Sets the 3.5mm headphone DAC output ceiling at 100% volume (TX).\n"
        @"• Stock (-1.5 dB): Factory headroom cap.\n"
        @"• Max Boost (0 dBFS / +1.5 dB): Removes the cap for louder output on higher-impedance headphones.\n"
        @"• Safe Cap (-6 dB): Limits max volume to protect sensitive IEMs or ears.";
    NSString *bootPair =
        @"Default Mic Gain (left) and Headphone Monitoring Volume (right) loaded on power-on (0–100, stock 87 / 87).\n"
        @"Enable \"Override NVRAM on boot\" if saved device settings otherwise take priority.";

    set_tip(@[self.denoisePop], denoise);
    set_tip(@[self.denoiseSlider, self.denoiseLbl], ncStr);
    set_tip(@[self.knobSlider, self.knobLbl], knob);
    set_tip(@[self.digSlider, self.digLbl], dig);
    set_tip(@[self.hpMaxPop], hpMax);
    self.micField.toolTip = @"Default microphone gain level (0–100, stock 87) loaded on power-on.\nEnable \"Override NVRAM on boot\" if the device already has saved NVRAM settings.";
    self.hpField.toolTip = @"Default 3.5mm headphone monitoring volume (0–100, stock 87) loaded on power-on.\nEnable \"Override NVRAM on boot\" if the device already has saved NVRAM settings.";
    self.micMuteChk.toolTip = @"Starts the microphone muted whenever it powers on so you are not live until you unmute.\nStock: Off. Auto-enables NVRAM override.";
    self.sidetoneOffChk.toolTip = @"Turns off direct live mic monitoring (hearing your own voice in the 3.5mm headphone jack) on startup.\nStock: Off (sidetone enabled). Auto-enables NVRAM override.";
    self.bypassDspChk.toolTip =
        @"Zero-latency raw mode: hard-bypasses TX denoise, opens HPF/LPF to 20 Hz–20 kHz, flattens Tone, 6-band EQ, and 14-band hardware SLEQ with EQ bypass, disables DRC/limiter/compressor (TX & RX), disables the noise gate, and locks out the voice changer.\n"
        @"Knob Gain Scale, Digital Boost/Cut, Headphone Max, Boot levels, RGB, and System options still work. Auto-enables NVRAM override.";

    set_label_tips(tabView, @{
        @"Denoise (TX):": denoise, @"NC Strength:": ncStr,
        @"Knob Gain Scale:": knob, @"Digital Boost/Cut:": dig,
        @"Headphone Max:": hpMax, @"Boot Gain / HP:": bootPair, @"/": bootPair
    });
}

- (void)applyEqTabTooltips:(NSView *)tabView {
    NSString *hpf =
        @"High-Pass Filter (low-cut) cutoff frequency (20–300 Hz, stock 20 Hz = off).\n"
        @"Removes low-frequency rumble below this frequency (desk bumps, AC hum, plosives). Typical voice range: 75–100 Hz.\n"
        @"Disabled in DSP Bypass mode. Auto-enables NVRAM override above 20 Hz.";
    NSString *lpf =
        @"Low-Pass Filter (high-cut) cutoff frequency (stock 20 kHz = full range).\n"
        @"Rolls off frequencies above the selected limit (16/14/12/10 kHz) to reduce hiss, room brightness, or harshness.\n"
        @"Disabled in DSP Bypass mode. Auto-enables NVRAM override.";
    NSString *eq =
        @"Replaces the firmware's 6-band parametric voice EQ preset.\n"
        @"• Stock Curve: Factory 6-band tuning.\n"
        @"• Flat Studio: All 6 bands at 0 dB for neutral capture.\n"
        @"• Broadcast Voice: +2 dB @ 120 Hz, -2 dB @ 400 Hz, +2.5 dB @ 4.5 kHz, -2.5 dB @ 8.5 kHz, +1 dB @ 12 kHz.\n"
        @"• Warm Podcast: +3 dB @ 110 Hz, -1.5 dB @ 350 Hz, +1.5 dB @ 3.8 kHz, -3 dB @ 7.5 kHz, -1.5 dB @ 12 kHz.\n"
        @"Disabled in DSP Bypass mode. Auto-enables NVRAM override.";
    NSString *tone =
        @"3-band Bass, Mid, and Air tone controls (-12 to +12 dB, stock 0 dB) applied on top of the 6-band EQ.\n"
        @"Disabled in DSP Bypass mode. Auto-enables NVRAM override.";
    NSString *bass = @"Low-frequency warmth/body adjustment (-12 to +12 dB, stock 0 dB). Cut to reduce boominess; boost for fuller voice. Disabled in DSP Bypass mode.";
    NSString *mid = @"Midrange vocal clarity/presence adjustment (-12 to +12 dB, stock 0 dB). Cut to reduce boxiness/nasality; boost for vocal forwardness. Disabled in DSP Bypass mode.";
    NSString *air = @"High-frequency brightness/sparkle adjustment (-12 to +12 dB, stock 0 dB). Cut to soften sibilance; boost for crispness. Disabled in DSP Bypass mode.";
    NSString *sleq =
        @"Patches the hidden 14-band hardware capsule calibration EQ in the SLEQ partition (factory boosts 7–19 kHz).\n"
        @"• Stock 14-Band Cal: Keeps factory capsule EQ.\n"
        @"• Tame Sibilance: Lowers positive boosts on 7–19 kHz bands by 4 dB (floor 0 dB) to soften harsh \"S\" sounds.\n"
        @"• Smooth Top: Flattens 7–19 kHz bands to 0 dB while keeping lower bands stock.\n"
        @"• Bypass All 14 Bands: Sets all 14 calibration bands to 0 dB for an uncolored capsule response.\n"
        @"Disabled in DSP Bypass mode.";
    NSString *preamp =
        @"Offsets the internal preamp gain inside the hardware SLEQ profile (-6 to +8 dB, stock 0 dB; clamped internally to -18..+4 dB).\n"
        @"Use negative values for extra headroom before EQ/DRC, or positive values to recover level after flattening SLEQ.\n"
        @"Disabled in DSP Bypass mode.";
    NSString *drc =
        @"Built-in Dynamic Range Control.\n"
        @"• Stock (Off): No limiting or compression.\n"
        @"• Peak Limiter: Catches sudden loud peaks/shouts to prevent digital clipping while leaving normal speech untouched.\n"
        @"• Broadcast Compressor: Evens out quiet and loud vocal levels for steadier loudness.\n"
        @"Disabled in DSP Bypass mode. Auto-enables NVRAM override.";
    NSString *thresh =
        @"Sets the TX DRC activation threshold (only takes effect when Dynamics is enabled).\n"
        @"• Stock: Factory threshold.\n"
        @"• Gentle (+ headroom): Raises threshold (0.70) for lighter processing and more dynamic headroom.\n"
        @"• Tight (- threshold): Lowers threshold (0.50) so limiting/compression engages earlier for tighter level control.\n"
        @"Applies to TX. Disabled in DSP Bypass mode.";

    set_tip(@[self.hpfField], hpf);
    set_tip(@[self.lpfPop], lpf);
    set_tip(@[self.eqPop], eq);
    set_tip(@[self.bassSlider, self.bassLbl], bass);
    set_tip(@[self.midSlider, self.midLbl], mid);
    set_tip(@[self.trebSlider, self.trebLbl], air);
    set_tip(@[self.sleqPop], sleq);
    set_tip(@[self.preampSlider, self.preampLbl], preamp);
    set_tip(@[self.drcPop], drc);
    set_tip(@[self.drcThreshPop], thresh);
    self.noGateChk.toolTip =
        @"Disables both the preset noise gate and TX firmware's hardcoded downward-expander threshold (sets it to 0.0).\n"
        @"Stops the mic from cutting off soft speech, quiet words, trailing syllables, or instruments.\n"
        @"Stock: Off (gate active). Disabled in DSP Bypass mode. Auto-enables NVRAM override.";

    set_label_tips(tabView, @{
        @"HPF (Hz):": hpf, @"LPF:": lpf, @"EQ:": eq, @"Tone:": tone,
        @"Bass": bass, @"Mid": mid, @"Air": air,
        @"Hardware SLEQ:": sleq, @"Preamp:": preamp,
        @"Dynamics (DRC):": drc, @"DRC Ceiling:": thresh
    });
}

- (void)applySystemTabTooltips:(NSView *)tabView {
    NSString *bright =
        @"Boot default RGB LED brightness (0–100%, stock 40%).\n"
        @"Lower brightness also slightly reduces battery usage when wireless. Auto-enables NVRAM override when changed.";
    NSString *tone =
        @"Controls spoken/tone prompts played into the TX 3.5mm headphone monitor (muted by default in V1.0.6).\n"
        @"• Stock: All voice prompts stay muted.\n"
        @"• Enable All Prompts (TX): Restores power/status/mode/low-battery prompts with sidetone ducking.\n"
        @"• Low-Battery Alert Only (TX): Plays only the low-battery warning tone while keeping other prompts silent.\n"
        @"Applies to TX only.";
    NSString *sleep =
        @"Sets how long the TX microphone waits while idle before powering off automatically.\n"
        @"• Stock (20 min) / Never Auto-Sleep / 60 min / 5 min.\n"
        @"Applies to TX.";
    NSString *lowBat =
        @"Adjusts the TX battery voltage thresholds that trigger low-battery warnings and shutdown stages.\n"
        @"• Stock (3.46V): Factory warning threshold.\n"
        @"• Late (3.40V): Slightly more runtime before warning.\n"
        @"• Early (3.58V): Earlier warning with more remaining battery time.\n"
        @"Applies to TX.";
    NSString *usbName =
        @"Custom USB product name shown in macOS Sound Settings, Audio MIDI Setup, and recording apps.\n"
        @"Leave blank to keep the stock Maono name. Max 18 ASCII chars on TX, 22 chars on RX.";
    NSString *usbSerial =
        @"Custom USB serial number string reported to macOS (optional, max 20 ASCII chars; blank keeps stock).\n"
        @"Useful when connecting multiple DM40 Pro units so macOS and DAWs distinguish each unit's audio settings.";
    NSString *rfBuf =
        @"Adjusts the wireless RF frame and PCM jitter buffers to reduce end-to-end wireless latency.\n"
        @"• Stock (Safe — 2 RF + 3 PCM): Most resilient to interference.\n"
        @"• Low Latency (Tight — 1 RF + 2 PCM): Lower latency with moderate margin.\n"
        @"• Minimum (Experimental — 1 RF + 1 PCM): Lowest latency; may click/drop out in weak or crowded RF environments.\n"
        @"Applies to both TX and RX (flash the same setting to both units for best results).";

    self.rgbOffChk.toolTip =
        @"Powers on the microphone with its RGB LED ring switched off by default (can still be toggled on manually).\n"
        @"Stock: Off (RGB on). Auto-enables NVRAM override.";
    set_tip(@[self.rgbBrSlider, self.rgbBrLbl], bright);
    self.rgbModePop.toolTip =
        @"Boot default RGB LED animation mode.\n"
        @"• Solid Color: Constant single color (uses the color dropdown to the right).\n"
        @"• Rainbow (Stock): Factory cycling rainbow effect.\n"
        @"• Breathing: Pulsing fade effect using the selected color.\n"
        @"Auto-enables NVRAM override when changed.";
    self.rgbColPop.toolTip =
        @"Boot default RGB LED color (stock White), used when RGB Mode is Solid Color or Breathing.\n"
        @"Auto-enables NVRAM override when changed.";
    set_tip(@[self.tonePop], tone);
    self.lockVcChk.toolTip =
        @"Permanently locks the firmware's voice-changer effects off so accidental button presses or app settings cannot enable pitch/robot modes.\n"
        @"Stock: Off. Auto-enables NVRAM override.";
    set_tip(@[self.sleepPop], sleep);
    set_tip(@[self.lowBatPop], lowBat);
    set_tip(@[self.usbField], usbName);
    set_tip(@[self.serialField], usbSerial);
    set_tip(@[self.rfBufPop], rfBuf);

    set_label_tips(tabView, @{
        @"Bright:": bright, @"Voice Prompts:": tone,
        @"Auto-Sleep (TX):": sleep, @"Low-Bat Alert:": lowBat,
        @"USB Name:": usbName, @"USB Serial:": usbSerial,
        @"Wireless Buffer:": rfBuf, @"(TX & RX; may click if RF weak)": rfBuf
    });
}

- (void)applyTooltips {
    NSArray<NSTabViewItem *> *items = self.tabs.tabViewItems;
    if (items.count >= 3) {
        items[0].toolTip = @"Noise cancellation, analog/digital gain, headphone max ceiling, boot levels, sidetone, and zero-latency DSP bypass.";
        items[1].toolTip = @"High/low-pass filters, 6-band EQ presets, 3-band tone, 14-band hardware SLEQ calibration, preamp trim, compressor/limiter, and noise gate.";
        items[2].toolTip = @"RGB defaults, headphone voice prompts, voice-changer lock, auto-sleep, low-battery alerts, USB identity, and wireless latency buffer.";
        [self applyAudioTabTooltips:items[0].view];
        [self applyEqTabTooltips:items[1].view];
        [self applySystemTabTooltips:items[2].view];
    }

    self.nvramChk.toolTip =
        @"Ignores saved user settings stored in NVRAM flash so your patched firmware defaults load on every boot.\n"
        @"Required if previous Maono Link or device settings would otherwise overwrite patched EQ, HPF/LPF, DRC, RGB, mute, or gain defaults. Wireless pairing is preserved.";
    self.rxSyncChk.toolTip =
        @"When building or flashing Receiver (RX) firmware, also applies preset settings (EQ, HPF/LPF, Tone, DRC, Boot levels, RGB), DSP Bypass, 14-band SLEQ, and NVRAM override to RX so wireless audio matches TX.\n"
        @"Uncheck to patch only Wireless Buffer and USB identity on RX while leaving RX audio processing stock. (TX-only features like Voice Prompts and Knob Gain Scale never affect RX.)";
    self.resetBtn.toolTip =
        @"Resets every UI option across all three tabs back to Stock V1.0.6 defaults.\n"
        @"Does not modify or flash connected hardware.";
}

@end

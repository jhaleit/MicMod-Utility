#ifndef DM40_TOOLTIPS_DATA_H
#define DM40_TOOLTIPS_DATA_H

#define DM40_DISCLAIMER_TITLE "Legal Disclaimer & Risk Notice"
#define DM40_DISCLAIMER_BODY \
    "- Unofficial Utility: This is an independent third-party tool and is not affiliated with, endorsed by, or supported by Maono or SmartLink. All trademarks belong to their respective owners.\n\n" \
    "- No Bundled Firmware: No proprietary firmware binaries are included or redistributed. Official firmware is downloaded directly from Maono or imported from a local archive you provide.\n\n" \
    "- Hardware & Warranty Risk: Modifying or flashing firmware carries inherent risk of malfunction or permanent hardware bricking and may void your manufacturer warranty.\n\n" \
    "- No Warranty: This software is provided strictly \"AS IS\" without warranty of any kind. By accepting, you acknowledge and assume all risk and responsibility."

static const char *const TT_TAB_AUDIO = "Noise cancellation, analog/digital gain, headphone max ceiling, boot levels, sidetone, and zero-latency DSP bypass.";
static const char *const TT_TAB_EQ    = "High/low-pass filters, 6-band EQ presets, 3-band tone, 14-band hardware SLEQ calibration, preamp trim, compressor/limiter, and noise gate.";
static const char *const TT_TAB_SYS   = "RGB defaults, headphone voice prompts, voice-changer lock, auto-sleep, low-battery alerts, USB identity, and wireless latency buffer.";

static const char *const TT_DENOISE =
    "Controls the microphone's built-in TX noise cancellation.\n"
    "- Stock (Always On): Denoise stays active even when the mic NC button is off.\n"
    "- Off When NC Off: Completely disables denoise when NC is off while keeping the physical NC button working.\n"
    "- Always Disabled (Raw Mic): Permanently disables TX noise reduction for an unprocessed signal.\n"
    "Applies to TX. Overridden when DSP Bypass is checked.";
static const char *const TT_NC_STR =
    "Boot default noise-cancellation intensity (0-100%, stock 40%).\n"
    "Higher values remove more background noise but can add voice artifacts.\n"
    "Ignored when Denoise is Always Disabled or DSP Bypass is checked. Auto-enables NVRAM override when changed.";
static const char *const TT_KNOB =
    "Scales the physical gain knob's hardware analog preamp (PGA) lookup curve (50-130%, stock 100%, clamped to hardware max register 63).\n"
    "Above 100% gives more analog gain for quiet voices; below 100% reduces sensitivity to avoid clipping loud sources.\n"
    "Applies to TX (stays active in DSP Bypass mode).";
static const char *const TT_DIG =
    "Fixed digital gain trim (-12 to +12 dB, stock 0 dB) applied in the TX audio path after the ADC.\n"
    "Fine-tunes USB/wireless output level without changing the analog knob curve; high boost can clip loud peaks.\n"
    "Applies to TX (stays active in DSP Bypass mode).";
static const char *const TT_HP_MAX =
    "Sets the 3.5mm headphone DAC output ceiling at 100% volume (TX).\n"
    "- Stock (-1.5 dB): Factory headroom cap.\n"
    "- Max Boost (0 dBFS / +1.5 dB): Removes the cap for louder output on higher-impedance headphones.\n"
    "- Safe Cap (-6 dB): Limits max volume to protect sensitive IEMs or ears.";
static const char *const TT_BOOT_PAIR =
    "Default Mic Gain (left) and Headphone Monitoring Volume (right) loaded on power-on (0-100, stock 87 / 87).\n"
    "Enable \"Override NVRAM on boot\" if saved device settings otherwise take priority.";
static const char *const TT_BOOT_MIC = "Default microphone gain level (0-100, stock 87) loaded on power-on.\nEnable \"Override NVRAM on boot\" if the device already has saved NVRAM settings.";
static const char *const TT_BOOT_HP  = "Default 3.5mm headphone monitoring volume (0-100, stock 87) loaded on power-on.\nEnable \"Override NVRAM on boot\" if the device already has saved NVRAM settings.";
static const char *const TT_MIC_MUTE = "Starts the microphone muted whenever it powers on so you are not live until you unmute.\nStock: Off. Auto-enables NVRAM override.";
static const char *const TT_SIDETONE = "Turns off direct live mic monitoring (hearing your own voice in the 3.5mm headphone jack) on startup.\nStock: Off (sidetone enabled). Auto-enables NVRAM override.";
static const char *const TT_BYPASS   =
    "Zero-latency raw mode: hard-bypasses TX denoise, opens HPF/LPF to 20 Hz-20 kHz, flattens Tone, 6-band EQ, and 14-band hardware SLEQ with EQ bypass, disables DRC/limiter/compressor (TX & RX), disables the noise gate, and locks out the voice changer.\n"
    "Knob Gain Scale, Digital Boost/Cut, Headphone Max, Boot levels, RGB, and System options still work. Auto-enables NVRAM override.";

static const char *const TT_HPF =
    "High-Pass Filter (low-cut) cutoff frequency (20-300 Hz, stock 20 Hz = off).\n"
    "Removes low-frequency rumble below this frequency (desk bumps, AC hum, plosives). Typical voice range: 75-100 Hz.\n"
    "Disabled in DSP Bypass mode. Auto-enables NVRAM override above 20 Hz.";
static const char *const TT_LPF =
    "Low-Pass Filter (high-cut) cutoff frequency (stock 20 kHz = full range).\n"
    "Rolls off frequencies above the selected limit (16/14/12/10 kHz) to reduce hiss, room brightness, or harshness.\n"
    "Disabled in DSP Bypass mode. Auto-enables NVRAM override.";
static const char *const TT_EQ =
    "Replaces the firmware's 6-band parametric voice EQ preset.\n"
    "- Stock Curve: Factory 6-band tuning.\n"
    "- Flat Studio: All 6 bands at 0 dB for neutral capture.\n"
    "- Broadcast Voice: +2 dB @ 120 Hz, -2 dB @ 400 Hz, +2.5 dB @ 4.5 kHz, -2.5 dB @ 8.5 kHz, +1 dB @ 12 kHz.\n"
    "- Warm Podcast: +3 dB @ 110 Hz, -1.5 dB @ 350 Hz, +1.5 dB @ 3.8 kHz, -3 dB @ 7.5 kHz, -1.5 dB @ 12 kHz.\n"
    "Disabled in DSP Bypass mode. Auto-enables NVRAM override.";
static const char *const TT_TONE = "3-band Bass, Mid, and Air tone controls (-12 to +12 dB, stock 0 dB) applied on top of the 6-band EQ.\nDisabled in DSP Bypass mode. Auto-enables NVRAM override.";
static const char *const TT_BASS = "Low-frequency warmth/body adjustment (-12 to +12 dB, stock 0 dB). Cut to reduce boominess; boost for fuller voice. Disabled in DSP Bypass mode.";
static const char *const TT_MID  = "Midrange vocal clarity/presence adjustment (-12 to +12 dB, stock 0 dB). Cut to reduce boxiness/nasality; boost for vocal forwardness. Disabled in DSP Bypass mode.";
static const char *const TT_AIR  = "High-frequency brightness/sparkle adjustment (-12 to +12 dB, stock 0 dB). Cut to soften sibilance; boost for crispness. Disabled in DSP Bypass mode.";
static const char *const TT_SLEQ =
    "Patches the hidden 14-band hardware capsule calibration EQ in the SLEQ partition (factory boosts 7-19 kHz).\n"
    "- Stock 14-Band Cal: Keeps factory capsule EQ.\n"
    "- Tame Sibilance: Lowers positive boosts on 7-19 kHz bands by 4 dB (floor 0 dB) to soften harsh \"S\" sounds.\n"
    "- Smooth Top: Flattens 7-19 kHz bands to 0 dB while keeping lower bands stock.\n"
    "- Bypass All 14 Bands: Sets all 14 calibration bands to 0 dB for an uncolored capsule response.\n"
    "Disabled in DSP Bypass mode.";
static const char *const TT_PREAMP =
    "Offsets the internal preamp gain inside the hardware SLEQ profile (-6 to +8 dB, stock 0 dB; clamped internally to -18..+4 dB).\n"
    "Use negative values for extra headroom before EQ/DRC, or positive values to recover level after flattening SLEQ.\n"
    "Disabled in DSP Bypass mode.";
static const char *const TT_DRC =
    "Built-in Dynamic Range Control.\n"
    "- Stock (Off): No limiting or compression.\n"
    "- Peak Limiter: Catches sudden loud peaks/shouts to prevent digital clipping while leaving normal speech untouched.\n"
    "- Broadcast Compressor: Evens out quiet and loud vocal levels for steadier loudness.\n"
    "Disabled in DSP Bypass mode. Auto-enables NVRAM override.";
static const char *const TT_DRC_THRESH =
    "Sets the TX DRC activation threshold (only takes effect when Dynamics is enabled).\n"
    "- Stock: Factory threshold.\n"
    "- Gentle (+ headroom): Raises threshold (0.70) for lighter processing and more dynamic headroom.\n"
    "- Tight (- threshold): Lowers threshold (0.50) so limiting/compression engages earlier for tighter level control.\n"
    "Applies to TX. Disabled in DSP Bypass mode.";
static const char *const TT_NO_GATE =
    "Disables both the preset noise gate and TX firmware's hardcoded downward-expander threshold (sets it to 0.0).\n"
    "Stops the mic from cutting off soft speech, quiet words, trailing syllables, or instruments.\n"
    "Stock: Off (gate active). Disabled in DSP Bypass mode. Auto-enables NVRAM override.";

static const char *const TT_RGB_OFF = "Powers on the microphone with its RGB LED ring switched off by default (can still be toggled on manually).\nStock: Off (RGB on). Auto-enables NVRAM override.";
static const char *const TT_RGB_BR  = "Boot default RGB LED brightness (0-100%, stock 40%).\nLower brightness also slightly reduces battery usage when wireless. Auto-enables NVRAM override when changed.";
static const char *const TT_RGB_MODE =
    "Boot default RGB LED animation mode.\n"
    "- Solid Color: Constant single color (uses the color dropdown to the right).\n"
    "- Rainbow (Stock): Factory cycling rainbow effect.\n"
    "- Breathing: Pulsing fade effect using the selected color.\n"
    "Auto-enables NVRAM override when changed.";
static const char *const TT_RGB_COL = "Boot default RGB LED color (stock White), used when RGB Mode is Solid Color or Breathing.\nAuto-enables NVRAM override when changed.";
static const char *const TT_PROMPTS =
    "Controls spoken/tone prompts played into the TX 3.5mm headphone monitor (muted by default in V1.0.6).\n"
    "- Stock: All voice prompts stay muted.\n"
    "- Enable All Prompts (TX): Restores power/status/mode/low-battery prompts with sidetone ducking.\n"
    "- Low-Battery Alert Only (TX): Plays only the low-battery warning tone while keeping other prompts silent.\n"
    "Applies to TX only.";
static const char *const TT_LOCK_VC = "Permanently locks the firmware's voice-changer effects off so accidental button presses or app settings cannot enable pitch/robot modes.\nStock: Off. Auto-enables NVRAM override.";
static const char *const TT_SLEEP   = "Sets how long the TX microphone waits while idle before powering off automatically.\nStock (20 min) / Never Auto-Sleep / 60 min / 5 min.\nApplies to TX.";
static const char *const TT_LOWBAT  =
    "Adjusts the TX battery voltage thresholds that trigger low-battery warnings and shutdown stages.\n"
    "- Stock (3.46V): Factory warning threshold.  Late (3.40V): Slightly more runtime.\n"
    "- Early (3.58V): Earlier warning with more remaining battery time.\nApplies to TX.";
static const char *const TT_USB_NAME = "Custom USB product name shown in OS Sound Settings, audio setup, and recording apps.\nLeave blank to keep the stock name. Max 18 ASCII chars on TX, 22 chars on RX.";
static const char *const TT_USB_SN   = "Custom USB serial number string reported to the OS (optional, max 20 ASCII chars; blank keeps stock).\nUseful when connecting multiple units so DAWs distinguish each unit's audio settings.";
static const char *const TT_RF_BUF   =
    "Adjusts the wireless RF frame and PCM jitter buffers to reduce end-to-end wireless latency.\n"
    "- Stock (Safe - 2 RF + 3 PCM): Most resilient to interference.\n"
    "- Low Latency (Tight - 1 RF + 2 PCM): Lower latency with moderate margin.\n"
    "- Minimum (Experimental - 1 RF + 1 PCM): Lowest latency; may click/drop out in weak or crowded RF environments.\n"
    "Applies to both TX and RX (flash the same setting to both units for best results).";

static const char *const TT_NVRAM   = "Ignores saved user settings stored in NVRAM flash so your patched firmware defaults load on every boot.\nRequired if previous settings would otherwise overwrite patched EQ, HPF/LPF, DRC, RGB, mute, or gain defaults. Wireless pairing is preserved.";
static const char *const TT_RX_SYNC = "When building or flashing Receiver (RX) firmware, also applies preset settings (EQ, HPF/LPF, Tone, DRC, Boot levels, RGB), DSP Bypass, 14-band SLEQ, and NVRAM override to RX so wireless audio matches TX.\nUncheck to patch only Wireless Buffer and USB identity on RX.";
static const char *const TT_RESET   = "Resets every UI option across all three tabs back to Stock V1.0.6 defaults.\nDoes not modify or flash connected hardware.";

static const char *const TT_BTN_REFRESH = "Re-scans USB-C ports for connected TX microphone, RX wireless adapter, or bootloader devices.";
static const char *const TT_BTN_BACKUP  = "Saves a backup copy of the currently connected device's firmware into the backups folder.";
static const char *const TT_BTN_FLASH   = "Patches stock V1.0.6 firmware with your selected options, verifies CRCs, and flashes the target device (preserving bootloader and wireless pairing).";
static const char *const TT_BTN_RESTORE = "Flashes unmodified factory V1.0.6 firmware back to the chosen TX or RX unit.";
static const char *const TT_BTN_EXPORT  = "Saves a patched .up firmware image to disk without flashing any hardware.";
static const char *const TT_BTN_CUSTOM  = "Picks an existing .up firmware file (such as a backup or exported custom build) and flashes it directly to the connected device.";
static const char *const TT_BTN_BACKUPS = "Opens the local firmware backups directory.";

static const char *const TT_FW_LINK     = "Opens the official Maono DM40 Pro firmware archive URL in your web browser.";
static const char *const TT_FW_DOWNLOAD = "Downloads the official Maono DM40 Pro ZIP, extracts TX, RX, and reset_6801.bin into ~/Documents/DM40 Pro Firmware, and enables the app.";
static const char *const TT_FW_SELECT   = "Lets you choose a locally downloaded DM40Pro_Upgrade_Tool.zip archive and extracts TX, RX, and reset_6801.bin into ~/Documents/DM40 Pro Firmware.";

#endif

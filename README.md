# MicMod Utility

An unofficial macOS utility for customizing, backing up, and flashing firmware on compatible DM40 Pro wireless microphone (TX) and receiver (RX) hardware over USB-C.

> **Disclaimer & Risk Notice:** MicMod Utility is an independent third-party open-source project and is **not** affiliated with, endorsed by, or supported by Maono or SmartLink. All product names and trademarks belong to their respective owners. No proprietary firmware binaries are included in this repository or release archive. Modifying or flashing device firmware carries inherent risk of malfunction or permanent hardware bricking and may void your manufacturer warranty. This software is provided strictly **"AS IS"** without warranty of any kind—use at your own risk.

---

## Download & Install (macOS)

- **Latest Release:** [`release/MicMod-Utility-v1.0.0-macOS-universal.zip`](release/MicMod-Utility-v1.0.0-macOS-universal.zip) (or download from the repository's **Releases** page)
- **Checksums:** [`release/SHA256SUMS.txt`](release/SHA256SUMS.txt)
- **Requirements:** macOS 12.0 (Monterey) or later — Universal binary (`arm64` Apple Silicon + `x86_64` Intel)

### First Launch Notes
1. Unzip `MicMod-Utility-v1.0.0-macOS-universal.zip` and drag **MicMod Utility.app** to `/Applications`.
2. Because the release is ad-hoc signed rather than notarized with a paid Apple Developer ID, macOS Gatekeeper may block the first launch. Either:
   - Run `xattr -cr "/Applications/MicMod Utility.app"` in Terminal, **or**
   - Attempt to open the app, then go to **System Settings → Privacy & Security** and click **Open Anyway**.
3. On launch, read and accept the **Legal Disclaimer & Risk Notice** to continue (declining exits the app).
4. **Permissions when flashing:**
   - **Input Monitoring:** macOS may prompt you to allow Input Monitoring so the app can send the HID bootloader-reboot command to the microphone/receiver.
   - **Administrator Password:** Flashing uses macOS's `IOUSBHost` device capture in bootloader mode, which prompts for administrator authorization.

---

## First-Run Firmware Setup

MicMod Utility ships with **zero** third-party firmware files. On startup it checks `~/Documents/DM40 Pro Firmware` for the verified V1.0.6 images (`DM40_Pro_TX_V1.0.6_20250423.up`, `DM40_Pro_RX_V1.0.6_20250423.up`, and `reset_6801.bin`).

If those files are not present yet, the flashing controls stay disabled and the setup panel appears above the log with:
- A clickable link to the official Maono firmware archive: `https://update.maono.com/limit/DM40Pro_Upgrade_Tool.zip`
- **Download Firmware** — downloads the official ZIP directly from Maono, extracts and CRC-verifies the TX, RX, and `reset_6801.bin` images into `~/Documents/DM40 Pro Firmware`, and unlocks the app.
- **Select Firmware ZIP...** — lets you pick a locally downloaded `DM40Pro_Upgrade_Tool.zip` archive and extract the verified files into `~/Documents/DM40 Pro Firmware`.

---

## Features

Every setting in the UI includes detailed hover tooltips explaining its behavior and tradeoffs:

- **Audio & Gain:** TX Denoise mode (`Stock`, `Off When NC Off`, `Always Disabled`), NC Strength, Knob Gain Scale (50–130%), Digital Boost/Cut (-12 to +12 dB), Headphone Max ceiling, Boot Mic/HP levels, Boot Mute, Direct Sidetone toggle, and Zero-Latency Raw DSP Bypass.
- **EQ, SLEQ & Dynamics:** High-Pass Filter (20–300 Hz), Low-Pass Filter (10–20 kHz), 6-band EQ presets (`Stock`, `Flat Studio`, `Broadcast Voice`, `Warm Podcast`), 3-band Bass/Mid/Air Tone controls, 14-band hardware capsule SLEQ calibration, Preamp offset, Peak Limiter / Broadcast Compressor + DRC Ceiling, and hidden Noise Gate / Downward Expander toggle.
- **Lighting, Prompts & System:** Boot RGB off/brightness/mode/color, TX headphone Voice Prompts, Voice-Changer lock, TX Auto-Sleep timer, Low-Battery voltage thresholds, custom USB Product Name & Serial Number, and Wireless RF/PCM Latency Buffer.
- **Safety & Recovery:** Bootloader (`0x0000..0x2FFF`) and wireless pairing/NVRAM (`0xFC000..0xFFFFF`) regions are preserved when flashing; includes **Backup Current**, **Restore Stock...**, **Export Modified .up...**, and **Flash Custom .up...**.

---

## Build from Source

Requires Xcode Command Line Tools (`xcode-select --install`):

```bash
./build.sh
```

This compiles the universal `arm64` + `x86_64` binary, signs `build/MicMod Utility.app`, and writes `release/MicMod-Utility-v1.0.0-macOS-universal.zip` and `release/SHA256SUMS.txt`.

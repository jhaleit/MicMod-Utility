# MicMod Utility

An unofficial cross-platform utility (**macOS**, **Windows**, and **Linux**) for customizing, backing up, and flashing firmware on compatible DM40 Pro wireless microphone (TX) and receiver (RX) hardware over USB-C.

> **Disclaimer & Risk Notice:** MicMod Utility is an independent third-party open-source project and is **not** affiliated with, endorsed by, or supported by Maono or SmartLink. All product names and trademarks belong to their respective owners. No proprietary firmware binaries are included in this repository or release archives. Modifying or flashing device firmware carries inherent risk of malfunction or permanent hardware bricking and may void your manufacturer warranty. This software is provided strictly **"AS IS"** without warranty of any kind—use at your own risk.

---

## Download & Install

Download the archive for your OS from the [**Releases**](../../releases) page and verify with `SHA256SUMS.txt`:

| Platform | Package | Requirements |
|---|---|---|
| **macOS** | `MicMod-Utility-v1.0.0-macOS-universal.zip` | macOS 12+ (`arm64` Apple Silicon & `x86_64` Intel) |
| **Windows** | `MicMod-Utility-v1.0.0-Windows-x64.zip` | Windows 10 / 11 (x64, standalone `.exe`) |
| **Linux** | `MicMod-Utility-v1.0.0-Linux-x86_64.tar.gz` | x86_64 with GTK 3 & `libcurl` |

### macOS Notes
1. Unzip and drag **MicMod Utility.app** to `/Applications`.
2. Because the build is ad-hoc signed rather than notarized with an Apple Developer ID, clear quarantine (`xattr -cr "/Applications/MicMod Utility.app"`) or use **System Settings → Privacy & Security → Open Anyway**.
3. Allow **Input Monitoring** if prompted for HID reboot access, and enter your administrator password when flashing in bootloader mode.

### Windows Notes
1. Extract `MicModUtility.exe` and double-click to launch (click **More info → Run anyway** if SmartScreen prompts for an unsigned binary).
2. Uses native Windows HID and `IOCTL_SCSI_PASS_THROUGH_DIRECT` — no Zadig or WinUSB driver replacement needed. Run as Administrator if Windows restricts direct SCSI disk/CD-ROM handle access in bootloader mode.

### Linux Notes
1. Extract the archive and install the udev rule so non-root users can access HID and SCSI generic (`/dev/sg*`) interfaces:
   ```bash
   sudo cp 99-micmod-dm40.rules /etc/udev/rules.d/
   sudo udevadm control --reload-rules && sudo udevadm trigger
   ./micmod-utility
   ```
2. Ensure `gtk+3` and `libcurl` runtime libraries are installed (`sudo apt install libgtk-3-0 libcurl4` on Debian/Ubuntu).

---

## First-Run Firmware Setup

MicMod Utility ships with **zero** third-party firmware files. On startup, after accepting the **Legal Disclaimer & Risk Notice**, it checks `~/Documents/DM40 Pro Firmware` (on Windows: `Documents\DM40 Pro Firmware`) for the verified V1.0.6 images (`DM40_Pro_TX_V1.0.6_20250423.up`, `DM40_Pro_RX_V1.0.6_20250423.up`, and `reset_6801.bin`).

If those files are not present yet, flashing controls stay disabled and the setup panel appears above the log with:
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

- **macOS:** `./build.sh` (requires Xcode Command Line Tools)
- **Windows (MSYS2 MinGW64):** `./windows/build_windows.sh`
- **Linux:** `./linux/build_linux.sh` (requires `libgtk-3-dev` and `libcurl4-openssl-dev`)

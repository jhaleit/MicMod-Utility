#include "dm40pro.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif

static void emit_log(dm40_log_fn fn, void *ctx, const char *fmt, ...) {
    if (!fn) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fn(buf, ctx);
}

static void emit_prog(dm40_progress_fn fn, void *ctx, double frac, const char *status) {
    if (fn) fn(frac, status, ctx);
}

static bool validate_reset_bin(const char *path, char *err, size_t err_len) {
    uint8_t *buf = NULL;
    size_t sz = 0;
    if (!dm40_read_file_alloc(path, &buf, &sz, err, err_len)) return false;
    free(buf);
    if (sz != 0x2000u) { snprintf(err, err_len, "Invalid reset_6801.bin."); return false; }
    return true;
}

static bool enter_bootloader_and_open(dm40_role_t hint_role, dm40_scsi_t *scsi,
                                      dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx,
                                      char *err, size_t err_len) {
    if (scsi) memset(scsi, 0, sizeof(*scsi));
    if (!dm40_usb_ensure_helper(err, err_len)) return false;
    dm40_device_status_t st;
    dm40_probe_status(&st);
    if (st.scsi_found) {
        if ((hint_role == DM40_ROLE_TX && st.tx_found) || (hint_role == DM40_ROLE_RX && st.rx_found)) {
            snprintf(err, err_len, "Another unit is in bootloader mode while %s is in normal mode. Flash or reboot it first.",
                     dm40_role_name(hint_role));
            return false;
        }
        return dm40_scsi_open(scsi, err, err_len);
    }
    dm40_role_t role = hint_role;
    if (role == DM40_ROLE_UNKNOWN) {
        role = st.tx_found ? DM40_ROLE_TX : (st.rx_found ? DM40_ROLE_RX : DM40_ROLE_UNKNOWN);
    }
    if (role == DM40_ROLE_UNKNOWN || (role == DM40_ROLE_TX && !st.tx_found) || (role == DM40_ROLE_RX && !st.rx_found)) {
        bool other = (st.tx_found || st.rx_found);
        snprintf(err, err_len, "%s%s", (role == DM40_ROLE_UNKNOWN) ? "No DM40 Pro device" : dm40_role_name(role),
                 other ? " not found (only the other unit is connected)." : " not detected over USB-C.");
        return false;
    }
    const char *prod = (role == DM40_ROLE_RX) ? (st.rx_product[0] ? st.rx_product : "Maono DM40 RX")
                                              : (st.tx_product[0] ? st.tx_product : "Maono DM40 TX");
    uint16_t pid = (role == DM40_ROLE_RX) ? st.rx_pid : st.tx_pid;
    emit_prog(pfn, ctx, 0.05, "Switching device into bootloader...");
    emit_log(lfn, ctx, "Found %s (%s, PID 0x%04X). Sending HID reboot command...", prod, dm40_role_name(role), pid);
    if (!dm40_hid_enter_bootloader(role, err, err_len)) return false;
    for (int i = 0; i < 40; i++) {
        dm40_sleep_ms(250);
        dm40_device_status_t poll = {0};
        if (dm40_scsi_probe(&poll)) { st.scsi_found = true; break; }
    }
    if (!st.scsi_found) {
        char diag[128] = "";
        dm40_scsi_debug_summary(diag, sizeof(diag));
        snprintf(err, err_len, "Timed out waiting for SMTLINK bootloader. %s", diag);
        return false;
    }
    dm40_sleep_ms(400);
    return dm40_scsi_open(scsi, err, err_len);
}

static bool reboot_with_stub(dm40_scsi_t *scsi, const char *reset_bin_path,
                             dm40_log_fn lfn, void *ctx, char *err, size_t err_len) {
    uint8_t *rst = NULL;
    size_t rst_len = 0;
    if (!dm40_read_file_alloc(reset_bin_path, &rst, &rst_len, err, err_len)) return false;
    if (rst_len != 0x2000u) {
        free(rst); snprintf(err, err_len, "Invalid reset_6801.bin size (%zu).", rst_len); return false;
    }
    emit_log(lfn, ctx, "Uploading reset stub to RAM and rebooting device...");
    bool ok = dm40_write_ram(scsi, SL_RAM_RESET_ADDR, rst + 0x100u, 0x1F00u, err, err_len) &&
              dm40_run_ram(scsi, SL_RAM_RESET_ENTRY, err, err_len);
    free(rst);
    return ok;
}

static bool copy_file_bytes(const char *src, const char *dst) {
    uint8_t *buf = NULL;
    size_t len = 0;
    char tmp_err[64];
    if (!dm40_read_file_alloc(src, &buf, &len, tmp_err, sizeof(tmp_err))) return false;
    FILE *fp = fopen(dst, "wb");
    bool ok = fp && fwrite(buf, 1, len, fp) == len;
    if (fp) fclose(fp);
    free(buf);
    return ok;
}

bool dm40_backup_device(dm40_role_t target_role, const char *fw_dir, const char *backup_root,
                        const char *reset_bin_path, dm40_progress_fn pfn, dm40_log_fn lfn,
                        void *ctx, char *out_dir, size_t out_len, char *err, size_t err_len) {
    if (!validate_reset_bin(reset_bin_path, err, err_len)) return false;

    dm40_scsi_t scsi = {0};
    uint16_t c_ldr = 0, c_pt = 0, c_firm0 = 0, c_nvram = 0, live_full_crc = 0;
    emit_prog(pfn, ctx, 0.05, "Connecting to device...");
    if (!enter_bootloader_and_open(target_role, &scsi, pfn, lfn, ctx, err, err_len)) return false;

    emit_prog(pfn, ctx, 0.30, "Reading live flash CRC-16 fingerprints...");
    bool ok = dm40_get_flash_crc(&scsi, 0x0000u, SL_LOADER_SIZE, &c_ldr, err, err_len) &&
              dm40_get_flash_crc(&scsi, SL_PART_TABLE_ADDR, SL_SECTOR_4K, &c_pt, err, err_len) &&
              dm40_get_flash_crc(&scsi, SL_FIRM_START_ADDR, SL_SECTOR_4K, &c_firm0, err, err_len) &&
              dm40_get_flash_crc(&scsi, SL_NVRAM_ADDR, SL_NVRAM_SIZE, &c_nvram, err, err_len);

    static const char *names[3] = {
        "DM40_Pro_TX_V1.0.6_20250423.up", "DM40_Pro_TX_V1.0.6_20250423_no_denoise.up", "DM40_Pro_RX_V1.0.6_20250423.up"
    };
    static const char *tags[3] = { "TX_stock_V1.0.6", "TX_no_denoise", "RX_stock_V1.0.6" };
    char matched_path[512] = "";
    const char *matched_tag = (c_firm0 == CRC_FIRM0_TX) ? "TX_custom" : (c_firm0 == CRC_FIRM0_RX ? "RX_custom" : "unknown");

    for (int i = 0; ok && i < 3; i++) {
        char cand_path[512], ignore[128];
        snprintf(cand_path, sizeof(cand_path), "%s/%s", fw_dir, names[i]);
        dm40_up_image_t cand;
        if (dm40_load_up(cand_path, &cand, ignore, sizeof(ignore))) {
            uint32_t body_len = (uint32_t)(cand.size - 0x4100u);
            if (cand.pt_crc == c_pt && cand.firm0_crc == c_firm0 &&
                dm40_get_flash_crc(&scsi, SL_FIRM_START_ADDR, body_len, &live_full_crc, err, err_len) &&
                live_full_crc == dm40_crc16(cand.data + 0x4100u, body_len)) {
                snprintf(matched_path, sizeof(matched_path), "%s", cand_path);
                matched_tag = tags[i];
                dm40_free_up(&cand);
                break;
            }
            dm40_free_up(&cand);
        }
    }
    emit_prog(pfn, ctx, 0.75, "Rebooting back to normal audio mode...");
    if (ok) ok = reboot_with_stub(&scsi, reset_bin_path, lfn, ctx, err, err_len);
    dm40_scsi_close(&scsi);
    if (!ok) return false;

    time_t now = time(NULL);
    struct tm tm_now;
#ifdef _WIN32
    localtime_s(&tm_now, &now);
#else
    localtime_r(&now, &tm_now);
#endif
    dm40_mkdir_p(backup_root);
    snprintf(out_dir, out_len, "%s/%04d%02d%02d_%02d%02d%02d_%s", backup_root,
             tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
             tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec, matched_tag);
    dm40_mkdir_p(out_dir);

    char mf_path[512], fw_dst[512];
    snprintf(mf_path, sizeof(mf_path), "%s/manifest.json", out_dir);
    FILE *mf = fopen(mf_path, "w");
    if (mf) {
        fprintf(mf, "{\n  \"match\": \"%s\",\n  \"crc16\": {\"bootloader\": \"0x%04X\", \"part_table\": \"0x%04X\", \"firm_4k\": \"0x%04X\", \"nvram\": \"0x%04X\", \"full_body\": \"0x%04X\"},\n  \"up_copied\": %s\n}\n",
                matched_tag, c_ldr, c_pt, c_firm0, c_nvram, live_full_crc, matched_path[0] ? "true" : "false");
        fclose(mf);
    }
    if (matched_path[0]) {
        snprintf(fw_dst, sizeof(fw_dst), "%s/firmware.up", out_dir);
        copy_file_bytes(matched_path, fw_dst);
    }
    emit_log(lfn, ctx, "Backup verified (%s): loader=0x%04X pt=0x%04X firm0=0x%04X nvram=0x%04X",
             matched_tag, c_ldr, c_pt, c_firm0, c_nvram);
    emit_prog(pfn, ctx, 1.0, "Backup complete.");
    return true;
}

static bool erase_flash_region(dm40_scsi_t *scsi, uint32_t flash_end, dm40_progress_fn pfn,
                               dm40_log_fn lfn, void *ctx, char *err, size_t err_len) {
    emit_prog(pfn, ctx, 0.12, "Erasing flash sectors (preserving bootloader & pairing)...");
    emit_log(lfn, ctx, "Erasing 0x%05X..0x%05X (preserving 0x0000..0x2FFF & 0xFC000..0xFFFFF)...",
             SL_PART_TABLE_ADDR, flash_end);
    for (uint32_t a = SL_PART_TABLE_ADDR; a < 0x10000u; a += SL_SECTOR_4K)
        if (!dm40_erase_4k(scsi, a, err, err_len)) return false;
    uint32_t a = 0x10000u;
    for (; a + SL_BLOCK_64K <= flash_end; a += SL_BLOCK_64K)
        if (!dm40_erase_64k(scsi, a, err, err_len)) return false;
    for (; a < flash_end; a += SL_SECTOR_4K)
        if (!dm40_erase_4k(scsi, a, err, err_len)) return false;
    return true;
}

static bool write_verify_sector(dm40_scsi_t *scsi, const uint8_t *sec, uint32_t addr, char *err, size_t err_len) {
    uint16_t exp_crc = dm40_crc16(sec, SL_SECTOR_4K), got_crc = 0;
    if (!dm40_write_flash(scsi, sec, SL_SECTOR_4K, addr, err, err_len) ||
        !dm40_get_flash_crc(scsi, addr, SL_SECTOR_4K, &got_crc, err, err_len)) return false;
    if (got_crc != exp_crc) {
        snprintf(err, err_len, "CRC verify mismatch at 0x%05X (expected 0x%04X, got 0x%04X).", addr, exp_crc, got_crc);
        return false;
    }
    return true;
}

bool dm40_flash_firmware(const char *up_path, const char *reset_bin_path,
                         dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx,
                         char *err, size_t err_len) {
    dm40_up_image_t img;
    uint32_t aligned_payload = 0, flash_end = 0;
    if (!dm40_load_up(up_path, &img, err, err_len)) return false;
    if (!dm40_compute_flash_plan(img.size, &aligned_payload, &flash_end) ||
        !validate_reset_bin(reset_bin_path, err, err_len)) {
        if (!err[0]) snprintf(err, err_len, "Invalid flash bounds in .up file.");
        dm40_free_up(&img); return false;
    }
    uint8_t *buf = calloc(1, aligned_payload);
    if (!buf) { dm40_free_up(&img); snprintf(err, err_len, "Out of memory."); return false; }
    memcpy(buf, img.data + 0x3100u, img.size - 0x3100u);

    dm40_scsi_t scsi = {0};
    bool ok = enter_bootloader_and_open(img.role, &scsi, pfn, lfn, ctx, err, err_len);
    uint16_t live_ldr = 0, live_f0 = 0;
    if (ok) {
        ok = dm40_get_flash_crc(&scsi, 0x0000u, SL_LOADER_SIZE, &live_ldr, err, err_len) &&
             dm40_get_flash_crc(&scsi, SL_FIRM_START_ADDR, SL_SECTOR_4K, &live_f0, err, err_len);
        emit_log(lfn, ctx, "Connected in bootloader (%s): loader_crc=0x%04X, current_firm0=0x%04X",
                 scsi.update_from_load ? "UPDATE FROM LOAD" : "Mask ROM", live_ldr, live_f0);
        if (ok && ((live_f0 == CRC_FIRM0_TX && img.role == DM40_ROLE_RX) ||
                   (live_f0 == CRC_FIRM0_RX && img.role == DM40_ROLE_TX))) {
            snprintf(err, err_len, "Safety abort: device holds %s firmware, refusing to flash %s.",
                     live_f0 == CRC_FIRM0_TX ? "TX" : "RX", dm40_role_name(img.role));
            ok = false;
        }
    }
    if (ok) ok = erase_flash_region(&scsi, flash_end, pfn, lfn, ctx, err, err_len);
    uint32_t total_steps = aligned_payload / SL_SECTOR_4K;
    for (uint32_t off = SL_SECTOR_4K, step = 0; ok && off < aligned_payload; off += SL_SECTOR_4K, step++) {
        if (!write_verify_sector(&scsi, buf + off, SL_PART_TABLE_ADDR + off, err, err_len)) { ok = false; break; }
        emit_prog(pfn, ctx, 0.25 + 0.65 * ((double)(step + 1) / (double)total_steps), "Writing & verifying firmware...");
    }
    if (ok) {
        emit_prog(pfn, ctx, 0.92, "Committing partition table (0x3000)...");
        ok = write_verify_sector(&scsi, buf, SL_PART_TABLE_ADDR, err, err_len);
    }
    if (ok) { emit_prog(pfn, ctx, 0.97, "Rebooting device..."); ok = reboot_with_stub(&scsi, reset_bin_path, lfn, ctx, err, err_len); }
    dm40_scsi_close(&scsi); free(buf); dm40_free_up(&img);
    if (ok) { emit_log(lfn, ctx, "Flash verified and completed successfully."); emit_prog(pfn, ctx, 1.0, "Complete."); }
    return ok;
}

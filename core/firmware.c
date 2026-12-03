#include "dm40pro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t get_le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint16_t dm40_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

const char *dm40_role_name(dm40_role_t role) {
    if (role == DM40_ROLE_TX) return "Microphone (TX)";
    if (role == DM40_ROLE_RX) return "Receiver (RX)";
    return "Unknown";
}

bool dm40_read_file_alloc(const char *path, uint8_t **out_buf, size_t *out_len, char *err, size_t err_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) { snprintf(err, err_len, "Cannot open file: %s", path); return false; }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); snprintf(err, err_len, "Seek failed: %s", path); return false; }
    long sz = ftell(fp);
    if (sz <= 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp); snprintf(err, err_len, "Invalid file size: %s", path); return false;
    }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); snprintf(err, err_len, "Failed reading file: %s", path); return false;
    }
    fclose(fp);
    *out_buf = buf;
    *out_len = (size_t)sz;
    return true;
}

static dm40_role_t detect_up_role(const uint8_t *data, size_t len) {
    size_t limit = len < 0x5A000u ? len : 0x5A000u;
    for (size_t i = 0x4100u; i + 4 <= limit; i++) {
        if (data[i] == 0x2Fu && data[i + 1] == 0x35u && data[i + 3] == 0x04u) {
            if (data[i + 2] == 0x06u || data[i + 2] == 0x0Du) return DM40_ROLE_TX;
            if (data[i + 2] == 0x05u || data[i + 2] == 0x0Cu) return DM40_ROLE_RX;
        }
    }
    return DM40_ROLE_UNKNOWN;
}

bool dm40_load_up(const char *path, dm40_up_image_t *img, char *err, size_t err_len) {
    memset(img, 0, sizeof(*img));
    if (!dm40_read_file_alloc(path, &img->data, &img->size, err, err_len)) return false;
    if (img->size < 0x5000u || img->size > SL_NVRAM_ADDR + SL_UP_HEADER_SIZE ||
        memcmp(img->data, "CONFIG\0", 7) != 0 || memcmp(img->data + 0x16, "SL6801", 6) != 0 ||
        get_le16(img->data + 0xFE) != 0xAA55u || get_le32(img->data + 0x10) != img->size - SL_UP_HEADER_SIZE) {
        dm40_free_up(img); snprintf(err, err_len, "Invalid SL6801 .up header."); return false;
    }
    img->payload_crc = dm40_crc16(img->data + SL_UP_HEADER_SIZE, img->size - SL_UP_HEADER_SIZE);
    if (img->payload_crc != get_le16(img->data + 0x14)) {
        dm40_free_up(img); snprintf(err, err_len, ".up CONFIG CRC-16 mismatch."); return false;
    }
    uint32_t cnt = get_le32(img->data + 0x3100);
    if (cnt == 0 || cnt > 15) { dm40_free_up(img); snprintf(err, err_len, "Invalid partition count."); return false; }
    img->part_count = cnt;
    for (uint32_t i = 0; i < cnt; i++) {
        const uint8_t *e = img->data + 0x3110u + i * 16u;
        dm40_part_t *p = &img->parts[i];
        memcpy(p->name, e, 4);
        p->flash_off = get_le32(e + 4);
        p->size = get_le32(e + 8);
        p->crc = get_le16(e + 12);
        if (p->crc != 0 && p->flash_off >= SL_FIRM_START_ADDR) {
            if ((size_t)p->flash_off + p->size + SL_UP_HEADER_SIZE > img->size ||
                dm40_crc16(img->data + SL_UP_HEADER_SIZE + p->flash_off, p->size) != p->crc) {
                dm40_free_up(img); snprintf(err, err_len, "Partition %s CRC failed.", p->name); return false;
            }
        }
    }
    img->role = detect_up_role(img->data, img->size);
    img->ldr_crc = dm40_crc16(img->data + 0x100u, SL_LOADER_SIZE);
    img->pt_crc = dm40_crc16(img->data + 0x3100u, SL_SECTOR_4K);
    img->firm0_crc = dm40_crc16(img->data + 0x4100u, SL_SECTOR_4K);
    return true;
}

void dm40_free_up(dm40_up_image_t *img) { free(img->data); memset(img, 0, sizeof(*img)); }

bool dm40_compute_flash_plan(size_t file_size, uint32_t *aligned_payload, uint32_t *flash_end) {
    if (file_size <= 0x4100u) return false;
    uint32_t aligned = ((uint32_t)(file_size - 0x3100u) + 0xFFFu) & ~0xFFFu;
    uint32_t end = SL_PART_TABLE_ADDR + aligned;
    if (end <= SL_FIRM_START_ADDR || end > SL_NVRAM_ADDR) return false;
    *aligned_payload = aligned;
    *flash_end = end;
    return true;
}

void dm40_probe_status(dm40_device_status_t *st) {
    memset(st, 0, sizeof(*st));
    dm40_hid_probe(st);
    dm40_scsi_probe(st);
}

static bool check_case(const char *fw_dir, const char *name, dm40_role_t exp_role,
                       uint16_t exp_pt, uint16_t exp_f0, uint32_t exp_end) {
    char path[512], err[256];
    snprintf(path, sizeof(path), "%s/%s", fw_dir, name);
    dm40_up_image_t img;
    if (!dm40_load_up(path, &img, err, sizeof(err))) {
        fprintf(stderr, "FAIL %s: %s\n", name, err); return false;
    }
    uint32_t aligned = 0, end = 0;
    bool ok = dm40_compute_flash_plan(img.size, &aligned, &end) && img.role == exp_role &&
              img.ldr_crc == CRC_BOOTLOADER_HLKJ && img.pt_crc == exp_pt &&
              img.firm0_crc == exp_f0 && end == exp_end;
    printf("%s %s: role=%s ldr=0x%04X pt=0x%04X firm0=0x%04X end=0x%X\n",
           ok ? "PASS" : "FAIL", name, dm40_role_name(img.role), img.ldr_crc, img.pt_crc, img.firm0_crc, end);
    dm40_free_up(&img);
    return ok;
}

bool dm40_run_self_test(const char *fw_dir) {
    bool ok = check_case(fw_dir, "DM40_Pro_TX_V1.0.6_20250423.up", DM40_ROLE_TX, CRC_PT_TX_STOCK, CRC_FIRM0_TX, 0x6B000u) &&
              check_case(fw_dir, "DM40_Pro_TX_V1.0.6_20250423_no_denoise.up", DM40_ROLE_TX, CRC_PT_TX_NO_DENOISE, CRC_FIRM0_TX, 0x6B000u) &&
              check_case(fw_dir, "DM40_Pro_RX_V1.0.6_20250423.up", DM40_ROLE_RX, CRC_PT_RX_STOCK, CRC_FIRM0_RX, 0x56000u);
    char rst_path[512], err[256];
    uint8_t *rst = NULL;
    size_t rst_len = 0;
    snprintf(rst_path, sizeof(rst_path), "%s/reset_6801.bin", fw_dir);
    if (!dm40_read_file_alloc(rst_path, &rst, &rst_len, err, sizeof(err)) || rst_len != 0x2000u) {
        fprintf(stderr, "FAIL reset_6801.bin: %s (len=%zu)\n", err, rst_len);
        ok = false;
    } else {
        printf("PASS reset_6801.bin: len=0x%zx\n", rst_len);
    }
    free(rst);
    return ok && dm40_patcher_self_test(fw_dir);
}

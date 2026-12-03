#include "dm40pro.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <unistd.h>
#endif

static uint16_t rd_le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

const void *dm40_memmem(const void *hay, size_t hlen, const void *ndl, size_t nlen) {
    const uint8_t *h = (const uint8_t *)hay, *n = (const uint8_t *)ndl;
    if (nlen == 0) return hay;
    if (!hay || !ndl || hlen < nlen) return NULL;
    for (size_t i = 0; i <= hlen - nlen; i++) {
        if (h[i] == n[0] && memcmp(h + i, n, nlen) == 0) return h + i;
    }
    return NULL;
}

bool dm40_strcasestr_has(const char *hay, const char *ndl) {
    if (!hay || !ndl || !ndl[0]) return false;
    size_t nlen = strlen(ndl);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)ndl[i])) i++;
        if (i == nlen) return true;
    }
    return false;
}

void dm40_sleep_ms(unsigned int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    usleep((useconds_t)ms * 1000u);
#endif
}

bool dm40_mkdir_p(const char *path) {
    if (!path || !path[0]) return false;
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\')) tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char sep = *p;
            if (p == tmp + 2 && tmp[1] == ':') continue;
            *p = '\0';
#ifdef _WIN32
            _mkdir(tmp);
#else
            mkdir(tmp, 0755);
#endif
            *p = sep;
        }
    }
#ifdef _WIN32
    _mkdir(tmp);
    DWORD attr = GetFileAttributesA(tmp);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    mkdir(tmp, 0755);
    struct stat st;
    return stat(tmp, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool valid_up_role(const char *path, dm40_role_t expected) {
    dm40_up_image_t img;
    char err[128] = "";
    if (!dm40_load_up(path, &img, err, sizeof(err))) return false;
    bool ok = (img.role == expected);
    dm40_free_up(&img);
    return ok;
}

bool dm40_has_valid_firmware(const char *dir) {
    if (!dir || !dir[0]) return false;
    char tx[1024], rx[1024], rst[1024];
    snprintf(tx, sizeof(tx), "%s/%s", dir, DM40_TX_STOCK_FILE);
    snprintf(rx, sizeof(rx), "%s/%s", dir, DM40_RX_STOCK_FILE);
    snprintf(rst, sizeof(rst), "%s/%s", dir, DM40_RST_FILE);
    struct stat st;
    if (stat(rst, &st) != 0 || (size_t)st.st_size != 0x2000u) return false;
    return valid_up_role(tx, DM40_ROLE_TX) && valid_up_role(rx, DM40_ROLE_RX);
}

static bool write_exact_file(const char *path, const uint8_t *buf, size_t len) {
    FILE *fp = fopen(path, "wb");
    bool ok = fp && fwrite(buf, 1, len, fp) == len;
    if (fp) fclose(fp);
    return ok;
}

bool dm40_scan_buffer_for_firmware(const uint8_t *buf, size_t len, const char *filename,
                                    const char *tmp_cand_path,
                                    uint8_t **tx_out, size_t *tx_len,
                                    uint8_t **rx_out, size_t *rx_len,
                                    uint8_t **rst_out, size_t *rst_len) {
    if (!buf || len < 0x2000u) return false;
    if (!*rst_out && filename && strcmp(filename, DM40_RST_FILE) == 0 && len == 0x2000u) {
        *rst_out = malloc(0x2000u);
        if (*rst_out) { memcpy(*rst_out, buf, 0x2000u); *rst_len = 0x2000u; }
    }
    if (!*rst_out) {
        static const uint8_t rst_hdr[16] = {
            0xF0, 0x8D, 0x83, 0x00, 0x0D, 0x02, 0x82, 0x00,
            0xF1, 0x14, 0x82, 0x00, 0xF1, 0x14, 0x82, 0x00
        };
        size_t pos = 0;
        while (pos + 0x2000u <= len) {
            const uint8_t *m = dm40_memmem(buf + pos, len - pos, rst_hdr, sizeof(rst_hdr));
            if (!m) break;
            size_t off = (size_t)(m - buf);
            if (off + 0x2000u <= len && dm40_crc16(m, 0x2000u) == 0x83CEu) {
                *rst_out = malloc(0x2000u);
                if (*rst_out) { memcpy(*rst_out, m, 0x2000u); *rst_len = 0x2000u; }
                break;
            }
            pos = off + 1u;
        }
    }
    size_t pos = 0;
    while ((!*tx_out || !*rx_out) && pos + 0x5000u <= len) {
        const uint8_t *m = dm40_memmem(buf + pos, len - pos, "CONFIG\0", 7);
        if (!m) break;
        size_t off = (size_t)(m - buf);
        if (off + 0x100u <= len && memcmp(m + 0x16u, "SL6801", 6) == 0 && rd_le16(m + 0xFEu) == 0xAA55u) {
            uint32_t plen = rd_le32(m + 0x10u);
            size_t total = (size_t)plen + 0x100u;
            if (plen >= 0x4F00u && off + total <= len && dm40_crc16(m + 0x100u, plen) == rd_le16(m + 0x14u)) {
                if (write_exact_file(tmp_cand_path, m, total)) {
                    dm40_up_image_t img; char ignore[64];
                    if (dm40_load_up(tmp_cand_path, &img, ignore, sizeof(ignore))) {
                        if (img.role == DM40_ROLE_TX && !*tx_out) {
                            *tx_out = malloc(total);
                            if (*tx_out) { memcpy(*tx_out, m, total); *tx_len = total; }
                        } else if (img.role == DM40_ROLE_RX && !*rx_out) {
                            *rx_out = malloc(total);
                            if (*rx_out) { memcpy(*rx_out, m, total); *rx_len = total; }
                        }
                        dm40_free_up(&img);
                    }
                    remove(tmp_cand_path);
                }
                pos = off + total;
                continue;
            }
        }
        pos = off + 1u;
    }
    return (*tx_out && *rx_out && *rst_out);
}

bool dm40_write_firmware_dir(const char *dest_dir, const uint8_t *tx, size_t tx_len,
                             const uint8_t *rx, size_t rx_len, const uint8_t *rst, size_t rst_len,
                             char *err, size_t err_len) {
    if (!tx || !rx || !rst) {
        snprintf(err, err_len, "Archive did not contain valid TX, RX, and reset_6801.bin images (missing:%s%s%s).",
                 tx ? "" : " TX", rx ? "" : " RX", rst ? "" : " reset");
        return false;
    }
    char p_tx[1024], p_rx[1024], p_rst[1024];
    snprintf(p_tx, sizeof(p_tx), "%s/%s", dest_dir, DM40_TX_STOCK_FILE);
    snprintf(p_rx, sizeof(p_rx), "%s/%s", dest_dir, DM40_RX_STOCK_FILE);
    snprintf(p_rst, sizeof(p_rst), "%s/%s", dest_dir, DM40_RST_FILE);
    if (!dm40_mkdir_p(dest_dir) || !write_exact_file(p_tx, tx, tx_len) ||
        !write_exact_file(p_rx, rx, rx_len) || !write_exact_file(p_rst, rst, rst_len) ||
        !dm40_has_valid_firmware(dest_dir)) {
        snprintf(err, err_len, "Failed writing verified firmware into %s.", dest_dir);
        return false;
    }
    return true;
}

static void add_part(char *out, size_t cap, size_t *used, const char *item) {
    if (!item || !item[0] || *used + 4 >= cap) return;
    *used += (size_t)snprintf(out + *used, cap - *used, "%s%s", *used ? ", " : "", item);
}

void dm40_format_summary(const dm40_mod_opts_t *o, char *out, size_t out_len) {
    static const char *eq_n[4] = {"Stock", "EQ=Flat", "EQ=Broadcast", "EQ=Warm"};
    static const char *sl_n[4] = {"Stock", "SLEQ=DeHarsh", "SLEQ=SmoothTop", "SLEQ=Flat"};
    static const char *col_n[8] = {"White", "Cyan", "Blue", "Red", "Orange", "Yellow", "Purple", "Green"};
    size_t u = 0; out[0] = '\0';
    char tmp[64];
    if (o->bypass_all_dsp) {
        add_part(out, out_len, &u, "DSP=BypassAll(ZeroLatency)");
    } else {
        if (o->denoise == DM40_DENOISE_ON_DEMAND) add_part(out, out_len, &u, "Denoise=OnDemand");
        else if (o->denoise == DM40_DENOISE_ALWAYS_OFF) add_part(out, out_len, &u, "Denoise=Off");
        if (o->denoise_strength != 40) { snprintf(tmp, sizeof(tmp), "NC=%d%%", o->denoise_strength); add_part(out, out_len, &u, tmp); }
        if (o->hpf_hz != 20) { snprintf(tmp, sizeof(tmp), "HPF=%dHz", o->hpf_hz); add_part(out, out_len, &u, tmp); }
        if (o->lpf_hz != 20000) { snprintf(tmp, sizeof(tmp), "LPF=%dk", o->lpf_hz / 1000); add_part(out, out_len, &u, tmp); }
        if (o->eq > 0 && o->eq < 4) add_part(out, out_len, &u, eq_n[o->eq]);
        if (o->bass_db || o->mid_db || o->treble_db) { snprintf(tmp, sizeof(tmp), "Tone=%+d/%+d/%+d", o->bass_db, o->mid_db, o->treble_db); add_part(out, out_len, &u, tmp); }
        if (o->sleq_mode > 0 && o->sleq_mode < 4) add_part(out, out_len, &u, sl_n[o->sleq_mode]);
        if (o->sleq_preamp_offset_db != 0) { snprintf(tmp, sizeof(tmp), "Preamp=%+ddB", o->sleq_preamp_offset_db); add_part(out, out_len, &u, tmp); }
        if (o->drc != DM40_DRC_STOCK) add_part(out, out_len, &u, o->drc == DM40_DRC_LIMITER ? "DRC=Limiter" : "DRC=Comp");
        if (o->disable_gate) add_part(out, out_len, &u, "Gate=Off");
        if (o->lock_voice_changer) add_part(out, out_len, &u, "VC=Locked");
    }
    if (o->knob_gain_pct != 100) { snprintf(tmp, sizeof(tmp), "Knob=%d%%", o->knob_gain_pct); add_part(out, out_len, &u, tmp); }
    if (o->digital_gain_db != 0) { snprintf(tmp, sizeof(tmp), "Trim=%+ddB", o->digital_gain_db); add_part(out, out_len, &u, tmp); }
    if (o->hp_max != DM40_HP_MAX_STOCK) add_part(out, out_len, &u, o->hp_max == DM40_HP_MAX_BOOST ? "HP=+1.5dB" : "HP=-6dB");
    if (o->boot_mic_mute) add_part(out, out_len, &u, "BootMute");
    if (o->boot_sidetone_off) add_part(out, out_len, &u, "Sidetone=Off");
    if (o->boot_mic_gain != 87 || o->boot_hp_vol != 87) { snprintf(tmp, sizeof(tmp), "Boot=%d/%d", o->boot_mic_gain, o->boot_hp_vol); add_part(out, out_len, &u, tmp); }
    if (o->rgb_off) add_part(out, out_len, &u, "RGB=Off");
    else if (o->rgb_mode == 0) { snprintf(tmp, sizeof(tmp), "RGB=Solid-%s(%d%%)", col_n[o->rgb_color & 7], o->rgb_brightness); add_part(out, out_len, &u, tmp); }
    else if (o->rgb_brightness != 40 || o->rgb_mode != 1 || o->rgb_color != 0) { snprintf(tmp, sizeof(tmp), "RGB=%d%%(M%d)", o->rgb_brightness, o->rgb_mode); add_part(out, out_len, &u, tmp); }
    if (o->tone_mode != DM40_TONE_STOCK) add_part(out, out_len, &u, o->tone_mode == DM40_TONE_ENABLE_ALL ? "Prompts=Enabled" : "Prompts=LowBatOnly");
    if (o->sleep_mode == DM40_SLEEP_DISABLED) add_part(out, out_len, &u, "Sleep=Never");
    else if (o->sleep_mode != DM40_SLEEP_STOCK) add_part(out, out_len, &u, o->sleep_mode == DM40_SLEEP_60MIN ? "Sleep=60m" : "Sleep=5m");
    if (o->lowbat_mode != DM40_LOWBAT_STOCK) add_part(out, out_len, &u, o->lowbat_mode == DM40_LOWBAT_LATE ? "LowBat=Late" : "LowBat=Early");
    if (o->rf_buf != DM40_RF_BUF_STOCK) add_part(out, out_len, &u, o->rf_buf == DM40_RF_BUF_TIGHT ? "RFBuf=Tight" : "RFBuf=Min");
    if (o->ignore_nvram_preset) add_part(out, out_len, &u, "NVRAM=Override");
    if (o->usb_name[0]) { snprintf(tmp, sizeof(tmp), "USB=\"%s\"", o->usb_name); add_part(out, out_len, &u, tmp); }
    if (o->usb_serial[0]) { snprintf(tmp, sizeof(tmp), "SN=\"%s\"", o->usb_serial); add_part(out, out_len, &u, tmp); }
    if (!u) snprintf(out, out_len, "Stock V1.0.6 (no modifications)");
}

#include "dm40pro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static uint16_t get_le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void dm40_mod_opts_default(dm40_mod_opts_t *opts) {
    memset(opts, 0, sizeof(*opts));
    opts->denoise = DM40_DENOISE_STOCK;
    opts->denoise_strength = 40;
    opts->knob_gain_pct = 100;
    opts->hpf_hz = 20;
    opts->lpf_hz = 20000;
    opts->eq = DM40_EQ_STOCK;
    opts->drc = DM40_DRC_STOCK;
    opts->boot_mic_gain = 87;
    opts->boot_hp_vol = 87;
    opts->rgb_brightness = 40;
    opts->rgb_mode = 1;
    opts->apply_dsp_to_rx = true;
}

static void patch_tx_audio(uint8_t *buf, const dm40_mod_opts_t *o) {
    if (o->bypass_all_dsp || o->denoise == DM40_DENOISE_ALWAYS_OFF) {
        buf[0x02F256u] = 0x00u;
        buf[0x02F25Au] = 0x00u;
        buf[0x03DA6Eu] = 0x00u; buf[0x03DA6Fu] = 0x24u; /* movs r4, #0 */
        buf[0x03DA92u] = 0x00u;
        buf[0x0414A2u] = 0x00u;
    } else if (o->denoise == DM40_DENOISE_ON_DEMAND) {
        buf[0x0414A2u] = 0x00u;
        buf[0x03DA78u] = 0x00u; buf[0x03DA79u] = 0xBFu; /* nop: always pass r4 enable */
        buf[0x03DA92u] = 0x21u; buf[0x03DA93u] = 0x46u; /* mov r1, r4 */
        buf[0x02F256u] = 0x00u;
    }

    int pct = clamp_int(o->knob_gain_pct, 50, 130);
    if (pct != 100) {
        for (size_t i = 0; i <= 100; i++) {
            int scaled = ((int)buf[0x02AF25u + i] * pct + 50) / 100;
            buf[0x02AF25u + i] = (uint8_t)clamp_int(scaled, 0, 63);
        }
    }

    int db = clamp_int(o->digital_gain_db, -12, 12);
    if (db != 0) {
        float f = (float)db;
        uint32_t bits = 0;
        memcpy(&bits, &f, 4);
        uint16_t hi16 = (uint16_t)(bits >> 16);
        /* Replace `ldr.w r3, [r8, #0x1c0]` (0x046266) with `movt r3, #hi16`; r3 holds 1 from guard. */
        uint16_t hw1 = (uint16_t)(0xF2C0u | (((hi16 >> 11) & 1u) << 10) | ((hi16 >> 12) & 0xFu));
        uint16_t hw2 = (uint16_t)((((hi16 >> 8) & 0x7u) << 12) | (3u << 8) | (hi16 & 0xFFu));
        put_le16(buf + 0x046266u, hw1);
        put_le16(buf + 0x046268u, hw2);
    }
}

static void patch_common_preset(uint8_t *cfg, uint8_t *p, const dm40_mod_opts_t *o, bool allow_denoise_str) {
    if (o->sleep_mode == DM40_SLEEP_DISABLED) put_le16(cfg + 0x16u, 0u);
    if (o->bypass_all_dsp) {
        put_le16(p + 0x086u, 20u); put_le16(p + 0x07Cu, 20000u);
        put_le16(p + 0x04Cu, 2000u); put_le16(p + 0x060u, 2000u); put_le16(p + 0x074u, 2000u);
        for (size_t b = 0; b < 6u; b++) put_le16(p + 0x08Cu + b * 10u + 6u, 2000u);
        put_le16(p + 0x0E6u, 0u);
        put_le16(p + 0x104u, 0u); put_le16(p + 0x106u, 0u);
        put_le16(p + 0x15Cu, 0u);
    } else {
        if (o->hpf_hz != 20) put_le16(p + 0x086u, (uint16_t)clamp_int(o->hpf_hz, 20, 300));
        if (o->lpf_hz != 20000) put_le16(p + 0x07Cu, (uint16_t)clamp_int(o->lpf_hz, 8000, 20000));

        if (o->eq == DM40_EQ_FLAT) {
            for (size_t b = 0; b < 6u; b++) put_le16(p + 0x08Cu + b * 10u + 6u, 2000u);
        } else if (o->eq == DM40_EQ_BROADCAST || o->eq == DM40_EQ_WARM) {
            static const uint16_t profiles[2][6][5] = {
                {{1,1,120,2020,100},{1,1,400,1980,120},{1,1,1000,2000,100},
                 {1,1,4500,2025,150},{1,1,8500,1975,300},{1,1,12000,2010,100}},
                {{1,1,110,2030,90},{1,1,350,1985,120},{1,1,1200,2000,100},
                 {1,1,3800,2015,140},{1,1,7500,1970,220},{1,1,12000,1985,100}}
            };
            size_t idx = (o->eq == DM40_EQ_WARM) ? 1u : 0u;
            for (size_t b = 0; b < 6u; b++) {
                for (size_t f = 0; f < 5u; f++) put_le16(p + 0x08Cu + b * 10u + f * 2u, profiles[idx][b][f]);
            }
        }

        if (o->bass_db != 0) put_le16(p + 0x04Cu, (uint16_t)(2000 + clamp_int(o->bass_db, -12, 12) * 10));
        if (o->mid_db != 0) put_le16(p + 0x060u, (uint16_t)(2000 + clamp_int(o->mid_db, -12, 12) * 10));
        if (o->treble_db != 0) put_le16(p + 0x074u, (uint16_t)(2000 + clamp_int(o->treble_db, -12, 12) * 10));
        if (o->disable_gate) put_le16(p + 0x0E6u, 0u);

        if (o->drc == DM40_DRC_LIMITER) { put_le16(p + 0x104u, 1u); put_le16(p + 0x106u, 2u); }
        else if (o->drc == DM40_DRC_COMPRESSOR) { put_le16(p + 0x104u, 1u); put_le16(p + 0x106u, 1u); }

        if (allow_denoise_str && o->denoise_strength != 40) {
            put_le16(p + 0x10Au, 3u);
            put_le16(p + 0x10Cu, (uint16_t)clamp_int(o->denoise_strength, 0, 100));
        }
        if (o->lock_voice_changer) put_le16(p + 0x15Cu, 0u);
    }
    if (o->boot_mic_mute) put_le16(p + 0x0FAu, 1u);
    put_le16(p + 0x0FCu, (uint16_t)clamp_int(o->boot_mic_gain, 0, 100));
    put_le16(p + 0x0FEu, (uint16_t)clamp_int(o->boot_hp_vol, 0, 100));
    if (o->boot_sidetone_off) put_le16(p + 0x102u, 1u);
    if (o->rgb_off) put_le16(p + 0x112u, 0u);
    if (o->rgb_brightness != 40) put_le16(p + 0x114u, (uint16_t)clamp_int(o->rgb_brightness, 0, 100));
    if (o->rgb_mode != 1) put_le16(p + 0x116u, (uint16_t)clamp_int(o->rgb_mode, 0, 2));
    if (o->rgb_color != 0) put_le16(p + 0x118u, (uint16_t)clamp_int(o->rgb_color, 0, 7));
}

static void apply_nvram_override(uint8_t *preset_fn, uint8_t *cfg_fn) {
    static const uint8_t ret0[4] = {0x00u, 0x20u, 0x70u, 0x47u}; /* movs r0, #0; bx lr */
    memcpy(preset_fn, ret0, 4u);
    memcpy(cfg_fn, ret0, 4u);
}

static void patch_rf_buf(uint8_t *buf, dm40_role_t role, dm40_rf_buf_t mode) {
    if (mode == DM40_RF_BUF_STOCK) return;
    static const uint32_t tx_rf[3] = {0x04289Cu, 0x00A830u, 0x00A90Eu};
    static const uint32_t tx_pcm[2] = {0x042C5Cu, 0x00B568u};
    static const uint32_t rx_rf[3] = {0x036484u, 0x009F74u, 0x00A052u};
    static const uint32_t rx_pcm[2] = {0x036844u, 0x00AD08u};
    const uint32_t *rf = (role == DM40_ROLE_TX) ? tx_rf : rx_rf;
    const uint32_t *pcm = (role == DM40_ROLE_TX) ? tx_pcm : rx_pcm;
    uint8_t rf_frames = 1u;
    uint8_t pcm_blocks = (mode == DM40_RF_BUF_MIN) ? 1u : 2u;
    for (size_t i = 0; i < 3u; i++) buf[rf[i]] = rf_frames;
    for (size_t i = 0; i < 2u; i++) buf[pcm[i]] = pcm_blocks;
}

static void update_up_crcs(uint8_t *buf, size_t len) {
    uint32_t cnt = get_le32(buf + 0x3100u);
    for (uint32_t i = 0; i < cnt && i < 15; i++) {
        uint8_t *e = buf + 0x3110u + i * 16u;
        uint32_t off = get_le32(e + 4);
        uint32_t sz = get_le32(e + 8);
        uint16_t old_crc = get_le16(e + 12);
        if (old_crc != 0u && off >= SL_FIRM_START_ADDR) {
            put_le16(e + 12, dm40_crc16(buf + SL_UP_HEADER_SIZE + off, sz));
        }
    }
    put_le16(buf + 0x14u, dm40_crc16(buf + SL_UP_HEADER_SIZE, len - SL_UP_HEADER_SIZE));
}

bool dm40_build_modified_up(const char *stock_up_path, const char *out_up_path,
                            const dm40_mod_opts_t *opts, char *err, size_t err_len) {
    dm40_up_image_t img;
    if (!dm40_load_up(stock_up_path, &img, err, err_len)) return false;

    uint8_t *b = img.data;
    bool assets_ok = true;
    if (img.role == DM40_ROLE_TX) {
        if (b[0x03DA6Eu] != 0x04u || b[0x03DA6Fu] != 0x46u || b[0x046266u] != 0xD8u ||
            b[0x046267u] != 0xF8u || b[0x0412EAu] != 0x03u || b[0x03D0BAu] != 0x40u ||
            b[0x03DB85u] != 0xE0u || b[0x03D96Fu] != 0x28u ||
            b[0x037650u] != 0x70u || b[0x037651u] != 0x47u ||
            b[0x04289Cu] != 0x02u || b[0x00A830u] != 0x02u || b[0x00A90Eu] != 0x02u ||
            b[0x042C5Cu] != 0x03u || b[0x00B568u] != 0x03u ||
            memcmp(b + 0x02EBCFu, "Maono", 5) != 0 || memcmp(b + 0x02EBEDu, "DM40", 4) != 0 ||
            memcmp(b + 0x06A100u, "SLEQ", 4) != 0) {
            dm40_free_up(&img);
            snprintf(err, err_len, "Unexpected TX baseline bytes (must patch stock TX V1.0.6).");
            return false;
        }
        patch_tx_audio(b, opts);
        dm40_patch_tx_hw(b, opts);
        dm40_patch_tx_tones(b, opts->tone_mode);
        patch_rf_buf(b, DM40_ROLE_TX, opts->rf_buf);
        patch_common_preset(b + 0x02F132u, b + 0x02F14Eu, opts,
                            !opts->bypass_all_dsp && opts->denoise != DM40_DENOISE_ALWAYS_OFF);
        if (opts->ignore_nvram_preset) apply_nvram_override(b + 0x03EB3Cu, b + 0x03EC94u);
        assets_ok = dm40_patch_sleq(b + 0x06A100u, opts);
        dm40_patch_ascii_slot(b + 0x02EBCFu, 18u, opts->usb_name);
        dm40_patch_ascii_slot(b + 0x02EBEDu, 20u, opts->usb_serial);
    } else if (img.role == DM40_ROLE_RX) {
        if (memcmp(b + 0x026F14u, "Maono", 5) != 0 || memcmp(b + 0x026F36u, "DM40", 4) != 0 ||
            memcmp(b + 0x055100u, "SLEQ", 4) != 0 || b[0x03353Cu] != 0x38u || b[0x0324EBu] != 0x28u ||
            b[0x036484u] != 0x02u || b[0x009F74u] != 0x02u || b[0x00A052u] != 0x02u ||
            b[0x036844u] != 0x03u || b[0x00AD08u] != 0x03u) {
            dm40_free_up(&img);
            snprintf(err, err_len, "Unexpected RX baseline bytes (must patch stock RX V1.0.6).");
            return false;
        }
        patch_rf_buf(b, DM40_ROLE_RX, opts->rf_buf);
        if (opts->apply_dsp_to_rx) {
            patch_common_preset(b + 0x027462u, b + 0x02747Eu, opts, !opts->bypass_all_dsp);
            if (opts->ignore_nvram_preset) apply_nvram_override(b + 0x03353Cu, b + 0x033694u);
            if (opts->bypass_all_dsp) dm40_patch_rx_bypass(b);
            assets_ok = dm40_patch_sleq(b + 0x055100u, opts);
        }
        dm40_patch_ascii_slot(b + 0x026F14u, 22u, opts->usb_name);
        dm40_patch_ascii_slot(b + 0x026F36u, 20u, opts->usb_serial);
    } else {
        dm40_free_up(&img);
        snprintf(err, err_len, "Unknown firmware role.");
        return false;
    }

    if (!assets_ok) {
        dm40_free_up(&img);
        snprintf(err, err_len, "Failed patching SLEQ or TONE asset partition.");
        return false;
    }
    update_up_crcs(b, img.size);
    FILE *fp = fopen(out_up_path, "wb");
    bool w_ok = fp && fwrite(b, 1, img.size, fp) == img.size;
    if (fp) fclose(fp);
    dm40_free_up(&img);
    if (!w_ok) { snprintf(err, err_len, "Failed writing %s", out_up_path); return false; }

    dm40_up_image_t verify;
    if (!dm40_load_up(out_up_path, &verify, err, err_len)) return false;
    dm40_free_up(&verify);
    return true;
}

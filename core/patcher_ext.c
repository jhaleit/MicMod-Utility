#include "dm40pro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t get_le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static void put_le16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu); }
static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void put_f32(uint8_t *p, float v) {
    uint32_t bits = 0;
    memcpy(&bits, &v, 4);
    put_le32(p, bits);
}

static void encode_movw_r2(uint8_t *p, uint16_t imm16) {
    uint16_t hw1 = (uint16_t)(0xF240u | (((imm16 >> 11) & 1u) << 10) | ((imm16 >> 12) & 0xFu));
    uint16_t hw2 = (uint16_t)((((imm16 >> 8) & 0x7u) << 12) | (2u << 8) | (imm16 & 0xFFu));
    put_le16(p, hw1);
    put_le16(p + 2, hw2);
}

void dm40_patch_ascii_slot(uint8_t *slot, size_t max_chars, const char *val) {
    if (!val || !val[0]) return;
    memset(slot, 0, max_chars + 1u);
    size_t n = strlen(val);
    if (n > max_chars) n = max_chars;
    memcpy(slot, val, n);
}

bool dm40_patch_sleq(uint8_t *sleq_base, const dm40_mod_opts_t *o) {
    if (memcmp(sleq_base, "SLEQ", 4) != 0) return false;
    if (!o->bypass_all_dsp && o->sleq_mode == DM40_SLEQ_STOCK && o->sleq_preamp_offset_db == 0) return true;

    int preamp_adj = o->sleq_preamp_offset_db;
    if (preamp_adj < -6) preamp_adj = -6;
    if (preamp_adj > 8) preamp_adj = 8;

    for (size_t i = 0; i < 99u; i++) {
        uint8_t *rec = sleq_base + 0x10u + i * 8u;
        uint8_t grp = rec[0], param = rec[1], band = rec[2];
        float val = 0.0f;
        memcpy(&val, rec + 4, 4);

        if (grp == 0u && param == 0x02u) {
            if (o->bypass_all_dsp || o->sleq_mode == DM40_SLEQ_FLAT) {
                val = 0.0f;
            } else if (o->sleq_mode == DM40_SLEQ_DE_HARSH && band >= 10u && val > 0.0f) {
                val = (val > 4.0f) ? (val - 4.0f) : 0.0f;
            } else if (o->sleq_mode == DM40_SLEQ_SMOOTH_TOP && band >= 10u) {
                val = 0.0f;
            }
            put_f32(rec + 4, val);
        } else if (!o->bypass_all_dsp && grp == 0u && param == 0xDDu && preamp_adj != 0) {
            val += (float)preamp_adj;
            if (val < -18.0f) val = -18.0f;
            if (val > 4.0f) val = 4.0f;
            put_f32(rec + 4, val);
        }
    }
    return true;
}

static void encode_branch(uint8_t *p, uint32_t src_va, uint32_t dst_va, bool is_bl) {
    int32_t off = (int32_t)(dst_va - (src_va + 4u));
    uint32_t u = (uint32_t)off, s = (off < 0) ? 1u : 0u;
    uint32_t j1 = (~(u >> 23) ^ s) & 1u, j2 = (~(u >> 22) ^ s) & 1u;
    put_le16(p, (uint16_t)(0xF000u | (s << 10) | ((u >> 12) & 0x3FFu)));
    put_le16(p + 2, (uint16_t)((is_bl ? 0xD000u : 0x9000u) | (j1 << 13) | (j2 << 11) | ((u >> 1) & 0x7FFu)));
}

void dm40_patch_tx_tones(uint8_t *buf, dm40_tone_mode_t mode) {
    if (mode == DM40_TONE_STOCK) return;
    /* Stock V1.0.6 omits tplayer_ioctl(1, &req) calls; append helpers into FIRM tail padding. */
    static const uint8_t stub[98] = {
        0x10,0xB5, 0x86,0xB0, 0x08,0x4C, 0x24,0x68, 0x64,0xB1, 0x00,0x23, 0x00,0x93, 0x05,0x90,
        0x01,0x21, 0x01,0x91, 0x02,0x91, 0x03,0x91, 0x46,0x23, 0x04,0x93, 0x6A,0x46, 0x20,0x46,
        0xE8,0xF7, 0x46,0xF8, 0x06,0xB0, 0x10,0xBD, 0xE0,0xC3, 0x82,0x00, 0x0B,0x20, 0xE7,0xE7,
        0x08,0xB5, 0xDC,0xF7, 0x35,0xFC, 0x02,0x20, 0xFF,0xF7, 0xE2,0xFF, 0x08,0xBD, 0x08,0xB5,
        0xDC,0xF7, 0x76,0xFC, 0x04,0x20, 0xFF,0xF7, 0xDB,0xFF, 0x08,0xBD, 0x0E,0x28, 0x06,0xD1,
        0x08,0xB5, 0x09,0x20, 0xFF,0xF7, 0xD4,0xFF, 0x0E,0x20, 0xBD,0xE8, 0x08,0x40, 0xE8,0xF7,
        0x29,0xBB
    };
    put_le32(buf + 0x003118u, 0x057A00u);
    memcpy(buf + 0x05BA80u, stub, sizeof(stub));
    buf[0x00BAB0u] = 0x68u; /* Read active player->state (+0x68) for sidetone ducking. */
    encode_branch(buf + 0x037E7Cu, 0x00C37D7Cu, 0x00C5B9CCu, false);
    if (mode == DM40_TONE_ENABLE_ALL) {
        encode_branch(buf + 0x037650u, 0x00C37550u, 0x00C5B9ACu, false);
        encode_branch(buf + 0x043138u, 0x00C43038u, 0x00C5B9B0u, true);
        encode_branch(buf + 0x04314Eu, 0x00C4304Eu, 0x00C5B9BEu, true);
    }
}

void dm40_patch_rx_bypass(uint8_t *buf) {
    /* Force r0 = 0 (DRC off) in rx_drc_apply while preserving mixer routing. */
    static const uint8_t drc_off[4] = {0x00u, 0x20u, 0x59u, 0xE0u};
    memcpy(buf + 0x0324EAu, drc_off, 4u);
}

void dm40_patch_tx_hw(uint8_t *buf, const dm40_mod_opts_t *o) {
    /* 0x0412EA holds `movs r2, #3` (-1.5 dB DAC ceiling when volume == 100%). */
    if (o->hp_max == DM40_HP_MAX_BOOST) buf[0x0412EAu] = 0x00u;
    else if (o->hp_max == DM40_HP_MAX_SAFE) buf[0x0412EAu] = 0x0Cu;

    if (o->bypass_all_dsp || o->disable_gate) put_f32(buf + 0x03DA60u, 0.0f);
    if (!o->bypass_all_dsp) {
        if (o->drc_thresh == DM40_DRC_THRESH_GENTLE) put_f32(buf + 0x03DA5Cu, 0.70f);
        else if (o->drc_thresh == DM40_DRC_THRESH_TIGHT) put_f32(buf + 0x03DA5Cu, 0.50f);
    }

    if (o->bypass_all_dsp || o->lock_voice_changer) {
        static const uint8_t vc_off[4] = {0x00u, 0x23u, 0x00u, 0xBFu}; /* movs r3, #0; nop */
        memcpy(buf + 0x03E198u, vc_off, 4u);
    }
    if (o->bypass_all_dsp) {
        static const uint8_t drc_off[4] = {0x00u, 0x20u, 0x59u, 0xE0u};
        memset(buf + 0x02F80Cu, 1, 14u);      /* Boot 14-band EQ identity bypass (b0=1). */
        buf[0x03DB85u] = 0xC0u;               /* eq_apply ch0: bypass = 1 (r12) */
        buf[0x03DBC7u] = 0xE0u;               /* eq_apply ch1: bypass = 1 (lr) */
        memcpy(buf + 0x03D96Eu, drc_off, 4u); /* drc_apply: force DRC off, keep routing */
    }

    /* 0x03D0BA sets the idle tick budget (3000 = 20 min); 0x0398E4 invokes power_off. */
    if (o->sleep_mode == DM40_SLEEP_DISABLED) {
        static const uint8_t nops[4] = {0x00u, 0xBFu, 0x00u, 0xBFu};
        encode_movw_r2(buf + 0x03D0BAu, 0u);
        memcpy(buf + 0x0398E4u, nops, 4u);
    } else if (o->sleep_mode == DM40_SLEEP_60MIN) {
        encode_movw_r2(buf + 0x03D0BAu, 9000u);
    } else if (o->sleep_mode == DM40_SLEEP_5MIN) {
        encode_movw_r2(buf + 0x03D0BAu, 750u);
    }

    if (o->lowbat_mode == DM40_LOWBAT_LATE) {
        static const uint16_t mv[4] = {3360u, 3400u, 3450u, 3520u};
        for (size_t i = 0; i < 4u; i++) put_le16(buf + 0x02EB66u + i * 2u, mv[i]);
    } else if (o->lowbat_mode == DM40_LOWBAT_EARLY) {
        static const uint16_t mv[4] = {3580u, 3630u, 3670u, 3700u};
        for (size_t i = 0; i < 4u; i++) put_le16(buf + 0x02EB66u + (i + 1u) * 2u, mv[i]);
    }
}

bool dm40_patcher_self_test(const char *fw_dir) {
    char tx_stock[512], tx_nd[512], rx_stock[512], err[256];
    char tmp_nd[512], tmp_all[512], tmp_95[512], tmp_rx[512], tmp_byp_tx[512], tmp_byp_rx[512];
#ifdef _WIN32
    const char *td = getenv("TEMP");
    if (!td || !td[0]) td = ".";
#else
    const char *td = "/tmp";
#endif
    snprintf(tmp_nd, sizeof(tmp_nd), "%s/dm40_test_nd.up", td);
    snprintf(tmp_all, sizeof(tmp_all), "%s/dm40_test_all.up", td);
    snprintf(tmp_95, sizeof(tmp_95), "%s/dm40_test_95.up", td);
    snprintf(tmp_rx, sizeof(tmp_rx), "%s/dm40_test_rx.up", td);
    snprintf(tmp_byp_tx, sizeof(tmp_byp_tx), "%s/dm40_test_byp_tx.up", td);
    snprintf(tmp_byp_rx, sizeof(tmp_byp_rx), "%s/dm40_test_byp_rx.up", td);
    snprintf(tx_stock, sizeof(tx_stock), "%s/DM40_Pro_TX_V1.0.6_20250423.up", fw_dir);
    snprintf(tx_nd, sizeof(tx_nd), "%s/DM40_Pro_TX_V1.0.6_20250423_no_denoise.up", fw_dir);
    snprintf(rx_stock, sizeof(rx_stock), "%s/DM40_Pro_RX_V1.0.6_20250423.up", fw_dir);

    dm40_mod_opts_t o;
    dm40_mod_opts_default(&o); o.denoise = DM40_DENOISE_ALWAYS_OFF;
    if (!dm40_build_modified_up(tx_stock, tmp_nd, &o, err, sizeof(err))) {
        fprintf(stderr, "FAIL patcher nd: %s\n", err); return false;
    }
    uint8_t *a = NULL, *b = NULL; size_t la = 0, lb = 0;
    bool ok = dm40_read_file_alloc(tmp_nd, &a, &la, err, sizeof(err)) &&
              dm40_read_file_alloc(tx_nd, &b, &lb, err, sizeof(err)) &&
              la == lb && memcmp(a, b, la) == 0;
    free(a); free(b);
    printf("%s patcher bit-exact no_denoise\n", ok ? "PASS" : "FAIL");

    dm40_mod_opts_default(&o);
    o.denoise = DM40_DENOISE_ON_DEMAND; o.denoise_strength = 65; o.knob_gain_pct = 125;
    o.digital_gain_db = 6; o.hp_max = DM40_HP_MAX_BOOST; o.boot_mic_mute = true;
    o.boot_sidetone_off = true; o.hpf_hz = 80; o.lpf_hz = 14000; o.eq = DM40_EQ_FLAT;
    o.bass_db = 3; o.mid_db = -2; o.treble_db = 2; o.sleq_mode = DM40_SLEQ_DE_HARSH;
    o.sleq_preamp_offset_db = 2; o.drc = DM40_DRC_LIMITER; o.drc_thresh = DM40_DRC_THRESH_GENTLE;
    o.disable_gate = true; o.rgb_off = true; o.rgb_brightness = 20; o.rgb_mode = 0; o.rgb_color = 7;
    o.tone_mode = DM40_TONE_ENABLE_ALL; o.lock_voice_changer = true;
    o.sleep_mode = DM40_SLEEP_DISABLED; o.lowbat_mode = DM40_LOWBAT_LATE; o.rf_buf = DM40_RF_BUF_TIGHT;
    o.boot_mic_gain = 90; o.boot_hp_vol = 80; o.ignore_nvram_preset = true;
    snprintf(o.usb_name, sizeof(o.usb_name), "DM40 Studio");
    snprintf(o.usb_serial, sizeof(o.usb_serial), "STUDIO00001");
    if (!dm40_build_modified_up(tx_stock, tmp_all, &o, err, sizeof(err))) ok = false;
    if (dm40_read_file_alloc(tmp_all, &a, &la, err, sizeof(err))) {
        bool m = a[0x046266u] == 0xC4u && a[0x046267u] == 0xF2u && a[0x0412EAu] == 0x00u &&
                 a[0x02AF25u + 100] == 60u && get_le16(a + 0x02F1D4u) == 80u &&
                 get_le16(a + 0x02F1CAu) == 14000u && get_le16(a + 0x02F19Au) == 2030u &&
                 get_le16(a + 0x02F234u) == 0u && a[0x03DA60u] == 0u &&
                 get_le16(a + 0x02F266u) == 7u && get_le32(a + 0x003118u) == 0x057A00u &&
                 a[0x05BA80u] == 0x10u && a[0x00BAB0u] == 0x68u && a[0x037650u] == 0x24u &&
                 a[0x03E198u] == 0x00u && a[0x042FBAu] == 0x01u && a[0x0398E4u] == 0x00u &&
                 get_le16(a + 0x02EB66u) == 3360u && a[0x03EB3Cu] == 0x00u && a[0x03EC94u] == 0x00u &&
                 a[0x04289Cu] == 1u && a[0x00A830u] == 1u && a[0x00A90Eu] == 1u &&
                 a[0x042C5Cu] == 2u && a[0x00B568u] == 2u &&
                 strcmp((char *)a + 0x02EBCFu, "DM40 Studio") == 0 &&
                 strcmp((char *)a + 0x02EBEDu, "STUDIO00001") == 0;
        printf("%s patcher combined TX mods\n", m ? "PASS" : "FAIL");
        ok = ok && m; free(a);
    } else { ok = false; }

    dm40_mod_opts_default(&o); o.knob_gain_pct = 95;
    if (dm40_build_modified_up(tx_stock, tmp_95, &o, err, sizeof(err)) &&
        dm40_read_file_alloc(tmp_95, &a, &la, err, sizeof(err))) {
        bool m = (a[0x02AF25u + 100] == 46u);
        printf("%s patcher knob 95%% scale (PGA=%u)\n", m ? "PASS" : "FAIL", a[0x02AF25u + 100]);
        ok = ok && m; free(a);
    } else { ok = false; }

    dm40_mod_opts_default(&o); o.hpf_hz = 100; o.rgb_off = true; o.sleq_mode = DM40_SLEQ_FLAT;
    o.ignore_nvram_preset = true;
    snprintf(o.usb_name, sizeof(o.usb_name), "DM40 Wireless");
    snprintf(o.usb_serial, sizeof(o.usb_serial), "RXUNIT00001");
    if (dm40_build_modified_up(rx_stock, tmp_rx, &o, err, sizeof(err)) &&
        dm40_read_file_alloc(tmp_rx, &a, &la, err, sizeof(err))) {
        bool m = get_le16(a + 0x027504u) == 100u && get_le16(a + 0x027590u) == 0u &&
                 get_le32(a + 0x0552A4u) == 0u && a[0x03353Cu] == 0x00u && a[0x033694u] == 0x00u &&
                 strcmp((char *)a + 0x026F14u, "DM40 Wireless") == 0 &&
                 strcmp((char *)a + 0x026F36u, "RXUNIT00001") == 0;
        printf("%s patcher RX full parity + USB\n", m ? "PASS" : "FAIL");
        ok = ok && m; free(a);
    } else { ok = false; }

    dm40_mod_opts_default(&o); o.bypass_all_dsp = true; o.knob_gain_pct = 115; o.ignore_nvram_preset = true; o.rf_buf = DM40_RF_BUF_MIN;
    if (dm40_build_modified_up(tx_stock, tmp_byp_tx, &o, err, sizeof(err)) &&
        dm40_build_modified_up(rx_stock, tmp_byp_rx, &o, err, sizeof(err))) {
        bool m = dm40_read_file_alloc(tmp_byp_tx, &a, &la, err, sizeof(err)) &&
                 a[0x03DA6Eu] == 0x00u && a[0x02F80Cu] == 1u &&
                 a[0x03DB85u] == 0xC0u && a[0x03DBC7u] == 0xE0u &&
                 a[0x03D96Eu] == 0x00u && a[0x03D971u] == 0xE0u &&
                 a[0x040B5Au] == 0x00u && a[0x040B66u] == 0x00u && a[0x040B9Cu] == 0x00u &&
                 a[0x04289Cu] == 1u && a[0x00A830u] == 1u && a[0x00A90Eu] == 1u && a[0x042C5Cu] == 1u && a[0x00B568u] == 1u &&
                 a[0x042FBAu] == 0x01u && a[0x02AF25u + 100] == 55u;
        free(a); a = NULL;
        m = m && dm40_read_file_alloc(tmp_byp_rx, &a, &la, err, sizeof(err)) &&
                 a[0x0324EAu] == 0x00u && a[0x0324EDu] == 0xE0u &&
                 get_le32(a + 0x0552A4u) == 0u &&
                 a[0x036484u] == 1u && a[0x009F74u] == 1u && a[0x00A052u] == 1u && a[0x036844u] == 1u && a[0x00AD08u] == 1u &&
                 a[0x0353A4u] == 0x00u && a[0x03541Cu] == 0x00u;
        free(a);
        printf("%s patcher zero-latency DSP bypass\n", m ? "PASS" : "FAIL");
        ok = ok && m;
    } else { ok = false; }

    remove(tmp_nd); remove(tmp_all); remove(tmp_95); remove(tmp_rx); remove(tmp_byp_tx); remove(tmp_byp_rx);
    return ok;
}

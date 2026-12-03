#include "linux_app.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int sl_i(GtkWidget *w) { return (int)llround(gtk_range_get_value(GTK_RANGE(w))); }
static int cb_i(GtkWidget *w) { int i = gtk_combo_box_get_active(GTK_COMBO_BOX(w)); return i < 0 ? 0 : i; }
static bool chk_b(GtkWidget *w) { return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w)); }
static int ent_i(GtkWidget *w, int def) { const char *s = gtk_entry_get_text(GTK_ENTRY(w)); return (s && s[0]) ? atoi(s) : def; }
static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void linux_sync_bypass(LinuxApp *a) {
    if (!a->fw_ready || a->busy) return;
    gboolean on = !chk_b(a->bypass_dsp);
    GtkWidget *c[] = { a->denoise, a->denoise_sl, a->hpf_ed, a->lpf, a->eq, a->bass_sl,
                       a->mid_sl, a->treb_sl, a->sleq, a->preamp_sl, a->drc, a->drc_thresh, a->no_gate };
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) gtk_widget_set_sensitive(c[i], on);
}

void linux_on_preset_ctrl(LinuxApp *a) {
    if (a->loading) return;
    bool has = chk_b(a->bypass_dsp) || cb_i(a->lpf) > 0 || cb_i(a->eq) > 0 || cb_i(a->drc) > 0 ||
               sl_i(a->denoise_sl) != 40 || sl_i(a->bass_sl) != 0 || sl_i(a->mid_sl) != 0 ||
               sl_i(a->treb_sl) != 0 || sl_i(a->rgb_br_sl) != 40 || cb_i(a->rgb_mode) != 1 ||
               cb_i(a->rgb_col) > 0 || chk_b(a->mic_mute) || chk_b(a->sidetone_off) ||
               chk_b(a->no_gate) || chk_b(a->rgb_off) || chk_b(a->lock_vc) || ent_i(a->hpf_ed, 20) > 20;
    if (has) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->nvram), TRUE);
    linux_sync_bypass(a);
}

void linux_set_mod_enabled(LinuxApp *a, bool en) {
    GtkWidget *all[] = {
        a->denoise, a->denoise_sl, a->knob_sl, a->dig_sl, a->hp_max, a->mic_ed, a->hp_ed,
        a->mic_mute, a->sidetone_off, a->bypass_dsp, a->hpf_ed, a->lpf, a->eq, a->bass_sl,
        a->mid_sl, a->treb_sl, a->sleq, a->preamp_sl, a->drc, a->drc_thresh, a->no_gate,
        a->rgb_off, a->rgb_br_sl, a->rgb_mode, a->rgb_col, a->tone, a->lock_vc, a->sleep_cb,
        a->lowbat, a->usb_ed, a->sn_ed, a->rf_buf, a->nvram, a->rx_sync, a->reset_btn
    };
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) gtk_widget_set_sensitive(all[i], en);
    if (en) linux_sync_bypass(a);
}

void linux_reset_options(LinuxApp *a) {
    a->loading = true;
    GtkWidget *cbs[] = { a->denoise, a->hp_max, a->lpf, a->eq, a->sleq, a->drc, a->drc_thresh,
                         a->rgb_mode, a->rgb_col, a->tone, a->sleep_cb, a->lowbat, a->rf_buf };
    for (size_t i = 0; i < sizeof(cbs) / sizeof(cbs[0]); i++) gtk_combo_box_set_active(GTK_COMBO_BOX(cbs[i]), 0);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->rgb_mode), 1);
    gtk_range_set_value(GTK_RANGE(a->denoise_sl), 40); gtk_range_set_value(GTK_RANGE(a->knob_sl), 100);
    gtk_range_set_value(GTK_RANGE(a->dig_sl), 0);      gtk_range_set_value(GTK_RANGE(a->bass_sl), 0);
    gtk_range_set_value(GTK_RANGE(a->mid_sl), 0);      gtk_range_set_value(GTK_RANGE(a->treb_sl), 0);
    gtk_range_set_value(GTK_RANGE(a->preamp_sl), 0);   gtk_range_set_value(GTK_RANGE(a->rgb_br_sl), 40);
    gtk_entry_set_text(GTK_ENTRY(a->mic_ed), "87"); gtk_entry_set_text(GTK_ENTRY(a->hp_ed), "87");
    gtk_entry_set_text(GTK_ENTRY(a->hpf_ed), "20"); gtk_entry_set_text(GTK_ENTRY(a->usb_ed), "");
    gtk_entry_set_text(GTK_ENTRY(a->sn_ed), "");
    GtkWidget *chks[] = { a->bypass_dsp, a->mic_mute, a->sidetone_off, a->no_gate, a->rgb_off, a->lock_vc, a->nvram };
    for (size_t i = 0; i < sizeof(chks) / sizeof(chks[0]); i++) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(chks[i]), FALSE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->rx_sync), TRUE);
    a->loading = false;
    linux_sync_bypass(a);
}

dm40_mod_opts_t linux_read_options(LinuxApp *a) {
    static const int lpf_map[5] = {20000, 16000, 14000, 12000, 10000};
    static const int rgb_hw[8] = {0, 3, 4, 5, 7, 1, 2, 6};
    dm40_mod_opts_t o; dm40_mod_opts_default(&o);
    o.bypass_all_dsp = chk_b(a->bypass_dsp);
    o.denoise = (dm40_denoise_mode_t)cb_i(a->denoise);
    o.denoise_strength = clamp_i(sl_i(a->denoise_sl), 0, 100);
    o.knob_gain_pct = clamp_i(sl_i(a->knob_sl), 50, 130);
    o.digital_gain_db = clamp_i(sl_i(a->dig_sl), -12, 12);
    o.hp_max = (dm40_hp_max_t)cb_i(a->hp_max);
    o.boot_mic_gain = clamp_i(ent_i(a->mic_ed, 87), 0, 100);
    o.boot_hp_vol = clamp_i(ent_i(a->hp_ed, 87), 0, 100);
    o.boot_mic_mute = chk_b(a->mic_mute);
    o.boot_sidetone_off = chk_b(a->sidetone_off);
    o.ignore_nvram_preset = chk_b(a->nvram);
    o.hpf_hz = clamp_i(ent_i(a->hpf_ed, 20), 20, 300);
    o.lpf_hz = lpf_map[clamp_i(cb_i(a->lpf), 0, 4)];
    o.eq = (dm40_eq_preset_t)cb_i(a->eq);
    o.bass_db = clamp_i(sl_i(a->bass_sl), -12, 12);
    o.mid_db = clamp_i(sl_i(a->mid_sl), -12, 12);
    o.treble_db = clamp_i(sl_i(a->treb_sl), -12, 12);
    o.sleq_mode = (dm40_sleq_mode_t)cb_i(a->sleq);
    o.sleq_preamp_offset_db = clamp_i(sl_i(a->preamp_sl), -6, 8);
    o.drc = (dm40_drc_mode_t)cb_i(a->drc);
    o.drc_thresh = (dm40_drc_thresh_t)cb_i(a->drc_thresh);
    o.disable_gate = chk_b(a->no_gate);
    o.rgb_off = chk_b(a->rgb_off);
    o.rgb_brightness = clamp_i(sl_i(a->rgb_br_sl), 0, 100);
    o.rgb_mode = cb_i(a->rgb_mode);
    o.rgb_color = rgb_hw[clamp_i(cb_i(a->rgb_col), 0, 7)];
    o.tone_mode = (dm40_tone_mode_t)cb_i(a->tone);
    o.lock_voice_changer = chk_b(a->lock_vc);
    o.sleep_mode = (dm40_sleep_mode_t)cb_i(a->sleep_cb);
    o.lowbat_mode = (dm40_lowbat_mode_t)cb_i(a->lowbat);
    o.rf_buf = (dm40_rf_buf_t)cb_i(a->rf_buf);
    o.apply_dsp_to_rx = chk_b(a->rx_sync);
    snprintf(o.usb_name, sizeof(o.usb_name), "%s", gtk_entry_get_text(GTK_ENTRY(a->usb_ed)));
    snprintf(o.usb_serial, sizeof(o.usb_serial), "%s", gtk_entry_get_text(GTK_ENTRY(a->sn_ed)));
    return o;
}

void linux_save_settings(LinuxApp *a) {
    const char *cfg = g_get_user_config_dir();
    char dir[512], path[512];
    snprintf(dir, sizeof(dir), "%s/micmod-utility", cfg); dm40_mkdir_p(dir);
    snprintf(path, sizeof(path), "%s/settings.bin", dir);
    dm40_mod_opts_t o = linux_read_options(a);
    FILE *fp = fopen(path, "wb"); if (fp) { fwrite(&o, 1, sizeof(o), fp); fclose(fp); }
}

void linux_load_settings(LinuxApp *a) {
    char path[512]; snprintf(path, sizeof(path), "%s/micmod-utility/settings.bin", g_get_user_config_dir());
    FILE *fp = fopen(path, "rb"); dm40_mod_opts_t o;
    if (!fp || fread(&o, 1, sizeof(o), fp) != sizeof(o)) { if (fp) fclose(fp); return; }
    fclose(fp);
    a->loading = true;
    static const int lpf_map[5] = {20000, 16000, 14000, 12000, 10000};
    static const int rev_col[8] = {0, 5, 6, 1, 2, 3, 7, 4};
    int li = 0; for (int i = 0; i < 5; i++) if (lpf_map[i] == o.lpf_hz) li = i;
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->denoise), o.denoise);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->hp_max), o.hp_max);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->lpf), li);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->eq), o.eq);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->sleq), o.sleq_mode);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->drc), o.drc);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->drc_thresh), o.drc_thresh);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->rgb_mode), o.rgb_mode);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->rgb_col), rev_col[o.rgb_color & 7]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->tone), o.tone_mode);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->sleep_cb), o.sleep_mode);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->lowbat), o.lowbat_mode);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->rf_buf), o.rf_buf);
    gtk_range_set_value(GTK_RANGE(a->denoise_sl), o.denoise_strength);
    gtk_range_set_value(GTK_RANGE(a->knob_sl), o.knob_gain_pct);
    gtk_range_set_value(GTK_RANGE(a->dig_sl), o.digital_gain_db);
    gtk_range_set_value(GTK_RANGE(a->bass_sl), o.bass_db);
    gtk_range_set_value(GTK_RANGE(a->mid_sl), o.mid_db);
    gtk_range_set_value(GTK_RANGE(a->treb_sl), o.treble_db);
    gtk_range_set_value(GTK_RANGE(a->preamp_sl), o.sleq_preamp_offset_db);
    gtk_range_set_value(GTK_RANGE(a->rgb_br_sl), o.rgb_brightness);
    char b[32];
    snprintf(b, sizeof(b), "%d", o.boot_mic_gain); gtk_entry_set_text(GTK_ENTRY(a->mic_ed), b);
    snprintf(b, sizeof(b), "%d", o.boot_hp_vol);   gtk_entry_set_text(GTK_ENTRY(a->hp_ed), b);
    snprintf(b, sizeof(b), "%d", o.hpf_hz);        gtk_entry_set_text(GTK_ENTRY(a->hpf_ed), b);
    gtk_entry_set_text(GTK_ENTRY(a->usb_ed), o.usb_name);
    gtk_entry_set_text(GTK_ENTRY(a->sn_ed), o.usb_serial);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->bypass_dsp), o.bypass_all_dsp);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->mic_mute), o.boot_mic_mute);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->sidetone_off), o.boot_sidetone_off);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->no_gate), o.disable_gate);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->rgb_off), o.rgb_off);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->lock_vc), o.lock_voice_changer);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->nvram), o.ignore_nvram_preset);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->rx_sync), o.apply_dsp_to_rx);
    a->loading = false;
}

#include "linux_app.h"
#include "tooltips_data.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static GtkWidget *mk_lbl(const char *t, const char *tip) {
    GtkWidget *l = gtk_label_new(t);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    if (tip) gtk_widget_set_tooltip_text(l, tip);
    return l;
}

static GtkWidget *mk_combo(const char *const *items, int cnt, int sel, const char *tip, GCallback cb) {
    GtkWidget *w = gtk_combo_box_text_new();
    for (int i = 0; i < cnt; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), items[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(w), sel);
    gtk_widget_set_tooltip_text(w, tip);
    g_signal_connect(w, "changed", cb, NULL);
    return w;
}

static GtkWidget *mk_scale(double lo, double hi, double val, const char *tip, GCallback cb) {
    GtkWidget *w = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, lo, hi, 1.0);
    gtk_scale_set_digits(GTK_SCALE(w), 0);
    gtk_range_set_value(GTK_RANGE(w), val);
    gtk_widget_set_hexpand(w, TRUE);
    gtk_widget_set_tooltip_text(w, tip);
    g_signal_connect(w, "value-changed", cb, NULL);
    return w;
}

static GtkWidget *mk_entry(const char *val, const char *ph, int chars, const char *tip) {
    GtkWidget *w = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(w), val);
    gtk_entry_set_placeholder_text(GTK_ENTRY(w), ph);
    gtk_entry_set_width_chars(GTK_ENTRY(w), chars);
    gtk_widget_set_tooltip_text(w, tip);
    return w;
}

static GtkWidget *mk_chk(const char *t, bool on, const char *tip, GCallback cb) {
    GtkWidget *w = gtk_check_button_new_with_label(t);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), on);
    gtk_widget_set_tooltip_text(w, tip);
    g_signal_connect(w, "toggled", cb, NULL);
    return w;
}

static void on_ctrl_cb(GtkWidget *w, gpointer data) { (void)w; (void)data; linux_on_preset_ctrl(&g_lapp); }
static void on_hpf_cb(GtkEditable *e, gpointer data) { (void)e; (void)data; linux_on_preset_ctrl(&g_lapp); }

static GtkWidget *new_grid(void) {
    GtkWidget *g = gtk_grid_new();
    gtk_container_set_border_width(GTK_CONTAINER(g), 10);
    gtk_grid_set_row_spacing(GTK_GRID(g), 8);
    gtk_grid_set_column_spacing(GTK_GRID(g), 8);
    return g;
}

void linux_build_tabs(LinuxApp *a) {
    GtkWidget *g0 = new_grid();
    static const char *den[] = {"Stock (Always On)", "Off When NC Off (Keep Button)", "Always Disabled (Raw Mic)"};
    static const char *hpm[] = {"Stock (-1.5 dB)", "Max Boost (0 dBFS / +1.5 dB)", "Safe Cap (-6 dB)"};
    a->denoise = mk_combo(den, 3, 0, TT_DENOISE, G_CALLBACK(on_ctrl_cb));
    a->denoise_sl = mk_scale(0, 100, 40, TT_NC_STR, G_CALLBACK(on_ctrl_cb));
    a->knob_sl = mk_scale(50, 130, 100, TT_KNOB, G_CALLBACK(on_ctrl_cb));
    a->dig_sl = mk_scale(-12, 12, 0, TT_DIG, G_CALLBACK(on_ctrl_cb));
    a->hp_max = mk_combo(hpm, 3, 0, TT_HP_MAX, G_CALLBACK(on_ctrl_cb));
    a->mic_ed = mk_entry("87", "87", 5, TT_BOOT_MIC);
    a->hp_ed = mk_entry("87", "87", 5, TT_BOOT_HP);
    a->mic_mute = mk_chk("Mute Mic on Boot", false, TT_MIC_MUTE, G_CALLBACK(on_ctrl_cb));
    a->sidetone_off = mk_chk("Disable Direct Sidetone (Monitoring) on Boot", false, TT_SIDETONE, G_CALLBACK(on_ctrl_cb));
    a->bypass_dsp = mk_chk("Bypass All Built-In Effects (Zero-Latency Raw Mode - Disables Denoise, EQ, Limiter & Comp)", false, TT_BYPASS, G_CALLBACK(on_ctrl_cb));
    gtk_grid_attach(GTK_GRID(g0), mk_lbl("Denoise (TX):", TT_DENOISE), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g0), a->denoise, 1, 0, 2, 1);
    gtk_grid_attach(GTK_GRID(g0), mk_lbl("NC Strength (%):", TT_NC_STR), 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g0), a->denoise_sl, 4, 0, 2, 1);
    gtk_grid_attach(GTK_GRID(g0), mk_lbl("Knob Gain (%):", TT_KNOB), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(g0), a->knob_sl, 1, 1, 2, 1);
    gtk_grid_attach(GTK_GRID(g0), mk_lbl("Digital Trim (dB):", TT_DIG), 3, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(g0), a->dig_sl, 4, 1, 2, 1);
    gtk_grid_attach(GTK_GRID(g0), mk_lbl("Headphone Max:", TT_HP_MAX), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(g0), a->hp_max, 1, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(g0), mk_lbl("Boot Gain / HP:", TT_BOOT_PAIR), 3, 2, 1, 1);
    GtkWidget *boot_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_pack_start(GTK_BOX(boot_box), a->mic_ed, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(boot_box), mk_lbl("/", TT_BOOT_PAIR), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(boot_box), a->hp_ed, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(g0), boot_box, 4, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(g0), a->mic_mute, 0, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(g0), a->sidetone_off, 2, 3, 4, 1);
    gtk_grid_attach(GTK_GRID(g0), a->bypass_dsp, 0, 4, 6, 1);

    GtkWidget *g1 = new_grid();
    static const char *lpf[] = {"Stock (20 kHz)", "16 kHz", "14 kHz", "12 kHz", "10 kHz"};
    static const char *eq[]  = {"Stock Curve", "Flat Studio", "Broadcast Voice", "Warm Podcast"};
    static const char *slq[] = {"Stock 14-Band Cal", "Tame Sibilance (-4 dB 7-19k)", "Smooth Top (0 dB 7-19k)", "Bypass All 14 Bands (0 dB)"};
    static const char *drc[] = {"Stock (Off)", "Peak Limiter", "Broadcast Compressor"};
    static const char *thr[] = {"Stock", "Gentle (+ headroom)", "Tight (- threshold)"};
    a->hpf_ed = mk_entry("20", "20..300", 6, TT_HPF);
    g_signal_connect(a->hpf_ed, "changed", G_CALLBACK(on_hpf_cb), NULL);
    a->lpf = mk_combo(lpf, 5, 0, TT_LPF, G_CALLBACK(on_ctrl_cb));
    a->eq = mk_combo(eq, 4, 0, TT_EQ, G_CALLBACK(on_ctrl_cb));
    a->bass_sl = mk_scale(-12, 12, 0, TT_BASS, G_CALLBACK(on_ctrl_cb));
    a->mid_sl = mk_scale(-12, 12, 0, TT_MID, G_CALLBACK(on_ctrl_cb));
    a->treb_sl = mk_scale(-12, 12, 0, TT_AIR, G_CALLBACK(on_ctrl_cb));
    a->sleq = mk_combo(slq, 4, 0, TT_SLEQ, G_CALLBACK(on_ctrl_cb));
    a->preamp_sl = mk_scale(-6, 8, 0, TT_PREAMP, G_CALLBACK(on_ctrl_cb));
    a->drc = mk_combo(drc, 3, 0, TT_DRC, G_CALLBACK(on_ctrl_cb));
    a->drc_thresh = mk_combo(thr, 3, 0, TT_DRC_THRESH, G_CALLBACK(on_ctrl_cb));
    a->no_gate = mk_chk("Disable Hidden Noise Gate / Downward Expander", false, TT_NO_GATE, G_CALLBACK(on_ctrl_cb));
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("HPF (Hz):", TT_HPF), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), a->hpf_ed, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("LPF:", TT_LPF), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), a->lpf, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("EQ:", TT_EQ), 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), a->eq, 5, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("Bass (dB):", TT_BASS), 0, 1, 1, 1); gtk_grid_attach(GTK_GRID(g1), a->bass_sl, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("Mid (dB):", TT_MID), 2, 1, 1, 1);   gtk_grid_attach(GTK_GRID(g1), a->mid_sl, 3, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("Air (dB):", TT_AIR), 4, 1, 1, 1);   gtk_grid_attach(GTK_GRID(g1), a->treb_sl, 5, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("Hardware SLEQ:", TT_SLEQ), 0, 2, 1, 1); gtk_grid_attach(GTK_GRID(g1), a->sleq, 1, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("Preamp (dB):", TT_PREAMP), 3, 2, 1, 1); gtk_grid_attach(GTK_GRID(g1), a->preamp_sl, 4, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("Dynamics (DRC):", TT_DRC), 0, 3, 1, 1); gtk_grid_attach(GTK_GRID(g1), a->drc, 1, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(g1), mk_lbl("DRC Ceiling:", TT_DRC_THRESH), 3, 3, 1, 1); gtk_grid_attach(GTK_GRID(g1), a->drc_thresh, 4, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(g1), a->no_gate, 0, 4, 6, 1);

    GtkWidget *g2 = new_grid();
    static const char *rgbm[] = {"Solid Color", "Rainbow (Stock)", "Breathing"};
    static const char *rgbc[] = {"White (Stock)", "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Purple"};
    static const char *tone[] = {"Stock (Muted in V1.0.6)", "Enable All Prompts (TX)", "Low-Battery Alert Only (TX)"};
    static const char *slp[]  = {"Stock (20 min)", "Never Auto-Sleep", "60 min", "5 min"};
    static const char *bat[]  = {"Stock (3.46V)", "Late (3.40V)", "Early (3.58V)"};
    static const char *rfb[]  = {"Stock (Safe - 2 RF + 3 PCM)", "Low Latency (Tight - 1 RF + 2 PCM)", "Minimum (Experimental - 1 RF + 1 PCM)"};
    a->rgb_off = mk_chk("Boot RGB Off", false, TT_RGB_OFF, G_CALLBACK(on_ctrl_cb));
    a->rgb_br_sl = mk_scale(0, 100, 40, TT_RGB_BR, G_CALLBACK(on_ctrl_cb));
    a->rgb_mode = mk_combo(rgbm, 3, 1, TT_RGB_MODE, G_CALLBACK(on_ctrl_cb));
    a->rgb_col = mk_combo(rgbc, 8, 0, TT_RGB_COL, G_CALLBACK(on_ctrl_cb));
    a->tone = mk_combo(tone, 3, 0, TT_PROMPTS, G_CALLBACK(on_ctrl_cb));
    a->lock_vc = mk_chk("Lock Voice Changer Off", false, TT_LOCK_VC, G_CALLBACK(on_ctrl_cb));
    a->sleep_cb = mk_combo(slp, 4, 0, TT_SLEEP, G_CALLBACK(on_ctrl_cb));
    a->lowbat = mk_combo(bat, 3, 0, TT_LOWBAT, G_CALLBACK(on_ctrl_cb));
    a->usb_ed = mk_entry("", "DM40 Studio (optional)", 16, TT_USB_NAME);
    a->sn_ed = mk_entry("", "Max 20 chars (optional)", 16, TT_USB_SN);
    a->rf_buf = mk_combo(rfb, 3, 0, TT_RF_BUF, G_CALLBACK(on_ctrl_cb));
    gtk_grid_attach(GTK_GRID(g2), a->rgb_off, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("Bright (%):", TT_RGB_BR), 1, 0, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->rgb_br_sl, 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(g2), a->rgb_mode, 3, 0, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->rgb_col, 4, 0, 2, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("Voice Prompts:", TT_PROMPTS), 0, 1, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->tone, 1, 1, 2, 1);
    gtk_grid_attach(GTK_GRID(g2), a->lock_vc, 3, 1, 3, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("Auto-Sleep (TX):", TT_SLEEP), 0, 2, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->sleep_cb, 1, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("Low-Bat Alert:", TT_LOWBAT), 3, 2, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->lowbat, 4, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("USB Name:", TT_USB_NAME), 0, 3, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->usb_ed, 1, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("USB Serial:", TT_USB_SN), 3, 3, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->sn_ed, 4, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("Wireless Buffer:", TT_RF_BUF), 0, 4, 1, 1); gtk_grid_attach(GTK_GRID(g2), a->rf_buf, 1, 4, 3, 1);
    gtk_grid_attach(GTK_GRID(g2), mk_lbl("(TX & RX; may click if RF weak)", TT_RF_BUF), 4, 4, 2, 1);

    GtkWidget *tl0 = mk_lbl("Audio & Gain", TT_TAB_AUDIO);
    GtkWidget *tl1 = mk_lbl("EQ, SLEQ & Dynamics", TT_TAB_EQ);
    GtkWidget *tl2 = mk_lbl("Lighting, Prompts & System", TT_TAB_SYS);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->notebook), g0, tl0);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->notebook), g1, tl1);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->notebook), g2, tl2);
}

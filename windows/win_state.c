#include "win_app.h"
#include <stdio.h>
#include <stdlib.h>

static int sl_pos(HWND h) { return (int)SendMessageW(h, TBM_GETPOS, 0, 0); }
static int cb_sel(HWND h) { int i = (int)SendMessageW(h, CB_GETCURSEL, 0, 0); return i < 0 ? 0 : i; }
static bool chk_on(HWND h) { return SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }
static int ed_int(HWND h, int def) { wchar_t w[32]; GetWindowTextW(h, w, 32); return w[0] ? _wtoi(w) : def; }
static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void win_refresh_slider_labels(WinApp *a) {
    wchar_t w[32];
    _snwprintf(w, 32, L"%d%%", sl_pos(a->denoise_sl)); SetWindowTextW(a->denoise_lbl, w);
    _snwprintf(w, 32, L"%d%%", sl_pos(a->knob_sl));    SetWindowTextW(a->knob_lbl, w);
    _snwprintf(w, 32, L"%+d dB", sl_pos(a->dig_sl));   if (!sl_pos(a->dig_sl)) wcscpy(w, L"0 dB"); SetWindowTextW(a->dig_lbl, w);
    _snwprintf(w, 32, L"%+d dB", sl_pos(a->bass_sl));  if (!sl_pos(a->bass_sl)) wcscpy(w, L"0 dB"); SetWindowTextW(a->bass_lbl, w);
    _snwprintf(w, 32, L"%+d dB", sl_pos(a->mid_sl));   if (!sl_pos(a->mid_sl)) wcscpy(w, L"0 dB"); SetWindowTextW(a->mid_lbl, w);
    _snwprintf(w, 32, L"%+d dB", sl_pos(a->treb_sl));  if (!sl_pos(a->treb_sl)) wcscpy(w, L"0 dB"); SetWindowTextW(a->treb_lbl, w);
    _snwprintf(w, 32, L"%+d dB", sl_pos(a->preamp_sl));if (!sl_pos(a->preamp_sl)) wcscpy(w, L"0 dB"); SetWindowTextW(a->preamp_lbl, w);
    _snwprintf(w, 32, L"%d%%", sl_pos(a->rgb_br_sl));  SetWindowTextW(a->rgb_br_lbl, w);
}

void win_sync_bypass(WinApp *a) {
    if (!a->fw_ready || a->busy) return;
    BOOL on = !chk_on(a->bypass_dsp);
    HWND ctrls[] = { a->denoise, a->denoise_sl, a->hpf_ed, a->lpf, a->eq, a->bass_sl,
                     a->mid_sl, a->treb_sl, a->sleq, a->preamp_sl, a->drc, a->drc_thresh, a->no_gate };
    for (size_t i = 0; i < sizeof(ctrls) / sizeof(ctrls[0]); i++) EnableWindow(ctrls[i], on);
}

void win_on_preset_ctrl(WinApp *a) {
    bool has = chk_on(a->bypass_dsp) || cb_sel(a->lpf) > 0 || cb_sel(a->eq) > 0 || cb_sel(a->drc) > 0 ||
               sl_pos(a->denoise_sl) != 40 || sl_pos(a->bass_sl) != 0 || sl_pos(a->mid_sl) != 0 ||
               sl_pos(a->treb_sl) != 0 || sl_pos(a->rgb_br_sl) != 40 || cb_sel(a->rgb_mode) != 1 ||
               cb_sel(a->rgb_col) > 0 || chk_on(a->mic_mute) || chk_on(a->sidetone_off) ||
               chk_on(a->no_gate) || chk_on(a->rgb_off) || chk_on(a->lock_vc) || ed_int(a->hpf_ed, 20) > 20;
    if (has) SendMessageW(a->nvram, BM_SETCHECK, BST_CHECKED, 0);
    win_sync_bypass(a);
}

void win_set_mod_enabled(WinApp *a, bool en) {
    HWND all[] = {
        a->denoise, a->denoise_sl, a->knob_sl, a->dig_sl, a->hp_max, a->mic_ed, a->hp_ed,
        a->mic_mute, a->sidetone_off, a->bypass_dsp, a->hpf_ed, a->lpf, a->eq, a->bass_sl,
        a->mid_sl, a->treb_sl, a->sleq, a->preamp_sl, a->drc, a->drc_thresh, a->no_gate,
        a->rgb_off, a->rgb_br_sl, a->rgb_mode, a->rgb_col, a->tone, a->lock_vc, a->sleep_cb,
        a->lowbat, a->usb_ed, a->sn_ed, a->rf_buf, a->nvram, a->rx_sync, a->reset_btn
    };
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) EnableWindow(all[i], en ? TRUE : FALSE);
    if (en) win_sync_bypass(a);
}

void win_reset_options(WinApp *a) {
    HWND cbs[] = { a->denoise, a->hp_max, a->lpf, a->eq, a->sleq, a->drc, a->drc_thresh,
                   a->rgb_mode, a->rgb_col, a->tone, a->sleep_cb, a->lowbat, a->rf_buf };
    for (size_t i = 0; i < sizeof(cbs) / sizeof(cbs[0]); i++) SendMessageW(cbs[i], CB_SETCURSEL, 0, 0);
    SendMessageW(a->rgb_mode, CB_SETCURSEL, 1, 0);
    SendMessageW(a->denoise_sl, TBM_SETPOS, TRUE, 40); SendMessageW(a->knob_sl, TBM_SETPOS, TRUE, 100);
    SendMessageW(a->dig_sl, TBM_SETPOS, TRUE, 0);      SendMessageW(a->bass_sl, TBM_SETPOS, TRUE, 0);
    SendMessageW(a->mid_sl, TBM_SETPOS, TRUE, 0);      SendMessageW(a->treb_sl, TBM_SETPOS, TRUE, 0);
    SendMessageW(a->preamp_sl, TBM_SETPOS, TRUE, 0);   SendMessageW(a->rgb_br_sl, TBM_SETPOS, TRUE, 40);
    SetWindowTextW(a->mic_ed, L"87"); SetWindowTextW(a->hp_ed, L"87"); SetWindowTextW(a->hpf_ed, L"20");
    SetWindowTextW(a->usb_ed, L"");   SetWindowTextW(a->sn_ed, L"");
    HWND chks[] = { a->bypass_dsp, a->mic_mute, a->sidetone_off, a->no_gate, a->rgb_off, a->lock_vc, a->nvram };
    for (size_t i = 0; i < sizeof(chks) / sizeof(chks[0]); i++) SendMessageW(chks[i], BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(a->rx_sync, BM_SETCHECK, BST_CHECKED, 0);
    win_sync_bypass(a);
    win_refresh_slider_labels(a);
}

dm40_mod_opts_t win_read_options(WinApp *a) {
    static const int lpf_map[5] = {20000, 16000, 14000, 12000, 10000};
    static const int rgb_hw[8] = {0, 3, 4, 5, 7, 1, 2, 6};
    dm40_mod_opts_t o; dm40_mod_opts_default(&o);
    o.bypass_all_dsp = chk_on(a->bypass_dsp);
    o.denoise = (dm40_denoise_mode_t)cb_sel(a->denoise);
    o.denoise_strength = clamp_i(sl_pos(a->denoise_sl), 0, 100);
    o.knob_gain_pct = clamp_i(sl_pos(a->knob_sl), 50, 130);
    o.digital_gain_db = clamp_i(sl_pos(a->dig_sl), -12, 12);
    o.hp_max = (dm40_hp_max_t)cb_sel(a->hp_max);
    o.boot_mic_gain = clamp_i(ed_int(a->mic_ed, 87), 0, 100);
    o.boot_hp_vol = clamp_i(ed_int(a->hp_ed, 87), 0, 100);
    o.boot_mic_mute = chk_on(a->mic_mute);
    o.boot_sidetone_off = chk_on(a->sidetone_off);
    o.ignore_nvram_preset = chk_on(a->nvram);
    o.hpf_hz = clamp_i(ed_int(a->hpf_ed, 20), 20, 300);
    o.lpf_hz = lpf_map[clamp_i(cb_sel(a->lpf), 0, 4)];
    o.eq = (dm40_eq_preset_t)cb_sel(a->eq);
    o.bass_db = clamp_i(sl_pos(a->bass_sl), -12, 12);
    o.mid_db = clamp_i(sl_pos(a->mid_sl), -12, 12);
    o.treble_db = clamp_i(sl_pos(a->treb_sl), -12, 12);
    o.sleq_mode = (dm40_sleq_mode_t)cb_sel(a->sleq);
    o.sleq_preamp_offset_db = clamp_i(sl_pos(a->preamp_sl), -6, 8);
    o.drc = (dm40_drc_mode_t)cb_sel(a->drc);
    o.drc_thresh = (dm40_drc_thresh_t)cb_sel(a->drc_thresh);
    o.disable_gate = chk_on(a->no_gate);
    o.rgb_off = chk_on(a->rgb_off);
    o.rgb_brightness = clamp_i(sl_pos(a->rgb_br_sl), 0, 100);
    o.rgb_mode = cb_sel(a->rgb_mode);
    o.rgb_color = rgb_hw[clamp_i(cb_sel(a->rgb_col), 0, 7)];
    o.tone_mode = (dm40_tone_mode_t)cb_sel(a->tone);
    o.lock_voice_changer = chk_on(a->lock_vc);
    o.sleep_mode = (dm40_sleep_mode_t)cb_sel(a->sleep_cb);
    o.lowbat_mode = (dm40_lowbat_mode_t)cb_sel(a->lowbat);
    o.rf_buf = (dm40_rf_buf_t)cb_sel(a->rf_buf);
    o.apply_dsp_to_rx = chk_on(a->rx_sync);
    wchar_t wu[32], ws[32]; GetWindowTextW(a->usb_ed, wu, 32); GetWindowTextW(a->sn_ed, ws, 32);
    win_to_utf8(wu, o.usb_name, sizeof(o.usb_name));
    win_to_utf8(ws, o.usb_serial, sizeof(o.usb_serial));
    return o;
}

void win_save_settings(WinApp *a) {
    HKEY k = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\MicModUtility", 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    dm40_mod_opts_t o = win_read_options(a);
    RegSetValueExW(k, L"Opts", 0, REG_BINARY, (const BYTE *)&o, sizeof(o));
    RegCloseKey(k);
}

void win_load_settings(WinApp *a) {
    HKEY k = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\MicModUtility", 0, KEY_READ, &k) != ERROR_SUCCESS) return;
    dm40_mod_opts_t o; DWORD sz = sizeof(o);
    if (RegQueryValueExW(k, L"Opts", NULL, NULL, (LPBYTE)&o, &sz) == ERROR_SUCCESS && sz == sizeof(o)) {
        static const int lpf_map[5] = {20000, 16000, 14000, 12000, 10000};
        static const int rev_col[8] = {0, 5, 6, 1, 2, 3, 7, 4};
        int li = 0; for (int i = 0; i < 5; i++) if (lpf_map[i] == o.lpf_hz) li = i;
        SendMessageW(a->denoise, CB_SETCURSEL, o.denoise, 0); SendMessageW(a->hp_max, CB_SETCURSEL, o.hp_max, 0);
        SendMessageW(a->lpf, CB_SETCURSEL, li, 0); SendMessageW(a->eq, CB_SETCURSEL, o.eq, 0);
        SendMessageW(a->sleq, CB_SETCURSEL, o.sleq_mode, 0); SendMessageW(a->drc, CB_SETCURSEL, o.drc, 0);
        SendMessageW(a->drc_thresh, CB_SETCURSEL, o.drc_thresh, 0); SendMessageW(a->rgb_mode, CB_SETCURSEL, o.rgb_mode, 0);
        SendMessageW(a->rgb_col, CB_SETCURSEL, rev_col[o.rgb_color & 7], 0); SendMessageW(a->tone, CB_SETCURSEL, o.tone_mode, 0);
        SendMessageW(a->sleep_cb, CB_SETCURSEL, o.sleep_mode, 0); SendMessageW(a->lowbat, CB_SETCURSEL, o.lowbat_mode, 0);
        SendMessageW(a->rf_buf, CB_SETCURSEL, o.rf_buf, 0);
        SendMessageW(a->denoise_sl, TBM_SETPOS, TRUE, o.denoise_strength); SendMessageW(a->knob_sl, TBM_SETPOS, TRUE, o.knob_gain_pct);
        SendMessageW(a->dig_sl, TBM_SETPOS, TRUE, o.digital_gain_db); SendMessageW(a->bass_sl, TBM_SETPOS, TRUE, o.bass_db);
        SendMessageW(a->mid_sl, TBM_SETPOS, TRUE, o.mid_db); SendMessageW(a->treb_sl, TBM_SETPOS, TRUE, o.treble_db);
        SendMessageW(a->preamp_sl, TBM_SETPOS, TRUE, o.sleq_preamp_offset_db); SendMessageW(a->rgb_br_sl, TBM_SETPOS, TRUE, o.rgb_brightness);
        wchar_t w[32];
        _snwprintf(w, 32, L"%d", o.boot_mic_gain); SetWindowTextW(a->mic_ed, w);
        _snwprintf(w, 32, L"%d", o.boot_hp_vol);   SetWindowTextW(a->hp_ed, w);
        _snwprintf(w, 32, L"%d", o.hpf_hz);        SetWindowTextW(a->hpf_ed, w);
        win_to_wide(o.usb_name, w, 32); SetWindowTextW(a->usb_ed, w);
        win_to_wide(o.usb_serial, w, 32); SetWindowTextW(a->sn_ed, w);
        SendMessageW(a->bypass_dsp, BM_SETCHECK, o.bypass_all_dsp ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(a->mic_mute, BM_SETCHECK, o.boot_mic_mute ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(a->sidetone_off, BM_SETCHECK, o.boot_sidetone_off ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(a->no_gate, BM_SETCHECK, o.disable_gate ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(a->rgb_off, BM_SETCHECK, o.rgb_off ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(a->lock_vc, BM_SETCHECK, o.lock_voice_changer ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(a->nvram, BM_SETCHECK, o.ignore_nvram_preset ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(a->rx_sync, BM_SETCHECK, o.apply_dsp_to_rx ? BST_CHECKED : BST_UNCHECKED, 0);
        win_refresh_slider_labels(a);
    }
    RegCloseKey(k);
}

#include "win_app.h"
#include "tooltips_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void win_add_tip(HWND ctrl, const char *utf8_tip) {
    if (!g_app.tip || !ctrl || !utf8_tip || !utf8_tip[0]) return;
    wchar_t w[2048]; win_to_wide(utf8_tip, w, 2048);
    TOOLINFOW ti = { .cbSize = sizeof(ti), .uFlags = TTF_IDISHWND | TTF_SUBCLASS,
                     .hwnd = GetParent(ctrl), .uId = (UINT_PTR)ctrl, .lpszText = w };
    SendMessageW(g_app.tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
}

static HWND mk_lbl(HWND p, const char *t, int x, int y, int w, int h, const char *tip) {
    wchar_t wt[256]; win_to_wide(t, wt, 256);
    HWND hw = CreateWindowW(L"STATIC", wt, WS_CHILD | WS_VISIBLE | SS_NOTIFY, x, y, w, h, p, NULL, NULL, NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    if (tip) win_add_tip(hw, tip);
    return hw;
}

static HWND mk_combo(HWND p, int id, int x, int y, int w, const char *const *items, int cnt, int sel, const char *tip) {
    HWND hw = CreateWindowW(L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                            x, y, w, 160, p, (HMENU)(UINT_PTR)id, NULL, NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    for (int i = 0; i < cnt; i++) { wchar_t wi[128]; win_to_wide(items[i], wi, 128); SendMessageW(hw, CB_ADDSTRING, 0, (LPARAM)wi); }
    SendMessageW(hw, CB_SETCURSEL, sel, 0);
    win_add_tip(hw, tip);
    return hw;
}

static HWND mk_slider(HWND p, int id, int x, int y, int w, int lo, int hi, int val, const char *tip) {
    HWND hw = CreateWindowW(TRACKBAR_CLASSW, NULL, WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                            x, y, w, 22, p, (HMENU)(UINT_PTR)id, NULL, NULL);
    SendMessageW(hw, TBM_SETRANGE, TRUE, MAKELPARAM(lo, hi));
    SendMessageW(hw, TBM_SETPOS, TRUE, val);
    win_add_tip(hw, tip);
    return hw;
}

static HWND mk_edit(HWND p, int id, int x, int y, int w, const char *val, const char *tip) {
    wchar_t wv[128]; win_to_wide(val, wv, 128);
    HWND hw = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", wv, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                              x, y, w, 22, p, (HMENU)(UINT_PTR)id, NULL, NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    win_add_tip(hw, tip);
    return hw;
}

static HWND mk_chk(HWND p, int id, int x, int y, int w, const char *title, bool on, const char *tip) {
    wchar_t wt[256]; win_to_wide(title, wt, 256);
    HWND hw = CreateWindowW(L"BUTTON", wt, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                            x, y, w, 20, p, (HMENU)(UINT_PTR)id, NULL, NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    SendMessageW(hw, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    win_add_tip(hw, tip);
    return hw;
}

static LRESULT CALLBACK TabPageProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND || msg == WM_HSCROLL) return SendMessageW(g_app.hwnd, msg, wp, lp);
    if (msg == WM_CTLCOLORSTATIC) {
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)g_app.bg_brush;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void win_build_tabs(WinApp *a, HINSTANCE inst) {
    WNDCLASSW wc = { .lpfnWndProc = TabPageProc, .hInstance = inst, .hbrBackground = a->bg_brush, .lpszClassName = L"MicModTabPage" };
    RegisterClassW(&wc);
    for (int i = 0; i < 3; i++) {
        a->pages[i] = CreateWindowW(L"MicModTabPage", NULL, WS_CHILD | (i == 0 ? WS_VISIBLE : 0),
                                    8, 28, 622, 186, a->tab, NULL, inst, NULL);
    }

    HWND p = a->pages[0];
    static const char *den_items[] = {"Stock (Always On)", "Off When NC Off (Keep Button)", "Always Disabled (Raw Mic)"};
    static const char *hp_items[]  = {"Stock (-1.5 dB)", "Max Boost (0 dBFS / +1.5 dB)", "Safe Cap (-6 dB)"};
    mk_lbl(p, "Denoise (TX):", 8, 14, 88, 18, TT_DENOISE);
    a->denoise = mk_combo(p, IDC_DENOISE, 98, 10, 212, den_items, 3, 0, TT_DENOISE);
    mk_lbl(p, "NC Strength:", 322, 14, 86, 18, TT_NC_STR);
    a->denoise_sl = mk_slider(p, IDC_DENOISE_SL, 410, 12, 128, 0, 100, 40, TT_NC_STR);
    a->denoise_lbl = mk_lbl(p, "40%", 544, 14, 50, 18, TT_NC_STR);
    mk_lbl(p, "Knob Gain Scale:", 8, 48, 108, 18, TT_KNOB);
    a->knob_sl = mk_slider(p, IDC_KNOB_SL, 118, 46, 124, 50, 130, 100, TT_KNOB);
    a->knob_lbl = mk_lbl(p, "100%", 248, 48, 48, 18, TT_KNOB);
    mk_lbl(p, "Digital Boost/Cut:", 304, 48, 112, 18, TT_DIG);
    a->dig_sl = mk_slider(p, IDC_DIG_SL, 418, 46, 120, -12, 12, 0, TT_DIG);
    a->dig_lbl = mk_lbl(p, "0 dB", 544, 48, 52, 18, TT_DIG);
    mk_lbl(p, "Headphone Max:", 8, 84, 108, 18, TT_HP_MAX);
    a->hp_max = mk_combo(p, IDC_HP_MAX, 118, 80, 218, hp_items, 3, 0, TT_HP_MAX);
    mk_lbl(p, "Boot Gain / HP:", 352, 84, 96, 18, TT_BOOT_PAIR);
    a->mic_ed = mk_edit(p, IDC_MIC_ED, 452, 82, 44, "87", TT_BOOT_MIC);
    mk_lbl(p, "/", 500, 84, 10, 18, TT_BOOT_PAIR);
    a->hp_ed = mk_edit(p, IDC_HP_ED, 514, 82, 44, "87", TT_BOOT_HP);
    a->mic_mute = mk_chk(p, IDC_MIC_MUTE, 10, 120, 180, "Mute Mic on Boot", false, TT_MIC_MUTE);
    a->sidetone_off = mk_chk(p, IDC_SIDETONE_OFF, 210, 120, 360, "Disable Direct Sidetone (Monitoring) on Boot", false, TT_SIDETONE);
    a->bypass_dsp = mk_chk(p, IDC_BYPASS_DSP, 10, 150, 595, "Bypass All Built-In Effects (Zero-Latency Raw Mode - Disables Denoise, EQ, Limiter & Comp)", false, TT_BYPASS);

    p = a->pages[1];
    static const char *lpf_items[] = {"Stock (20 kHz)", "16 kHz", "14 kHz", "12 kHz", "10 kHz"};
    static const char *eq_items[]  = {"Stock Curve", "Flat Studio", "Broadcast Voice", "Warm Podcast"};
    static const char *sl_items[]  = {"Stock 14-Band Cal", "Tame Sibilance (-4 dB 7-19k)", "Smooth Top (0 dB 7-19k)", "Bypass All 14 Bands (0 dB)"};
    static const char *drc_items[] = {"Stock (Off)", "Peak Limiter", "Broadcast Compressor"};
    static const char *thr_items[] = {"Stock", "Gentle (+ headroom)", "Tight (- threshold)"};
    mk_lbl(p, "HPF (Hz):", 8, 14, 62, 18, TT_HPF);
    a->hpf_ed = mk_edit(p, IDC_HPF_ED, 72, 12, 50, "20", TT_HPF);
    mk_lbl(p, "LPF:", 134, 14, 32, 18, TT_LPF);
    a->lpf = mk_combo(p, IDC_LPF, 168, 10, 134, lpf_items, 5, 0, TT_LPF);
    mk_lbl(p, "EQ:", 314, 14, 26, 18, TT_EQ);
    a->eq = mk_combo(p, IDC_EQ, 344, 10, 240, eq_items, 4, 0, TT_EQ);
    mk_lbl(p, "Tone:", 8, 48, 40, 18, TT_TONE);
    mk_lbl(p, "Bass", 50, 48, 34, 18, TT_BASS);
    a->bass_sl = mk_slider(p, IDC_BASS_SL, 86, 46, 94, -12, 12, 0, TT_BASS);
    a->bass_lbl = mk_lbl(p, "0 dB", 184, 48, 46, 18, TT_BASS);
    mk_lbl(p, "Mid", 234, 48, 28, 18, TT_MID);
    a->mid_sl = mk_slider(p, IDC_MID_SL, 264, 46, 94, -12, 12, 0, TT_MID);
    a->mid_lbl = mk_lbl(p, "0 dB", 362, 48, 46, 18, TT_MID);
    mk_lbl(p, "Air", 412, 48, 22, 18, TT_AIR);
    a->treb_sl = mk_slider(p, IDC_TREB_SL, 436, 46, 94, -12, 12, 0, TT_AIR);
    a->treb_lbl = mk_lbl(p, "0 dB", 534, 48, 52, 18, TT_AIR);
    mk_lbl(p, "Hardware SLEQ:", 8, 82, 102, 18, TT_SLEQ);
    a->sleq = mk_combo(p, IDC_SLEQ, 112, 78, 232, sl_items, 4, 0, TT_SLEQ);
    mk_lbl(p, "Preamp:", 356, 82, 54, 18, TT_PREAMP);
    a->preamp_sl = mk_slider(p, IDC_PREAMP_SL, 412, 80, 118, -6, 8, 0, TT_PREAMP);
    a->preamp_lbl = mk_lbl(p, "0 dB", 534, 82, 54, 18, TT_PREAMP);
    mk_lbl(p, "Dynamics (DRC):", 8, 116, 102, 18, TT_DRC);
    a->drc = mk_combo(p, IDC_DRC, 112, 112, 186, drc_items, 3, 0, TT_DRC);
    mk_lbl(p, "DRC Ceiling:", 310, 116, 84, 18, TT_DRC_THRESH);
    a->drc_thresh = mk_combo(p, IDC_DRC_THRESH, 396, 112, 188, thr_items, 3, 0, TT_DRC_THRESH);
    a->no_gate = mk_chk(p, IDC_NO_GATE, 10, 150, 390, "Disable Hidden Noise Gate / Downward Expander", false, TT_NO_GATE);

    p = a->pages[2];
    static const char *rgbm_items[] = {"Solid Color", "Rainbow (Stock)", "Breathing"};
    static const char *rgbc_items[] = {"White (Stock)", "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Purple"};
    static const char *tone_items[] = {"Stock (Muted in V1.0.6)", "Enable All Prompts (TX)", "Low-Battery Alert Only (TX)"};
    static const char *slp_items[]  = {"Stock (20 min)", "Never Auto-Sleep", "60 min", "5 min"};
    static const char *bat_items[]  = {"Stock (3.46V)", "Late (3.40V)", "Early (3.58V)"};
    static const char *rf_items[]   = {"Stock (Safe - 2 RF + 3 PCM)", "Low Latency (Tight - 1 RF + 2 PCM)", "Minimum (Experimental - 1 RF + 1 PCM)"};
    a->rgb_off = mk_chk(p, IDC_RGB_OFF, 10, 14, 108, "Boot RGB Off", false, TT_RGB_OFF);
    mk_lbl(p, "Bright:", 122, 14, 46, 18, TT_RGB_BR);
    a->rgb_br_sl = mk_slider(p, IDC_RGB_BR_SL, 170, 12, 86, 0, 100, 40, TT_RGB_BR);
    a->rgb_br_lbl = mk_lbl(p, "40%", 260, 14, 38, 18, TT_RGB_BR);
    a->rgb_mode = mk_combo(p, IDC_RGB_MODE, 302, 10, 134, rgbm_items, 3, 1, TT_RGB_MODE);
    a->rgb_col = mk_combo(p, IDC_RGB_COL, 442, 10, 142, rgbc_items, 8, 0, TT_RGB_COL);
    mk_lbl(p, "Voice Prompts:", 8, 50, 96, 18, TT_PROMPTS);
    a->tone = mk_combo(p, IDC_TONE, 106, 46, 250, tone_items, 3, 0, TT_PROMPTS);
    a->lock_vc = mk_chk(p, IDC_LOCK_VC, 374, 48, 210, "Lock Voice Changer Off", false, TT_LOCK_VC);
    mk_lbl(p, "Auto-Sleep (TX):", 8, 86, 106, 18, TT_SLEEP);
    a->sleep_cb = mk_combo(p, IDC_SLEEP, 116, 82, 166, slp_items, 4, 0, TT_SLEEP);
    mk_lbl(p, "Low-Bat Alert:", 294, 86, 92, 18, TT_LOWBAT);
    a->lowbat = mk_combo(p, IDC_LOWBAT, 388, 82, 196, bat_items, 3, 0, TT_LOWBAT);
    mk_lbl(p, "USB Name:", 8, 122, 74, 18, TT_USB_NAME);
    a->usb_ed = mk_edit(p, IDC_USB_ED, 84, 120, 192, "", TT_USB_NAME);
    mk_lbl(p, "USB Serial:", 288, 122, 76, 18, TT_USB_SN);
    a->sn_ed = mk_edit(p, IDC_SN_ED, 366, 120, 218, "", TT_USB_SN);
    mk_lbl(p, "Wireless Buffer:", 8, 154, 106, 18, TT_RF_BUF);
    a->rf_buf = mk_combo(p, IDC_RF_BUF, 116, 150, 270, rf_items, 3, 0, TT_RF_BUF);
    mk_lbl(p, "(TX & RX; may click if RF weak)", 392, 154, 210, 18, TT_RF_BUF);
}

void win_show_tab(WinApp *a, int idx) {
    for (int i = 0; i < 3; i++) ShowWindow(a->pages[i], (i == idx) ? SW_SHOW : SW_HIDE);
}

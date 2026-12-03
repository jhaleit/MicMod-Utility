#include "win_app.h"
#include "tooltips_data.h"
#include <stdio.h>
#include <stdlib.h>

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND) { win_handle_command(LOWORD(wp), HIWORD(wp)); return 0; }
    if (msg == WM_HSCROLL) { win_refresh_slider_labels(&g_app); win_on_preset_ctrl(&g_app); return 0; }
    if (msg == WM_TIMER && wp == 1) { win_trigger_poll(); return 0; }
    if (msg == WM_NOTIFY) {
        LPNMHDR nm = (LPNMHDR)lp;
        if (nm->idFrom == IDC_TAB && nm->code == TCN_SELCHANGE) { win_show_tab(&g_app, TabCtrl_GetCurSel(g_app.tab)); return 0; }
        if (nm->code == TTN_GETDISPINFOW) {
            LPNMTTDISPINFOW di = (LPNMTTDISPINFOW)lp;
            static wchar_t tab_tip[512];
            const char *ts[3] = {TT_TAB_AUDIO, TT_TAB_EQ, TT_TAB_SYS};
            if (di->hdr.idFrom < 3) { win_to_wide(ts[di->hdr.idFrom], tab_tip, 512); di->lpszText = tab_tip; }
            return 0;
        }
    }
    if (msg == WM_CTLCOLORSTATIC) { SetBkMode((HDC)wp, TRANSPARENT); return (LRESULT)g_app.bg_brush; }
    if (msg == WM_APP_PROGRESS) {
        char *s = (char *)lp; SendMessageW(g_app.prog_bar, PBM_SETPOS, wp, 0);
        wchar_t ws[256]; win_to_wide(s, ws, 256); SetWindowTextW(g_app.prog_lbl, ws); free(s); return 0;
    }
    if (msg == WM_APP_LOG) { char *s = (char *)lp; win_append_log(s); free(s); return 0; }
    if (msg == WM_APP_STATUS) {
        dm40_device_status_t *st = (dm40_device_status_t *)lp;
        if (!g_app.busy && g_app.fw_ready) {
            g_app.last_status = *st;
            char txt[256] = "No DM40 Pro device detected over USB-C";
            if (st->scsi_found) snprintf(txt, sizeof(txt), "Bootloader mode: %s (ready)", st->scsi_info);
            else if (st->tx_found && st->rx_found) snprintf(txt, sizeof(txt), "Both connected: Mic (TX, 0x%04X) + Wireless Adapter (RX, 0x%04X)", st->tx_pid, st->rx_pid);
            else if (st->tx_found || st->rx_found) snprintf(txt, sizeof(txt), "Connected: %s (0x%04X)", st->tx_found ? "Microphone TX" : "Wireless Adapter RX", st->tx_found ? st->tx_pid : st->rx_pid);
            wchar_t wt[256]; win_to_wide(txt, wt, 256); SetWindowTextW(g_app.dev_lbl, wt);
        }
        free(st); return 0;
    }
    if (msg == WM_APP_DONE) { win_handle_done(hwnd, lp); return 0; }
    if (msg == WM_CLOSE) {
        if (g_app.busy) { MessageBoxW(hwnd, L"Wait until the current operation completes.", L"Operation in Progress", MB_OK | MB_ICONINFORMATION); return 0; }
        win_save_settings(&g_app); DestroyWindow(hwnd); return 0;
    }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND mk_btn(HWND p, int id, const char *t, int x, int y, int w, int h, const char *tip) {
    wchar_t wt[128]; win_to_wide(t, wt, 128);
    HWND hw = CreateWindowW(L"BUTTON", wt, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, x, y, w, h, p, (HMENU)(UINT_PTR)id, NULL, NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    win_add_tip(hw, tip);
    return hw;
}

bool win_create_main_window(HINSTANCE inst, int nShow) {
    g_app.bg_brush = GetSysColorBrush(COLOR_WINDOW);
    g_app.font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_app.bold_font = CreateFontW(-17, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_app.mono_font = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    WNDCLASSW wc = { .lpfnWndProc = MainWndProc, .hInstance = inst, .hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512)),
                     .hbrBackground = g_app.bg_brush, .lpszClassName = L"MicModUtilityMain" };
    RegisterClassW(&wc);
    RECT rc = {0, 0, 680, 748};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);
    HWND hwnd = CreateWindowW(L"MicModUtilityMain", L"MicMod Utility - Unofficial Patcher for DM40 Pro", style,
                              CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, inst, NULL);
    if (!hwnd) return false;
    g_app.hwnd = hwnd;
    g_app.tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                0, 0, 0, 0, hwnd, NULL, inst, NULL);
    SendMessageW(g_app.tip, TTM_SETMAXTIPWIDTH, 0, 440);
    SendMessageW(g_app.tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);

    HWND hdr = CreateWindowW(L"STATIC", L"MicMod Utility", WS_CHILD | WS_VISIBLE, 20, 14, 640, 24, hwnd, NULL, inst, NULL);
    SendMessageW(hdr, WM_SETFONT, (WPARAM)g_app.bold_font, TRUE);
    HWND sub = CreateWindowW(L"STATIC", L"Unofficial firmware customizer for DM40 Pro - DSP, 14-Band SLEQ, Filters, RGB & USB", WS_CHILD | WS_VISIBLE, 20, 40, 640, 18, hwnd, NULL, inst, NULL);
    SendMessageW(sub, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    g_app.dev_lbl = CreateWindowW(L"STATIC", L"Scanning USB devices...", WS_CHILD | WS_VISIBLE | WS_BORDER | SS_CENTERIMAGE, 20, 66, 540, 28, hwnd, NULL, inst, NULL);
    SendMessageW(g_app.dev_lbl, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    g_app.refresh_btn = mk_btn(hwnd, IDC_REFRESH, "Refresh", 568, 66, 92, 28, TT_BTN_REFRESH);

    g_app.tab = CreateWindowW(WC_TABCONTROLW, NULL, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_TOOLTIPS, 20, 104, 640, 222, hwnd, (HMENU)IDC_TAB, inst, NULL);
    SendMessageW(g_app.tab, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    const wchar_t *tnames[3] = {L"Audio & Gain", L"EQ, SLEQ & Dynamics", L"Lighting, Prompts & System"};
    for (int i = 0; i < 3; i++) { TCITEMW ti = { .mask = TCIF_TEXT, .pszText = (LPWSTR)tnames[i] }; TabCtrl_InsertItem(g_app.tab, i, &ti); }
    win_build_tabs(&g_app, inst);

    g_app.nvram = CreateWindowW(L"BUTTON", L"Override NVRAM on boot", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 334, 185, 20, hwnd, (HMENU)IDC_NVRAM, inst, NULL);
    g_app.rx_sync = CreateWindowW(L"BUTTON", L"Apply DSP/Prompts to RX", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 220, 334, 210, 20, hwnd, (HMENU)IDC_RX_SYNC, inst, NULL);
    SendMessageW(g_app.nvram, WM_SETFONT, (WPARAM)g_app.font, TRUE); SendMessageW(g_app.rx_sync, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    SendMessageW(g_app.rx_sync, BM_SETCHECK, BST_CHECKED, 0);
    g_app.reset_btn = mk_btn(hwnd, IDC_RESET, "Reset All Options", 500, 330, 156, 26, TT_RESET);
    win_add_tip(g_app.nvram, TT_NVRAM); win_add_tip(g_app.rx_sync, TT_RX_SYNC);

    g_app.act_btns[0] = mk_btn(hwnd, IDC_BTN_BACKUP,  "Backup Current",          20,  366, 206, 32, TT_BTN_BACKUP);
    g_app.act_btns[1] = mk_btn(hwnd, IDC_BTN_FLASH,   "Modify & Flash Firmware", 237, 366, 206, 32, TT_BTN_FLASH);
    g_app.act_btns[2] = mk_btn(hwnd, IDC_BTN_RESTORE, "Restore Stock...",        454, 366, 206, 32, TT_BTN_RESTORE);
    g_app.act_btns[3] = mk_btn(hwnd, IDC_BTN_EXPORT,  "Export Modified .up...",  20,  404, 206, 30, TT_BTN_EXPORT);
    g_app.act_btns[4] = mk_btn(hwnd, IDC_BTN_CUSTOM,  "Flash Custom .up...",     237, 404, 206, 30, TT_BTN_CUSTOM);
    g_app.act_btns[5] = mk_btn(hwnd, IDC_BTN_BACKUPS, "Open Backups Folder",     454, 404, 206, 30, TT_BTN_BACKUPS);

    g_app.fw_link = mk_btn(hwnd, IDC_FW_LINK, "Firmware Link: " DM40_OFFICIAL_FW_URL, 20, 366, 640, 24, TT_FW_LINK);
    g_app.fw_dl   = mk_btn(hwnd, IDC_FW_DL,   "Download Firmware",                    115, 398, 215, 32, TT_FW_DOWNLOAD);
    g_app.fw_sel  = mk_btn(hwnd, IDC_FW_SELECT,"Select Firmware ZIP...",              350, 398, 215, 32, TT_FW_SELECT);

    g_app.prog_bar = CreateWindowW(PROGRESS_CLASSW, NULL, WS_CHILD | WS_VISIBLE, 20, 446, 640, 16, hwnd, NULL, inst, NULL);
    SendMessageW(g_app.prog_bar, PBM_SETRANGE, 0, MAKELPARAM(0, 1000));
    g_app.prog_lbl = CreateWindowW(L"STATIC", L"Ready", WS_CHILD | WS_VISIBLE, 20, 468, 640, 18, hwnd, NULL, inst, NULL);
    SendMessageW(g_app.prog_lbl, WM_SETFONT, (WPARAM)g_app.font, TRUE);
    g_app.log_ed = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                   20, 492, 640, 236, hwnd, NULL, inst, NULL);
    SendMessageW(g_app.log_ed, WM_SETFONT, (WPARAM)g_app.mono_font, TRUE);

    win_load_settings(&g_app);
    char fw[MAX_PATH]; win_firmware_dir(fw, sizeof(fw));
    g_app.fw_ready = dm40_has_valid_firmware(fw);
    win_apply_app_state();
    if (g_app.fw_ready) { win_append_log("Ready. Connect DM40 Pro Mic (TX) or Receiver (RX) via USB-C."); win_trigger_poll(); }
    else { SetWindowTextW(g_app.dev_lbl, L"Firmware required - download or select official ZIP below to enable app"); win_append_log("Official firmware not found in Documents\\DM40 Pro Firmware."); }
    SetTimer(hwnd, 1, 2000, NULL);
    ShowWindow(hwnd, nShow); UpdateWindow(hwnd);
    return true;
}

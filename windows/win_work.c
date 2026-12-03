#include "win_app.h"
#include "tooltips_data.h"
#include <process.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { bool ok; char title[64]; char body[512]; bool is_fw_install; } WorkDone;
typedef struct { int op; dm40_role_t role; char path[MAX_PATH]; char path2[MAX_PATH]; dm40_mod_opts_t opts; } WorkReq;

static void post_prog(double frac, const char *s, void *ctx) {
    (void)ctx;
    PostMessageW(g_app.hwnd, WM_APP_PROGRESS, (WPARAM)(int)(frac * 1000.0), (LPARAM)_strdup(s ? s : ""));
}
static void post_log(const char *s, void *ctx) {
    (void)ctx;
    PostMessageW(g_app.hwnd, WM_APP_LOG, 0, (LPARAM)_strdup(s ? s : ""));
}

void win_append_log(const char *u8) {
    wchar_t w[1024]; win_to_wide(u8, w, 1020); wcscat(w, L"\r\n");
    int len = GetWindowTextLengthW(g_app.log_ed);
    SendMessageW(g_app.log_ed, EM_SETSEL, len, len);
    SendMessageW(g_app.log_ed, EM_REPLACESEL, FALSE, (LPARAM)w);
}

void win_apply_app_state(void) {
    bool active = g_app.fw_ready && !g_app.busy;
    EnableWindow(g_app.refresh_btn, active);
    win_set_mod_enabled(&g_app, active);
    for (int i = 0; i < 6; i++) {
        EnableWindow(g_app.act_btns[i], active);
        ShowWindow(g_app.act_btns[i], g_app.fw_ready ? SW_SHOW : SW_HIDE);
    }
    ShowWindow(g_app.fw_link, g_app.fw_ready ? SW_HIDE : SW_SHOW);
    ShowWindow(g_app.fw_dl,   g_app.fw_ready ? SW_HIDE : SW_SHOW);
    ShowWindow(g_app.fw_sel,  g_app.fw_ready ? SW_HIDE : SW_SHOW);
    EnableWindow(g_app.fw_dl, !g_app.busy);
    EnableWindow(g_app.fw_sel, !g_app.busy);
}

static unsigned __stdcall poll_thread(void *p) {
    (void)p;
    dm40_device_status_t *st = calloc(1, sizeof(*st));
    if (st) { dm40_probe_status(st); PostMessageW(g_app.hwnd, WM_APP_STATUS, 0, (LPARAM)st); }
    return 0;
}

void win_trigger_poll(void) {
    if (g_app.busy || !g_app.fw_ready) return;
    uintptr_t h = _beginthreadex(NULL, 0, poll_thread, NULL, 0, NULL);
    if (h) CloseHandle((HANDLE)h);
}

static unsigned __stdcall work_thread(void *p) {
    WorkReq *req = (WorkReq *)p;
    WorkDone *done = calloc(1, sizeof(*done));
    char fw[MAX_PATH], bk[MAX_PATH], rst[MAX_PATH], err[256] = "";
    win_firmware_dir(fw, sizeof(fw)); win_backups_dir(bk, sizeof(bk));
    snprintf(rst, sizeof(rst), "%s\\%s", fw, DM40_RST_FILE);
    if (req->op == 1) {
        char od[MAX_PATH] = "";
        done->ok = dm40_backup_device(req->role, fw, bk, rst, post_prog, post_log, NULL, od, sizeof(od), err, sizeof(err));
        snprintf(done->title, sizeof(done->title), "%s", done->ok ? "Backup Complete" : "Backup Failed");
        snprintf(done->body, sizeof(done->body), "%s", done->ok ? od : err);
    } else if (req->op >= 2 && req->op <= 4) {
        if (req->op == 2 && !dm40_build_modified_up(req->path2, req->path, &req->opts, err, sizeof(err))) done->ok = false;
        else done->ok = dm40_flash_firmware(req->path, rst, post_prog, post_log, NULL, err, sizeof(err));
        if (req->op == 2) DeleteFileA(req->path);
        snprintf(done->title, sizeof(done->title), "%s", done->ok ? "Flash Complete" : "Flash Failed");
        snprintf(done->body, sizeof(done->body), "%s", done->ok ? "Firmware flashed, verified, and device rebooted." : err);
    } else if (req->op == 5 || req->op == 6) {
        done->is_fw_install = true;
        done->ok = (req->op == 5) ? win_download_firmware(fw, post_prog, post_log, NULL, err, sizeof(err))
                                  : win_extract_zip(req->path, fw, post_prog, post_log, NULL, err, sizeof(err));
        snprintf(done->title, sizeof(done->title), "%s", done->ok ? "Firmware Ready" : "Firmware Setup Failed");
        snprintf(done->body, sizeof(done->body), "%s", done->ok ? "Firmware installed to Documents\\DM40 Pro Firmware." : err);
    }
    free(req);
    PostMessageW(g_app.hwnd, WM_APP_DONE, 0, (LPARAM)done);
    return 0;
}

static void start_work(WorkReq *req) {
    g_app.busy = true; win_apply_app_state();
    uintptr_t h = _beginthreadex(NULL, 0, work_thread, req, 0, NULL);
    if (h) CloseHandle((HANDLE)h);
}

static dm40_role_t resolve_role(const char *prompt) {
    dm40_device_status_t st = g_app.last_status;
    if (!st.scsi_found && st.tx_found && !st.rx_found) return DM40_ROLE_TX;
    if (!st.scsi_found && st.rx_found && !st.tx_found) return DM40_ROLE_RX;
    wchar_t wp[256]; win_to_wide(prompt, wp, 256);
    int r = MessageBoxW(g_app.hwnd, L"Yes = Microphone (TX)\nNo = Wireless Adapter (RX)\nCancel = Abort",
                        wp, MB_YESNOCANCEL | MB_ICONQUESTION);
    return (r == IDYES) ? DM40_ROLE_TX : ((r == IDNO) ? DM40_ROLE_RX : DM40_ROLE_UNKNOWN);
}

void win_handle_command(WORD id, WORD code) {
    if (id == IDC_REFRESH && code == BN_CLICKED) { win_trigger_poll(); return; }
    if (id == IDC_RESET && code == BN_CLICKED) { win_reset_options(&g_app); return; }
    if (id == IDC_BYPASS_DSP || id == IDC_LPF || id == IDC_EQ || id == IDC_DRC ||
        id == IDC_MIC_MUTE || id == IDC_SIDETONE_OFF || id == IDC_NO_GATE ||
        id == IDC_RGB_OFF || id == IDC_LOCK_VC || id == IDC_RGB_MODE || id == IDC_RGB_COL ||
        (id == IDC_HPF_ED && code == EN_CHANGE)) {
        if (code == BN_CLICKED || code == CBN_SELCHANGE || code == EN_CHANGE) win_on_preset_ctrl(&g_app);
        return;
    }
    if (code != BN_CLICKED || g_app.busy) return;
    if (id == IDC_FW_LINK) {
        ShellExecuteA(g_app.hwnd, "open", DM40_OFFICIAL_FW_URL, NULL, NULL, SW_SHOWNORMAL);
    } else if (id == IDC_FW_DL) {
        SendMessageW(g_app.prog_bar, PBM_SETPOS, 0, 0);
        SetWindowTextW(g_app.prog_lbl, L"Connecting to Maono download server...");
        win_append_log("=== Downloading Official Maono Firmware ===");
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 5; start_work(r);
    } else if (id == IDC_FW_SELECT) {
        char zip[MAX_PATH] = "";
        if (!win_choose_file(g_app.hwnd, false, L"ZIP Archives (*.zip)\0*.zip\0All Files\0*.*\0", NULL, NULL, zip, sizeof(zip))) return;
        SendMessageW(g_app.prog_bar, PBM_SETPOS, 200, 0);
        SetWindowTextW(g_app.prog_lbl, L"Importing firmware archive...");
        win_append_log("=== Importing Firmware ZIP ===");
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 6; snprintf(r->path, sizeof(r->path), "%s", zip); start_work(r);
    } else if (id == IDC_BTN_BACKUPS) {
        char bk[MAX_PATH]; win_backups_dir(bk, sizeof(bk)); dm40_mkdir_p(bk);
        ShellExecuteA(g_app.hwnd, "open", bk, NULL, NULL, SW_SHOWNORMAL);
    } else if (id == IDC_BTN_BACKUP) {
        dm40_role_t role = DM40_ROLE_UNKNOWN;
        if (!g_app.last_status.scsi_found && g_app.last_status.tx_found && g_app.last_status.rx_found) {
            role = resolve_role("Select Unit to Backup"); if (role == DM40_ROLE_UNKNOWN) return;
        }
        win_append_log("=== Backup Current Device ===");
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 1; r->role = role; start_work(r);
    } else if (id == IDC_BTN_FLASH || id == IDC_BTN_RESTORE) {
        dm40_role_t role = resolve_role(id == IDC_BTN_FLASH ? "Select Target Device" : "Select Stock Firmware Target");
        if (role == DM40_ROLE_UNKNOWN) return;
        if (MessageBoxW(g_app.hwnd, L"Bootloader and wireless pairing are preserved. Keep USB-C connected.",
                        L"Confirm Firmware Flash", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return;
        char fw[MAX_PATH]; win_firmware_dir(fw, sizeof(fw));
        WorkReq *r = calloc(1, sizeof(*r));
        snprintf(r->path2, sizeof(r->path2), "%s\\%s", fw, role == DM40_ROLE_RX ? DM40_RX_STOCK_FILE : DM40_TX_STOCK_FILE);
        if (id == IDC_BTN_FLASH) {
            char td[MAX_PATH]; GetTempPathA(MAX_PATH, td);
            snprintf(r->path, sizeof(r->path), "%sdm40pro_modified.up", td);
            r->op = 2; r->opts = win_read_options(&g_app);
            win_append_log("=== Modify & Flash Firmware ===");
        } else {
            snprintf(r->path, sizeof(r->path), "%s", r->path2); r->op = 3;
            win_append_log("=== Restore Stock Firmware ===");
        }
        start_work(r);
    } else if (id == IDC_BTN_EXPORT) {
        dm40_role_t role = resolve_role("Select Firmware Base to Export"); if (role == DM40_ROLE_UNKNOWN) return;
        char dst[MAX_PATH] = "", fw[MAX_PATH], err[256] = "";
        if (!win_choose_file(g_app.hwnd, true, L"Firmware (*.up)\0*.up\0",
                             role == DM40_ROLE_RX ? "DM40_Pro_RX_custom.up" : "DM40_Pro_TX_custom.up", NULL, dst, sizeof(dst))) return;
        win_firmware_dir(fw, sizeof(fw));
        char src[MAX_PATH]; snprintf(src, sizeof(src), "%s\\%s", fw, role == DM40_ROLE_RX ? DM40_RX_STOCK_FILE : DM40_TX_STOCK_FILE);
        dm40_mod_opts_t opts = win_read_options(&g_app);
        if (dm40_build_modified_up(src, dst, &opts, err, sizeof(err))) {
            win_append_log("Exported modified .up firmware.");
            MessageBoxW(g_app.hwnd, L"Exported modified .up firmware.", L"Export Complete", MB_OK | MB_ICONINFORMATION);
        } else {
            wchar_t we[256]; win_to_wide(err, we, 256); MessageBoxW(g_app.hwnd, we, L"Export Failed", MB_OK | MB_ICONERROR);
        }
    } else if (id == IDC_BTN_CUSTOM) {
        char bk[MAX_PATH], up[MAX_PATH] = ""; win_backups_dir(bk, sizeof(bk));
        if (!win_choose_file(g_app.hwnd, false, L"Firmware (*.up)\0*.up\0", NULL, bk, up, sizeof(up))) return;
        if (MessageBoxW(g_app.hwnd, L"Flash selected .up file? Keep USB-C connected.", L"Confirm Firmware Flash", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return;
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 4; snprintf(r->path, sizeof(r->path), "%s", up); start_work(r);
    }
}

void win_handle_done(HWND hwnd, LPARAM lp) {
    WorkDone *d = (WorkDone *)lp;
    char fw[MAX_PATH]; win_firmware_dir(fw, sizeof(fw));
    if (d->is_fw_install) g_app.fw_ready = dm40_has_valid_firmware(fw);
    g_app.busy = false; win_apply_app_state();
    SendMessageW(g_app.prog_bar, PBM_SETPOS, d->ok ? 1000 : 0, 0);
    SetWindowTextW(g_app.prog_lbl, d->ok ? L"Complete." : L"Failed.");
    if (d->ok) win_append_log(d->body);
    else { char eb[540]; snprintf(eb, sizeof(eb), "ERROR: %s", d->body); win_append_log(eb); }
    wchar_t wt[64], wb[512]; win_to_wide(d->title, wt, 64); win_to_wide(d->body, wb, 512);
    MessageBoxW(hwnd, wb, wt, MB_OK | (d->ok ? MB_ICONINFORMATION : MB_ICONERROR));
    free(d); win_trigger_poll();
}

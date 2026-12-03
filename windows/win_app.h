#ifndef WIN_APP_H
#define WIN_APP_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include "dm40pro.h"

#define WM_APP_PROGRESS (WM_APP + 1)
#define WM_APP_LOG      (WM_APP + 2)
#define WM_APP_DONE     (WM_APP + 3)
#define WM_APP_STATUS   (WM_APP + 4)

enum {
    IDC_TAB = 100,
    IDC_REFRESH = 101,
    IDC_NVRAM, IDC_RX_SYNC, IDC_RESET,
    IDC_BTN_BACKUP, IDC_BTN_FLASH, IDC_BTN_RESTORE, IDC_BTN_EXPORT, IDC_BTN_CUSTOM, IDC_BTN_BACKUPS,
    IDC_FW_LINK, IDC_FW_DL, IDC_FW_SELECT,
    IDC_DENOISE = 200, IDC_DENOISE_SL, IDC_KNOB_SL, IDC_DIG_SL, IDC_HP_MAX,
    IDC_MIC_ED, IDC_HP_ED, IDC_MIC_MUTE, IDC_SIDETONE_OFF, IDC_BYPASS_DSP,
    IDC_HPF_ED = 300, IDC_LPF, IDC_EQ, IDC_BASS_SL, IDC_MID_SL, IDC_TREB_SL,
    IDC_SLEQ, IDC_PREAMP_SL, IDC_DRC, IDC_DRC_THRESH, IDC_NO_GATE,
    IDC_RGB_OFF = 400, IDC_RGB_BR_SL, IDC_RGB_MODE, IDC_RGB_COL,
    IDC_TONE, IDC_LOCK_VC, IDC_SLEEP, IDC_LOWBAT, IDC_USB_ED, IDC_SN_ED, IDC_RF_BUF
};

typedef struct {
    HWND hwnd, tip, dot_lbl, dev_lbl, prog_bar, prog_lbl, log_ed, tab;
    HWND pages[3];
    HWND denoise, denoise_sl, denoise_lbl, knob_sl, knob_lbl, dig_sl, dig_lbl, hp_max;
    HWND mic_ed, hp_ed, mic_mute, sidetone_off, bypass_dsp;
    HWND hpf_ed, lpf, eq, bass_sl, bass_lbl, mid_sl, mid_lbl, treb_sl, treb_lbl;
    HWND sleq, preamp_sl, preamp_lbl, drc, drc_thresh, no_gate;
    HWND rgb_off, rgb_br_sl, rgb_br_lbl, rgb_mode, rgb_col;
    HWND tone, lock_vc, sleep_cb, lowbat, usb_ed, sn_ed, rf_buf;
    HWND nvram, rx_sync, reset_btn, refresh_btn, act_btns[6];
    HWND fw_link, fw_dl, fw_sel;
    HFONT font, bold_font, mono_font;
    HBRUSH bg_brush;
    bool busy, fw_ready;
    dm40_device_status_t last_status;
} WinApp;

extern WinApp g_app;

void win_to_wide(const char *u8, wchar_t *w, int cap);
void win_to_utf8(const wchar_t *w, char *u8, int cap);
void win_add_tip(HWND ctrl, const char *utf8_tip);

void win_firmware_dir(char *out, size_t cap);
void win_backups_dir(char *out, size_t cap);
bool win_extract_zip(const char *zip_path, const char *dest_dir,
                     dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx, char *err, size_t err_len);
bool win_download_firmware(const char *dest_dir, dm40_progress_fn pfn, dm40_log_fn lfn,
                           void *ctx, char *err, size_t err_len);
bool win_choose_file(HWND owner, bool save, const wchar_t *filter, const char *def_name,
                     const char *init_dir, char *out_u8, size_t cap);

void win_build_tabs(WinApp *a, HINSTANCE inst);
void win_show_tab(WinApp *a, int idx);
dm40_mod_opts_t win_read_options(WinApp *a);
void win_reset_options(WinApp *a);
void win_sync_bypass(WinApp *a);
void win_on_preset_ctrl(WinApp *a);
void win_refresh_slider_labels(WinApp *a);
void win_set_mod_enabled(WinApp *a, bool en);
void win_save_settings(WinApp *a);
void win_load_settings(WinApp *a);

void win_handle_command(WORD id, WORD code);
void win_handle_done(HWND hwnd, LPARAM lp);
void win_append_log(const char *u8);
void win_apply_app_state(void);
void win_trigger_poll(void);
bool win_create_main_window(HINSTANCE inst, int nShow);

#endif

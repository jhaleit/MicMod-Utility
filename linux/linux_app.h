#ifndef LINUX_APP_H
#define LINUX_APP_H

#include <gtk/gtk.h>
#include "dm40pro.h"

typedef struct {
    GtkWidget *win, *dot_lbl, *dev_lbl, *prog_bar, *prog_lbl, *log_view, *notebook;
    GtkWidget *denoise, *denoise_sl, *knob_sl, *dig_sl, *hp_max;
    GtkWidget *mic_ed, *hp_ed, *mic_mute, *sidetone_off, *bypass_dsp;
    GtkWidget *hpf_ed, *lpf, *eq, *bass_sl, *mid_sl, *treb_sl;
    GtkWidget *sleq, *preamp_sl, *drc, *drc_thresh, *no_gate;
    GtkWidget *rgb_off, *rgb_br_sl, *rgb_mode, *rgb_col;
    GtkWidget *tone, *lock_vc, *sleep_cb, *lowbat, *usb_ed, *sn_ed, *rf_buf;
    GtkWidget *nvram, *rx_sync, *reset_btn, *refresh_btn, *act_box, *setup_box;
    GtkWidget *act_btns[6], *fw_dl_btn, *fw_sel_btn;
    bool busy, fw_ready, loading;
    dm40_device_status_t last_status;
} LinuxApp;

extern LinuxApp g_lapp;

void linux_firmware_dir(char *out, size_t cap);
void linux_backups_dir(char *out, size_t cap);
bool linux_extract_zip(const char *zip_path, const char *dest_dir,
                       dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx, char *err, size_t err_len);
bool linux_download_firmware(const char *dest_dir, dm40_progress_fn pfn, dm40_log_fn lfn,
                             void *ctx, char *err, size_t err_len);
bool linux_choose_file(GtkWindow *parent, bool save, const char *title, const char *pat,
                       const char *def_name, const char *init_dir, char *out, size_t cap);

void linux_build_tabs(LinuxApp *a);
dm40_mod_opts_t linux_read_options(LinuxApp *a);
void linux_reset_options(LinuxApp *a);
void linux_sync_bypass(LinuxApp *a);
void linux_on_preset_ctrl(LinuxApp *a);
void linux_set_mod_enabled(LinuxApp *a, bool en);
void linux_save_settings(LinuxApp *a);
void linux_load_settings(LinuxApp *a);

void linux_append_log(const char *s);
void linux_apply_app_state(void);
gboolean linux_trigger_poll(gpointer p);
void linux_on_action(GtkWidget *w, gpointer data);
void linux_build_window(LinuxApp *a);

#endif

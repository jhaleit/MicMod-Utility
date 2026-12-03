#include "linux_app.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double frac; char status[256]; } ProgMsg;
typedef struct { bool ok, is_fw_install; char title[64]; char body[512]; } DoneMsg;
typedef struct { int op; dm40_role_t role; char path[512]; char path2[512]; dm40_mod_opts_t opts; } WorkReq;

static gboolean idle_prog(gpointer p) {
    ProgMsg *m = (ProgMsg *)p;
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_lapp.prog_bar), m->frac);
    gtk_label_set_text(GTK_LABEL(g_lapp.prog_lbl), m->status);
    free(m); return G_SOURCE_REMOVE;
}
static void emit_prog(double frac, const char *s, void *ctx) {
    (void)ctx;
    ProgMsg *m = calloc(1, sizeof(*m));
    if (m) { m->frac = frac; snprintf(m->status, sizeof(m->status), "%s", s ? s : ""); g_idle_add(idle_prog, m); }
}
void linux_append_log(const char *s) {
    GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g_lapp.log_view));
    GtkTextIter it; gtk_text_buffer_get_end_iter(b, &it);
    gtk_text_buffer_insert(b, &it, s ? s : "", -1);
    gtk_text_buffer_insert(b, &it, "\n", 1);
    gtk_text_buffer_get_end_iter(b, &it);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(g_lapp.log_view), &it, 0.0, FALSE, 0.0, 0.0);
}
static gboolean idle_log(gpointer p) { char *s = (char *)p; linux_append_log(s); free(s); return G_SOURCE_REMOVE; }
static void emit_log(const char *s, void *ctx) { (void)ctx; g_idle_add(idle_log, strdup(s ? s : "")); }

void linux_apply_app_state(void) {
    bool active = g_lapp.fw_ready && !g_lapp.busy;
    gtk_widget_set_sensitive(g_lapp.refresh_btn, active);
    linux_set_mod_enabled(&g_lapp, active);
    for (int i = 0; i < 6; i++) gtk_widget_set_sensitive(g_lapp.act_btns[i], active);
    gtk_widget_set_visible(g_lapp.act_box, g_lapp.fw_ready);
    gtk_widget_set_visible(g_lapp.setup_box, !g_lapp.fw_ready);
    gtk_widget_set_sensitive(g_lapp.fw_dl_btn, !g_lapp.busy);
    gtk_widget_set_sensitive(g_lapp.fw_sel_btn, !g_lapp.busy);
}

static gboolean idle_status(gpointer p) {
    dm40_device_status_t *st = (dm40_device_status_t *)p;
    if (!g_lapp.busy && g_lapp.fw_ready) {
        g_lapp.last_status = *st;
        char txt[256] = "No DM40 Pro device detected over USB-C";
        if (st->scsi_found) snprintf(txt, sizeof(txt), "Bootloader mode: %s (ready)", st->scsi_info);
        else if (st->tx_found && st->rx_found) snprintf(txt, sizeof(txt), "Both connected: Mic (TX, 0x%04X) + Wireless Adapter (RX, 0x%04X)", st->tx_pid, st->rx_pid);
        else if (st->tx_found || st->rx_found) snprintf(txt, sizeof(txt), "Connected: %s (0x%04X)", st->tx_found ? "Microphone TX" : "Wireless Adapter RX", st->tx_found ? st->tx_pid : st->rx_pid);
        gtk_label_set_text(GTK_LABEL(g_lapp.dev_lbl), txt);
    }
    free(st); return G_SOURCE_REMOVE;
}
static void *poll_worker(void *p) {
    (void)p;
    dm40_device_status_t *st = calloc(1, sizeof(*st));
    if (st) { dm40_probe_status(st); g_idle_add(idle_status, st); }
    return NULL;
}
gboolean linux_trigger_poll(gpointer p) {
    (void)p;
    if (!g_lapp.busy && g_lapp.fw_ready) {
        pthread_t th; if (pthread_create(&th, NULL, poll_worker, NULL) == 0) pthread_detach(th);
    }
    return G_SOURCE_CONTINUE;
}

static gboolean idle_done(gpointer p) {
    DoneMsg *d = (DoneMsg *)p;
    char fw[512]; linux_firmware_dir(fw, sizeof(fw));
    if (d->is_fw_install) g_lapp.fw_ready = dm40_has_valid_firmware(fw);
    g_lapp.busy = false; linux_apply_app_state();
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_lapp.prog_bar), d->ok ? 1.0 : 0.0);
    gtk_label_set_text(GTK_LABEL(g_lapp.prog_lbl), d->ok ? "Complete." : "Failed.");
    if (d->ok) linux_append_log(d->body);
    else { char eb[540]; snprintf(eb, sizeof(eb), "ERROR: %s", d->body); linux_append_log(eb); }
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(g_lapp.win), GTK_DIALOG_MODAL,
        d->ok ? GTK_MESSAGE_INFO : GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "%s", d->title);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", d->body);
    gtk_dialog_run(GTK_DIALOG(dlg)); gtk_widget_destroy(dlg);
    free(d); linux_trigger_poll(NULL);
    return G_SOURCE_REMOVE;
}

static void *work_fn(void *p) {
    WorkReq *r = (WorkReq *)p; DoneMsg *d = calloc(1, sizeof(*d));
    char fw[512], bk[512], rst[512], err[256] = "";
    linux_firmware_dir(fw, sizeof(fw)); linux_backups_dir(bk, sizeof(bk));
    snprintf(rst, sizeof(rst), "%s/%s", fw, DM40_RST_FILE);
    if (r->op == 1) {
        char od[512] = "";
        d->ok = dm40_backup_device(r->role, fw, bk, rst, emit_prog, emit_log, NULL, od, sizeof(od), err, sizeof(err));
        snprintf(d->title, sizeof(d->title), "%s", d->ok ? "Backup Complete" : "Backup Failed");
        snprintf(d->body, sizeof(d->body), "%s", d->ok ? od : err);
    } else if (r->op >= 2 && r->op <= 4) {
        if (r->op == 2 && !dm40_build_modified_up(r->path2, r->path, &r->opts, err, sizeof(err))) d->ok = false;
        else d->ok = dm40_flash_firmware(r->path, rst, emit_prog, emit_log, NULL, err, sizeof(err));
        if (r->op == 2) remove(r->path);
        snprintf(d->title, sizeof(d->title), "%s", d->ok ? "Flash Complete" : "Flash Failed");
        snprintf(d->body, sizeof(d->body), "%s", d->ok ? "Firmware flashed, verified, and device rebooted." : err);
    } else if (r->op == 5 || r->op == 6) {
        d->is_fw_install = true;
        d->ok = (r->op == 5) ? linux_download_firmware(fw, emit_prog, emit_log, NULL, err, sizeof(err))
                             : linux_extract_zip(r->path, fw, emit_prog, emit_log, NULL, err, sizeof(err));
        snprintf(d->title, sizeof(d->title), "%s", d->ok ? "Firmware Ready" : "Firmware Setup Failed");
        snprintf(d->body, sizeof(d->body), "%s", d->ok ? "Firmware installed to ~/Documents/DM40 Pro Firmware." : err);
    }
    free(r); g_idle_add(idle_done, d); return NULL;
}

static void start_work(WorkReq *r) {
    g_lapp.busy = true; linux_apply_app_state();
    pthread_t th; if (pthread_create(&th, NULL, work_fn, r) == 0) pthread_detach(th);
}

static dm40_role_t resolve_role(const char *title) {
    dm40_device_status_t st = g_lapp.last_status;
    if (!st.scsi_found && st.tx_found && !st.rx_found) return DM40_ROLE_TX;
    if (!st.scsi_found && st.rx_found && !st.tx_found) return DM40_ROLE_RX;
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(g_lapp.win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE, "%s", title);
    gtk_dialog_add_buttons(GTK_DIALOG(dlg), "Microphone (TX)", 1, "Wireless Adapter (RX)", 2, "Cancel", 0, NULL);
    gint resp = gtk_dialog_run(GTK_DIALOG(dlg)); gtk_widget_destroy(dlg);
    return resp == 1 ? DM40_ROLE_TX : (resp == 2 ? DM40_ROLE_RX : DM40_ROLE_UNKNOWN);
}

static bool confirm_flash(void) {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(g_lapp.win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK_CANCEL, "Confirm Firmware Flash");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d), "Bootloader and wireless pairing are preserved. Keep USB-C connected.");
    gint r = gtk_dialog_run(GTK_DIALOG(d)); gtk_widget_destroy(d);
    return r == GTK_RESPONSE_OK;
}

void linux_on_action(GtkWidget *w, gpointer data) {
    int op = GPOINTER_TO_INT(data); (void)w;
    if (op == 0) { linux_trigger_poll(NULL); return; }
    if (op == 9) { linux_reset_options(&g_lapp); return; }
    if (g_lapp.busy) return;
    if (op == 5) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_lapp.prog_bar), 0.0);
        gtk_label_set_text(GTK_LABEL(g_lapp.prog_lbl), "Connecting to Maono download server...");
        linux_append_log("=== Downloading Official Maono Firmware ===");
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 5; start_work(r);
    } else if (op == 6) {
        char zip[512] = "";
        if (!linux_choose_file(GTK_WINDOW(g_lapp.win), false, "Select Official Firmware ZIP", "*.zip", NULL, NULL, zip, sizeof(zip))) return;
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_lapp.prog_bar), 0.2);
        gtk_label_set_text(GTK_LABEL(g_lapp.prog_lbl), "Importing firmware archive...");
        linux_append_log("=== Importing Firmware ZIP ===");
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 6; snprintf(r->path, sizeof(r->path), "%s", zip); start_work(r);
    } else if (op == 7) {
        char bk[512]; linux_backups_dir(bk, sizeof(bk)); dm40_mkdir_p(bk);
        char *uri = g_filename_to_uri(bk, NULL, NULL);
        if (uri) { gtk_show_uri_on_window(GTK_WINDOW(g_lapp.win), uri, GDK_CURRENT_TIME, NULL); g_free(uri); }
    } else if (op == 1) {
        dm40_role_t role = DM40_ROLE_UNKNOWN;
        if (!g_lapp.last_status.scsi_found && g_lapp.last_status.tx_found && g_lapp.last_status.rx_found) {
            role = resolve_role("Select Unit to Backup"); if (role == DM40_ROLE_UNKNOWN) return;
        }
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 1; r->role = role; start_work(r);
    } else if (op == 2 || op == 3) {
        dm40_role_t role = resolve_role(op == 2 ? "Select Target Device" : "Select Stock Firmware Target");
        if (role == DM40_ROLE_UNKNOWN || !confirm_flash()) return;
        char fw[512]; linux_firmware_dir(fw, sizeof(fw));
        WorkReq *r = calloc(1, sizeof(*r));
        snprintf(r->path2, sizeof(r->path2), "%s/%s", fw, role == DM40_ROLE_RX ? DM40_RX_STOCK_FILE : DM40_TX_STOCK_FILE);
        if (op == 2) { snprintf(r->path, sizeof(r->path), "/tmp/dm40pro_modified.up"); r->op = 2; r->opts = linux_read_options(&g_lapp); }
        else { snprintf(r->path, sizeof(r->path), "%s", r->path2); r->op = 3; }
        start_work(r);
    } else if (op == 8) {
        dm40_role_t role = resolve_role("Select Firmware Base to Export"); if (role == DM40_ROLE_UNKNOWN) return;
        char dst[512] = "", fw[512], src[512], err[256] = "";
        if (!linux_choose_file(GTK_WINDOW(g_lapp.win), true, "Export Modified .up", "*.up",
                               role == DM40_ROLE_RX ? "DM40_Pro_RX_custom.up" : "DM40_Pro_TX_custom.up", NULL, dst, sizeof(dst))) return;
        linux_firmware_dir(fw, sizeof(fw));
        snprintf(src, sizeof(src), "%s/%s", fw, role == DM40_ROLE_RX ? DM40_RX_STOCK_FILE : DM40_TX_STOCK_FILE);
        dm40_mod_opts_t opts = linux_read_options(&g_lapp);
        linux_append_log(dm40_build_modified_up(src, dst, &opts, err, sizeof(err)) ? "Exported modified .up firmware." : err);
    } else if (op == 4) {
        char bk[512], up[512] = ""; linux_backups_dir(bk, sizeof(bk));
        if (!linux_choose_file(GTK_WINDOW(g_lapp.win), false, "Flash Custom .up", "*.up", NULL, bk, up, sizeof(up))) return;
        if (!confirm_flash()) return;
        WorkReq *r = calloc(1, sizeof(*r)); r->op = 4; snprintf(r->path, sizeof(r->path), "%s", up); start_work(r);
    }
}

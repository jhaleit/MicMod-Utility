#include "linux_app.h"
#include "tooltips_data.h"

static GtkWidget *mk_btn(const char *t, const char *tip, int op) {
    GtkWidget *b = gtk_button_new_with_label(t);
    gtk_widget_set_tooltip_text(b, tip);
    g_signal_connect(b, "clicked", G_CALLBACK(linux_on_action), GINT_TO_POINTER(op));
    return b;
}

static gboolean on_del(GtkWidget *w, GdkEvent *e, gpointer d) {
    (void)w; (void)e; (void)d;
    if (g_lapp.busy) return TRUE;
    linux_save_settings(&g_lapp); gtk_main_quit(); return FALSE;
}

void linux_build_window(LinuxApp *a) {
    a->win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(a->win), "MicMod Utility - Unofficial Patcher for DM40 Pro");
    gtk_window_set_default_size(GTK_WINDOW(a->win), 700, 760);
    g_signal_connect(a->win, "delete-event", G_CALLBACK(on_del), NULL);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 14);
    gtk_container_add(GTK_CONTAINER(a->win), root);

    GtkWidget *hdr = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(hdr), "<b><big>MicMod Utility</big></b>\n<small>Unofficial firmware customizer for DM40 Pro - DSP, 14-Band SLEQ, Filters, RGB &amp; USB</small>");
    gtk_widget_set_halign(hdr, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(root), hdr, FALSE, FALSE, 0);

    GtkWidget *sbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    a->dev_lbl = gtk_label_new("Scanning USB devices..."); gtk_widget_set_halign(a->dev_lbl, GTK_ALIGN_START);
    a->refresh_btn = mk_btn("Refresh", TT_BTN_REFRESH, 0);
    gtk_box_pack_start(GTK_BOX(sbox), a->dev_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(sbox), a->refresh_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), sbox, FALSE, FALSE, 0);

    a->notebook = gtk_notebook_new(); linux_build_tabs(a);
    gtk_box_pack_start(GTK_BOX(root), a->notebook, FALSE, FALSE, 0);

    GtkWidget *fbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    a->nvram = gtk_check_button_new_with_label("Override NVRAM on boot"); gtk_widget_set_tooltip_text(a->nvram, TT_NVRAM);
    a->rx_sync = gtk_check_button_new_with_label("Apply DSP/Prompts to RX"); gtk_widget_set_tooltip_text(a->rx_sync, TT_RX_SYNC);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->rx_sync), TRUE);
    a->reset_btn = mk_btn("Reset All Options", TT_RESET, 9);
    gtk_box_pack_start(GTK_BOX(fbox), a->nvram, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fbox), a->rx_sync, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(fbox), a->reset_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), fbox, FALSE, FALSE, 0);

    a->act_box = gtk_grid_new(); gtk_grid_set_row_spacing(GTK_GRID(a->act_box), 6); gtk_grid_set_column_spacing(GTK_GRID(a->act_box), 8);
    gtk_grid_set_column_homogeneous(GTK_GRID(a->act_box), TRUE);
    a->act_btns[0] = mk_btn("Backup Current", TT_BTN_BACKUP, 1);
    a->act_btns[1] = mk_btn("Modify & Flash Firmware", TT_BTN_FLASH, 2);
    a->act_btns[2] = mk_btn("Restore Stock...", TT_BTN_RESTORE, 3);
    a->act_btns[3] = mk_btn("Export Modified .up...", TT_BTN_EXPORT, 8);
    a->act_btns[4] = mk_btn("Flash Custom .up...", TT_BTN_CUSTOM, 4);
    a->act_btns[5] = mk_btn("Open Backups Folder", TT_BTN_BACKUPS, 7);
    for (int i = 0; i < 6; i++) gtk_grid_attach(GTK_GRID(a->act_box), a->act_btns[i], i % 3, i / 3, 1, 1);
    gtk_box_pack_start(GTK_BOX(root), a->act_box, FALSE, FALSE, 0);

    a->setup_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *link = gtk_link_button_new_with_label(DM40_OFFICIAL_FW_URL, "Firmware download link: " DM40_OFFICIAL_FW_URL);
    gtk_widget_set_tooltip_text(link, TT_FW_LINK);
    GtkWidget *sbtns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12); gtk_widget_set_halign(sbtns, GTK_ALIGN_CENTER);
    a->fw_dl_btn = mk_btn("Download Firmware", TT_FW_DOWNLOAD, 5);
    a->fw_sel_btn = mk_btn("Select Firmware ZIP...", TT_FW_SELECT, 6);
    gtk_box_pack_start(GTK_BOX(sbtns), a->fw_dl_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sbtns), a->fw_sel_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(a->setup_box), link, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(a->setup_box), sbtns, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), a->setup_box, FALSE, FALSE, 0);

    a->prog_bar = gtk_progress_bar_new(); a->prog_lbl = gtk_label_new("Ready"); gtk_widget_set_halign(a->prog_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(root), a->prog_bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), a->prog_lbl, FALSE, FALSE, 0);
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL); gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    a->log_view = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(a->log_view), FALSE); gtk_text_view_set_monospace(GTK_TEXT_VIEW(a->log_view), TRUE);
    gtk_container_add(GTK_CONTAINER(sw), a->log_view);
    gtk_box_pack_start(GTK_BOX(root), sw, TRUE, TRUE, 0);

    linux_load_settings(a);
    char fw[512]; linux_firmware_dir(fw, sizeof(fw));
    a->fw_ready = dm40_has_valid_firmware(fw);
    gtk_widget_show_all(a->win);
    linux_apply_app_state();
    if (a->fw_ready) { linux_append_log("Ready. Connect DM40 Pro Mic (TX) or Receiver (RX) via USB-C."); linux_trigger_poll(NULL); }
    else { gtk_label_set_text(GTK_LABEL(a->dev_lbl), "Firmware required - download or select official ZIP below"); linux_append_log("Official firmware not found in ~/Documents/DM40 Pro Firmware."); }
    g_timeout_add(2000, linux_trigger_poll, NULL);
}

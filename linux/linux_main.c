#include "linux_app.h"
#include "tooltips_data.h"
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>

LinuxApp g_lapp;

static int run_cli_mode(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--probe-status") == 0) {
        dm40_device_status_t st; dm40_probe_status(&st);
        printf("tx_found=%d pid=0x%04X rx_found=%d pid=0x%04X scsi_found=%d info=\"%s\"\n",
               st.tx_found, st.tx_pid, st.rx_found, st.rx_pid, st.scsi_found, st.scsi_info);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--self-test") == 0) {
        const char *fw = (argc >= 3) ? argv[2] : "extracted_firmware";
        return dm40_run_self_test(fw) ? 0 : 1;
    }
    return -1;
}

int main(int argc, char **argv) {
    int cli = run_cli_mode(argc, argv);
    if (cli >= 0) return cli;

    curl_global_init(CURL_GLOBAL_DEFAULT);
    gtk_init(&argc, &argv);

    GtkWidget *dlg = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING,
        GTK_BUTTONS_NONE, "%s", DM40_DISCLAIMER_TITLE);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg), "%s", DM40_DISCLAIMER_BODY);
    gtk_dialog_add_buttons(GTK_DIALOG(dlg), "Decline & Quit", GTK_RESPONSE_REJECT, "I Accept", GTK_RESPONSE_ACCEPT, NULL);
    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (resp != GTK_RESPONSE_ACCEPT) { curl_global_cleanup(); return 0; }

    linux_build_window(&g_lapp);
    gtk_main();
    curl_global_cleanup();
    return 0;
}

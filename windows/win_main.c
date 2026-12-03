#include "win_app.h"
#include "tooltips_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

WinApp g_app;

static int run_cli_mode(int argc, char **argv) {
    if (argc < 2) return -1;
    if (strcmp(argv[1], "--probe-status") != 0 && strcmp(argv[1], "--self-test") != 0) return -1;
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
    if (strcmp(argv[1], "--probe-status") == 0) {
        dm40_device_status_t st; dm40_probe_status(&st);
        printf("tx_found=%d pid=0x%04X rx_found=%d pid=0x%04X scsi_found=%d info=\"%s\"\n",
               st.tx_found, st.tx_pid, st.rx_found, st.rx_pid, st.scsi_found, st.scsi_info);
        return 0;
    }
    const char *fw = (argc >= 3) ? argv[2] : "extracted_firmware";
    return dm40_run_self_test(fw) ? 0 : 1;
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdLine, int nShow) {
    (void)prev; (void)cmdLine;
    int cli = run_cli_mode(__argc, __argv);
    if (cli >= 0) return cli;

    INITCOMMONCONTROLSEX icc = { .dwSize = sizeof(icc), .dwICC = ICC_WIN95_CLASSES | ICC_TAB_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    wchar_t wt[128], wb[2048];
    win_to_wide(DM40_DISCLAIMER_TITLE, wt, 128);
    win_to_wide(DM40_DISCLAIMER_BODY "\n\nSelect YES to accept and open MicMod Utility, or NO to quit.", wb, 2048);
    if (MessageBoxW(NULL, wb, wt, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return 0;

    if (!win_create_main_window(inst, nShow)) return 1;
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_app.hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return 0;
}

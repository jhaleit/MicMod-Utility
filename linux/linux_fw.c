#include "linux_app.h"
#include <curl/curl.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

void linux_firmware_dir(char *out, size_t cap) {
    const char *h = getenv("HOME");
    snprintf(out, cap, "%s/Documents/DM40 Pro Firmware", (h && h[0]) ? h : ".");
}

void linux_backups_dir(char *out, size_t cap) {
    const char *h = getenv("HOME");
    snprintf(out, cap, "%s/Documents/DM40Pro_Backups", (h && h[0]) ? h : ".");
}

static void rm_tree(const char *dir) {
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
            char sub[1024]; snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name);
            struct stat st;
            if (lstat(sub, &st) == 0 && S_ISDIR(st.st_mode)) rm_tree(sub);
            else remove(sub);
        }
        closedir(d);
    }
    rmdir(dir);
}

static bool run_unzip(const char *zip_path, const char *dest) {
    const char *cmds[2][6] = {
        {"unzip", "-oq", zip_path, "-d", dest, NULL},
        {"python3", "-m", "zipfile", "-e", zip_path, dest}
    };
    for (int i = 0; i < 2; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            if (i == 0) execlp("unzip", "unzip", "-oq", zip_path, "-d", dest, NULL);
            else execlp("python3", "python3", "-m", "zipfile", "-e", zip_path, dest, NULL);
            _exit(127);
        }
        int st = 0;
        if (pid > 0 && waitpid(pid, &st, 0) > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0) return true;
        (void)cmds;
    }
    return false;
}

static void scan_dir(const char *dir, const char *cand,
                     uint8_t **tx, size_t *txl, uint8_t **rx, size_t *rxl, uint8_t **rst, size_t *rstl) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (*tx && *rx && *rst) break;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        char sub[1024]; snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(sub, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_dir(sub, cand, tx, txl, rx, rxl, rst, rstl);
        } else if (S_ISREG(st.st_mode) && st.st_size >= 0x2000 && st.st_size <= 256 * 1024 * 1024) {
            uint8_t *buf = NULL; size_t len = 0; char ig[64];
            if (dm40_read_file_alloc(sub, &buf, &len, ig, sizeof(ig))) {
                dm40_scan_buffer_for_firmware(buf, len, de->d_name, cand, tx, txl, rx, rxl, rst, rstl);
                free(buf);
            }
        }
    }
    closedir(d);
}

bool linux_extract_zip(const char *zip_path, const char *dest_dir,
                       dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx, char *err, size_t err_len) {
    char tmp[256]; snprintf(tmp, sizeof(tmp), "/tmp/dm40_fw_ext_%d", (int)getpid());
    rm_tree(tmp);
    if (!dm40_mkdir_p(tmp)) { snprintf(err, err_len, "Failed creating temp dir."); return false; }
    if (pfn) pfn(0.84, "Extracting downloaded archive...", ctx);
    if (lfn) lfn("Unzipping official Maono archive...", ctx);
    if (!run_unzip(zip_path, tmp)) { rm_tree(tmp); snprintf(err, err_len, "Failed extracting ZIP (need unzip or python3)."); return false; }

    if (pfn) pfn(0.90, "Scanning archive for TX, RX, and reset firmware...", ctx);
    if (lfn) lfn("Extracting TX, RX, and reset_6801.bin firmware images...", ctx);
    char cand[300]; snprintf(cand, sizeof(cand), "%s/_cand.up", tmp);
    uint8_t *tx = NULL, *rx = NULL, *rst = NULL; size_t txl = 0, rxl = 0, rstl = 0;
    scan_dir(tmp, cand, &tx, &txl, &rx, &rxl, &rst, &rstl);
    bool ok = dm40_write_firmware_dir(dest_dir, tx, txl, rx, rxl, rst, rstl, err, err_len);
    free(tx); free(rx); free(rst); rm_tree(tmp);
    return ok;
}

typedef struct { dm40_progress_fn pfn; void *ctx; } CurlProgCtx;
static size_t write_cb(void *ptr, size_t sz, size_t nm, void *stream) { return fwrite(ptr, sz, nm, (FILE *)stream); }
static int xfer_cb(void *p, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ult, curl_off_t uln) {
    (void)ult; (void)uln;
    CurlProgCtx *c = (CurlProgCtx *)p;
    if (c && c->pfn && dlnow > 0) {
        char msg[96];
        double frac = dltotal > 0 ? 0.80 * ((double)dlnow / (double)dltotal) : 0.1;
        if (dltotal > 0) snprintf(msg, sizeof(msg), "Downloading firmware (%.1f / %.1f MB)...", dlnow / 1048576.0, dltotal / 1048576.0);
        else snprintf(msg, sizeof(msg), "Downloading firmware (%.1f MB)...", dlnow / 1048576.0);
        c->pfn(frac, msg, c->ctx);
    }
    return 0;
}

bool linux_download_firmware(const char *dest_dir, dm40_progress_fn pfn, dm40_log_fn lfn,
                             void *ctx, char *err, size_t err_len) {
    char zpath[256]; snprintf(zpath, sizeof(zpath), "/tmp/dm40_fw_dl_%d.zip", (int)getpid());
    FILE *fp = fopen(zpath, "wb");
    if (!fp) { snprintf(err, err_len, "Cannot create temp file %s.", zpath); return false; }
    CURL *c = curl_easy_init();
    if (!c) { fclose(fp); remove(zpath); snprintf(err, err_len, "curl_easy_init failed."); return false; }
    CurlProgCtx pc = {pfn, ctx};
    curl_easy_setopt(c, CURLOPT_URL, DM40_OFFICIAL_FW_URL);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, xfer_cb);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &pc);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "MicModUtility/1.0");
    CURLcode res = curl_easy_perform(c);
    long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c); fclose(fp);
    bool ok = false;
    if (res != CURLE_OK) snprintf(err, err_len, "Download failed: %s", curl_easy_strerror(res));
    else if (code < 200 || code >= 300) snprintf(err, err_len, "Download failed (HTTP %ld).", code);
    else ok = linux_extract_zip(zpath, dest_dir, pfn, lfn, ctx, err, err_len);
    remove(zpath);
    return ok;
}

bool linux_choose_file(GtkWindow *parent, bool save, const char *title, const char *pat,
                       const char *def_name, const char *init_dir, char *out, size_t cap) {
    GtkWidget *dlg = gtk_file_chooser_dialog_new(title, parent,
        save ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL, save ? "_Save" : "_Open", GTK_RESPONSE_ACCEPT, NULL);
    if (save) gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    if (save && def_name) gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), def_name);
    if (init_dir && init_dir[0]) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), init_dir);
    if (pat) {
        GtkFileFilter *flt = gtk_file_filter_new();
        gtk_file_filter_add_pattern(flt, pat);
        gtk_file_filter_set_name(flt, pat);
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);
    }
    bool ok = (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT);
    if (ok) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) { snprintf(out, cap, "%s", fn); g_free(fn); }
    }
    gtk_widget_destroy(dlg);
    return ok;
}

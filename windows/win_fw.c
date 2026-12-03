#include "win_app.h"
#include <winhttp.h>
#include <shlobj.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void win_to_wide(const char *u8, wchar_t *w, int cap) {
    if (!w || cap <= 0) return;
    w[0] = 0;
    if (u8 && u8[0]) MultiByteToWideChar(CP_UTF8, 0, u8, -1, w, cap);
}

void win_to_utf8(const wchar_t *w, char *u8, int cap) {
    if (!u8 || cap <= 0) return;
    u8[0] = '\0';
    if (w && w[0]) WideCharToMultiByte(CP_UTF8, 0, w, -1, u8, cap, NULL, NULL);
}

static void get_docs_dir(char *out, size_t cap) {
    PWSTR wp = NULL;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Documents, 0, NULL, &wp)) && wp) {
        win_to_utf8(wp, out, (int)cap);
        CoTaskMemFree(wp);
        return;
    }
    const char *up = getenv("USERPROFILE");
    snprintf(out, cap, "%s\\Documents", (up && up[0]) ? up : ".");
}

void win_firmware_dir(char *out, size_t cap) {
    char docs[MAX_PATH]; get_docs_dir(docs, sizeof(docs));
    snprintf(out, cap, "%s\\DM40 Pro Firmware", docs);
}

void win_backups_dir(char *out, size_t cap) {
    char docs[MAX_PATH]; get_docs_dir(docs, sizeof(docs));
    snprintf(out, cap, "%s\\DM40Pro_Backups", docs);
}

static bool run_cmd_hidden(wchar_t *cmd) {
    STARTUPINFOW si = { .cb = sizeof(si), .dwFlags = STARTF_USESHOWWINDOW, .wShowWindow = SW_HIDE };
    PROCESS_INFORMATION pi = {0};
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return false;
    WaitForSingleObject(pi.hProcess, 120000);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code == 0;
}

static void rm_tree_w(const wchar_t *dir) {
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            wchar_t sub[MAX_PATH]; _snwprintf(sub, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) rm_tree_w(sub);
            else DeleteFileW(sub);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir);
}

static void scan_dir_w(const wchar_t *dir, const char *cand_path,
                       uint8_t **tx, size_t *txl, uint8_t **rx, size_t *rxl, uint8_t **rst, size_t *rstl) {
    wchar_t pat[MAX_PATH]; _snwprintf(pat, MAX_PATH, L"%ls\\*", dir);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (*tx && *rx && *rst) break;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        wchar_t sub[MAX_PATH]; _snwprintf(sub, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            scan_dir_w(sub, cand_path, tx, txl, rx, rxl, rst, rstl);
        } else {
            FILE *fp = _wfopen(sub, L"rb");
            if (!fp) continue;
            _fseeki64(fp, 0, SEEK_END); __int64 sz = _ftelli64(fp); _fseeki64(fp, 0, SEEK_SET);
            if (sz >= 0x2000 && sz <= 256 * 1024 * 1024) {
                uint8_t *buf = malloc((size_t)sz);
                if (buf && fread(buf, 1, (size_t)sz, fp) == (size_t)sz) {
                    char fname[MAX_PATH]; win_to_utf8(fd.cFileName, fname, sizeof(fname));
                    dm40_scan_buffer_for_firmware(buf, (size_t)sz, fname, cand_path, tx, txl, rx, rxl, rst, rstl);
                }
                free(buf);
            }
            fclose(fp);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

bool win_extract_zip(const char *zip_path, const char *dest_dir,
                     dm40_progress_fn pfn, dm40_log_fn lfn, void *ctx, char *err, size_t err_len) {
    wchar_t wtmp[MAX_PATH], wdir[MAX_PATH], wzip[MAX_PATH], cmd[2048];
    GetTempPathW(MAX_PATH, wtmp);
    _snwprintf(wdir, MAX_PATH, L"%lsdm40_fw_ext_%lu", wtmp, (unsigned long)GetCurrentProcessId());
    rm_tree_w(wdir); CreateDirectoryW(wdir, NULL);
    win_to_wide(zip_path, wzip, MAX_PATH);
    if (pfn) pfn(0.84, "Extracting downloaded archive...", ctx);
    if (lfn) lfn("Unzipping official Maono archive...", ctx);
    _snwprintf(cmd, 2048, L"tar.exe -xf \"%ls\" -C \"%ls\"", wzip, wdir);
    bool ok_zip = run_cmd_hidden(cmd);
    if (!ok_zip) {
        _snwprintf(cmd, 2048, L"powershell.exe -NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath '%ls' -DestinationPath '%ls' -Force\"", wzip, wdir);
        ok_zip = run_cmd_hidden(cmd);
    }
    if (!ok_zip) { rm_tree_w(wdir); snprintf(err, err_len, "Failed extracting ZIP archive."); return false; }

    if (pfn) pfn(0.90, "Scanning archive for TX, RX, and reset firmware...", ctx);
    if (lfn) lfn("Extracting TX, RX, and reset_6801.bin firmware images...", ctx);
    char cand[MAX_PATH], tmp_u8[MAX_PATH];
    win_to_utf8(wdir, tmp_u8, sizeof(tmp_u8));
    snprintf(cand, sizeof(cand), "%s\\_cand.up", tmp_u8);
    uint8_t *tx = NULL, *rx = NULL, *rst = NULL;
    size_t txl = 0, rxl = 0, rstl = 0;
    scan_dir_w(wdir, cand, &tx, &txl, &rx, &rxl, &rst, &rstl);
    bool ok = dm40_write_firmware_dir(dest_dir, tx, txl, rx, rxl, rst, rstl, err, err_len);
    free(tx); free(rx); free(rst);
    rm_tree_w(wdir);
    return ok;
}

bool win_download_firmware(const char *dest_dir, dm40_progress_fn pfn, dm40_log_fn lfn,
                           void *ctx, char *err, size_t err_len) {
    wchar_t wurl[512], host[256] = L"", path[512] = L"";
    win_to_wide(DM40_OFFICIAL_FW_URL, wurl, 512);
    URL_COMPONENTSW uc = { .dwStructSize = sizeof(uc), .lpszHostName = host, .dwHostNameLength = 256,
                           .lpszUrlPath = path, .dwUrlPathLength = 512 };
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) { snprintf(err, err_len, "Invalid firmware URL."); return false; }

    HINTERNET hs = WinHttpOpen(L"MicModUtility/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    HINTERNET hc = hs ? WinHttpConnect(hs, host, uc.nPort, 0) : NULL;
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hr = hc ? WinHttpOpenRequest(hc, L"GET", path, NULL, NULL, NULL, flags) : NULL;
    bool ok = hr && WinHttpSendRequest(hr, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(hr, NULL);
    DWORD status = 0, ssz = sizeof(status), clen = 0, csz = sizeof(clen);
    if (ok) WinHttpQueryHeaders(hr, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &ssz, NULL);
    if (!ok || status < 200 || status >= 300) {
        snprintf(err, err_len, ok ? "Download failed (HTTP %lu)." : "HTTP download failed (error %lu).",
                 ok ? (unsigned long)status : (unsigned long)GetLastError());
        if (hr) WinHttpCloseHandle(hr);
        if (hc) WinHttpCloseHandle(hc);
        if (hs) WinHttpCloseHandle(hs);
        return false;
    }
    WinHttpQueryHeaders(hr, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, NULL, &clen, &csz, NULL);

    wchar_t wtmp[MAX_PATH], wzip[MAX_PATH]; GetTempPathW(MAX_PATH, wtmp);
    _snwprintf(wzip, MAX_PATH, L"%lsdm40_fw_dl_%lu.zip", wtmp, (unsigned long)GetCurrentProcessId());
    FILE *fp = _wfopen(wzip, L"wb");
    uint8_t *buf = malloc(65536);
    DWORD total = 0, got = 0;
    ok = fp && buf;
    while (ok && WinHttpReadData(hr, buf, 65536, &got) && got > 0) {
        if (fwrite(buf, 1, got, fp) != got) { ok = false; break; }
        total += got;
        if (pfn) {
            char msg[96];
            double frac = clen ? 0.80 * ((double)total / (double)clen) : 0.1;
            if (clen) snprintf(msg, sizeof(msg), "Downloading firmware (%.1f / %.1f MB)...", total / 1048576.0, clen / 1048576.0);
            else snprintf(msg, sizeof(msg), "Downloading firmware (%.1f MB)...", total / 1048576.0);
            pfn(frac, msg, ctx);
        }
    }
    free(buf); if (fp) fclose(fp);
    WinHttpCloseHandle(hr); WinHttpCloseHandle(hc); WinHttpCloseHandle(hs);
    char z_u8[MAX_PATH]; win_to_utf8(wzip, z_u8, sizeof(z_u8));
    if (ok) ok = win_extract_zip(z_u8, dest_dir, pfn, lfn, ctx, err, err_len);
    else if (!err[0]) snprintf(err, err_len, "Failed writing downloaded archive.");
    DeleteFileW(wzip);
    return ok;
}

bool win_choose_file(HWND owner, bool save, const wchar_t *filter, const char *def_name,
                     const char *init_dir, char *out_u8, size_t cap) {
    wchar_t file[MAX_PATH] = L"", wdir[MAX_PATH] = L"";
    if (def_name) win_to_wide(def_name, file, MAX_PATH);
    if (init_dir) win_to_wide(init_dir, wdir, MAX_PATH);
    OPENFILENAMEW ofn = { .lStructSize = sizeof(ofn), .hwndOwner = owner, .lpstrFilter = filter,
                          .lpstrFile = file, .nMaxFile = MAX_PATH,
                          .lpstrInitialDir = (init_dir && init_dir[0]) ? wdir : NULL,
                          .Flags = OFN_EXPLORER | (save ? OFN_OVERWRITEPROMPT : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST)) };
    BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    if (ok) win_to_utf8(file, out_u8, (int)cap);
    return ok != FALSE;
}

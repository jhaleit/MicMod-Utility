#ifndef DM40PRO_H
#define DM40PRO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MAONO_VID 0x352Fu
#define MAONO_PID_PRO_RX 0x0405u
#define MAONO_PID_PRO_TX 0x0406u
#define MAONO_PID_RX 0x040Cu
#define MAONO_PID_TX 0x040Du
#define SMTLINK_VID 0x301Au
#define SMTLINK_PID 0x2800u

#define SL_UP_HEADER_SIZE 0x100u
#define SL_LOADER_SIZE 0x3000u
#define SL_PART_TABLE_ADDR 0x3000u
#define SL_FIRM_START_ADDR 0x4000u
#define SL_NVRAM_ADDR 0xFC000u
#define SL_NVRAM_SIZE 0x4000u
#define SL_SECTOR_4K 0x1000u
#define SL_BLOCK_64K 0x10000u
#define SL_RAM_RESET_ADDR 0x00820100u
#define SL_RAM_RESET_ENTRY 0x00820101u

#define CRC_BOOTLOADER_HLKJ 0xFA8Fu
#define CRC_PT_TX_STOCK 0x3AA5u
#define CRC_PT_TX_NO_DENOISE 0x31B4u
#define CRC_PT_RX_STOCK 0x41BAu
#define CRC_FIRM0_TX 0xF1CCu
#define CRC_FIRM0_RX 0x15C1u

typedef enum {
    DM40_ROLE_UNKNOWN = 0,
    DM40_ROLE_TX = 1,
    DM40_ROLE_RX = 2
} dm40_role_t;

typedef struct {
    bool tx_found;
    uint16_t tx_pid;
    char tx_product[64];
    bool rx_found;
    uint16_t rx_pid;
    char rx_product[64];
    bool scsi_found;
    bool update_from_load;
    char scsi_info[128];
} dm40_device_status_t;

typedef struct {
    char name[5];
    uint32_t flash_off;
    uint32_t size;
    uint16_t crc;
} dm40_part_t;

typedef struct {
    uint8_t *data;
    size_t size;
    dm40_role_t role;
    uint16_t payload_crc;
    uint16_t ldr_crc;
    uint16_t pt_crc;
    uint16_t firm0_crc;
    uint32_t part_count;
    dm40_part_t parts[16];
} dm40_up_image_t;

typedef struct {
    bool is_open;
    bool rebooted;
    bool update_from_load;
    char inquiry[128];
} dm40_scsi_t;

typedef void (*dm40_progress_fn)(double fraction, const char *status, void *ctx);
typedef void (*dm40_log_fn)(const char *line, void *ctx);

typedef enum {
    DM40_DENOISE_STOCK = 0,
    DM40_DENOISE_ON_DEMAND = 1,
    DM40_DENOISE_ALWAYS_OFF = 2
} dm40_denoise_mode_t;

typedef enum {
    DM40_EQ_STOCK = 0,
    DM40_EQ_FLAT = 1,
    DM40_EQ_BROADCAST = 2,
    DM40_EQ_WARM = 3
} dm40_eq_preset_t;

typedef enum {
    DM40_DRC_STOCK = 0,
    DM40_DRC_LIMITER = 1,
    DM40_DRC_COMPRESSOR = 2
} dm40_drc_mode_t;

typedef enum {
    DM40_SLEQ_STOCK = 0,
    DM40_SLEQ_DE_HARSH = 1,
    DM40_SLEQ_SMOOTH_TOP = 2,
    DM40_SLEQ_FLAT = 3
} dm40_sleq_mode_t;

typedef enum {
    DM40_HP_MAX_STOCK = 0,
    DM40_HP_MAX_BOOST = 1,
    DM40_HP_MAX_SAFE = 2
} dm40_hp_max_t;

typedef enum {
    DM40_DRC_THRESH_STOCK = 0,
    DM40_DRC_THRESH_GENTLE = 1,
    DM40_DRC_THRESH_TIGHT = 2
} dm40_drc_thresh_t;

typedef enum {
    DM40_TONE_STOCK = 0,
    DM40_TONE_ENABLE_ALL = 1,
    DM40_TONE_LOWBAT_ONLY = 2
} dm40_tone_mode_t;

typedef enum {
    DM40_SLEEP_STOCK = 0,
    DM40_SLEEP_DISABLED = 1,
    DM40_SLEEP_60MIN = 2,
    DM40_SLEEP_5MIN = 3
} dm40_sleep_mode_t;

typedef enum {
    DM40_LOWBAT_STOCK = 0,
    DM40_LOWBAT_LATE = 1,
    DM40_LOWBAT_EARLY = 2
} dm40_lowbat_mode_t;

typedef enum {
    DM40_RF_BUF_STOCK = 0,
    DM40_RF_BUF_TIGHT = 1,
    DM40_RF_BUF_MIN = 2
} dm40_rf_buf_t;

typedef struct {
    bool bypass_all_dsp;
    dm40_denoise_mode_t denoise;
    int denoise_strength;
    int knob_gain_pct;
    int digital_gain_db;
    dm40_hp_max_t hp_max;
    int boot_mic_gain;
    int boot_hp_vol;
    bool boot_mic_mute;
    bool boot_sidetone_off;
    bool ignore_nvram_preset;
    int hpf_hz;
    int lpf_hz;
    dm40_eq_preset_t eq;
    int bass_db;
    int mid_db;
    int treble_db;
    dm40_sleq_mode_t sleq_mode;
    int sleq_preamp_offset_db;
    dm40_drc_mode_t drc;
    dm40_drc_thresh_t drc_thresh;
    bool disable_gate;
    bool rgb_off;
    int rgb_brightness;
    int rgb_mode;
    int rgb_color;
    dm40_tone_mode_t tone_mode;
    bool lock_voice_changer;
    dm40_sleep_mode_t sleep_mode;
    dm40_lowbat_mode_t lowbat_mode;
    dm40_rf_buf_t rf_buf;
    bool apply_dsp_to_rx;
    char usb_name[24];
    char usb_serial[24];
} dm40_mod_opts_t;

void dm40_hid_probe(dm40_device_status_t *st);
bool dm40_hid_enter_bootloader(dm40_role_t role, char *err, size_t err_len);

bool dm40_scsi_probe(dm40_device_status_t *st);
bool dm40_scsi_open(dm40_scsi_t *dev, char *err, size_t err_len);
void dm40_scsi_close(dm40_scsi_t *dev);
void dm40_scsi_debug_summary(char *out, size_t out_len);
bool dm40_rw_exact(int fd, void *buf, size_t len, bool wr);
bool dm40_usb_ensure_helper(char *err, size_t err_len);
void dm40_usb_shutdown_helper(void);
int dm40_usb_helper_main(int argc, const char *argv[]);
bool dm40_bot_open(bool *out_upd, char *inq_out, size_t inq_len, char *err, size_t err_len);
bool dm40_bot_xfer(const uint8_t *cdb, uint8_t cdb_len, void *buf, uint32_t len,
                   bool dir_in, bool allow_disc, char *err, size_t err_len);
void dm40_bot_close(bool surrendered);
bool dm40_erase_4k(dm40_scsi_t *dev, uint32_t addr, char *err, size_t err_len);
bool dm40_erase_64k(dm40_scsi_t *dev, uint32_t addr, char *err, size_t err_len);
bool dm40_write_flash(dm40_scsi_t *dev, const uint8_t *buf, uint32_t len, uint32_t addr, char *err, size_t err_len);
bool dm40_get_flash_crc(dm40_scsi_t *dev, uint32_t addr, uint32_t len, uint16_t *crc_out, char *err, size_t err_len);
bool dm40_write_ram(dm40_scsi_t *dev, uint32_t ram_addr, const uint8_t *buf, uint32_t len, char *err, size_t err_len);
bool dm40_run_ram(dm40_scsi_t *dev, uint32_t ram_addr, char *err, size_t err_len);

uint16_t dm40_crc16(const uint8_t *data, size_t len);
const char *dm40_role_name(dm40_role_t role);
bool dm40_read_file_alloc(const char *path, uint8_t **out_buf, size_t *out_len, char *err, size_t err_len);
bool dm40_load_up(const char *path, dm40_up_image_t *img, char *err, size_t err_len);
void dm40_free_up(dm40_up_image_t *img);
bool dm40_compute_flash_plan(size_t file_size, uint32_t *aligned_payload, uint32_t *flash_end);
void dm40_probe_status(dm40_device_status_t *st);
bool dm40_backup_device(dm40_role_t target_role, const char *fw_dir, const char *backup_root,
                        const char *reset_bin_path, dm40_progress_fn progress_fn, dm40_log_fn log_fn,
                        void *ctx, char *out_dir, size_t out_len, char *err, size_t err_len);
bool dm40_flash_firmware(const char *up_path, const char *reset_bin_path,
                         dm40_progress_fn progress_fn, dm40_log_fn log_fn, void *ctx,
                         char *err, size_t err_len);
bool dm40_run_self_test(const char *fw_dir);

#define DM40_OFFICIAL_FW_URL "https://update.maono.com/limit/DM40Pro_Upgrade_Tool.zip"
#define DM40_TX_STOCK_FILE   "DM40_Pro_TX_V1.0.6_20250423.up"
#define DM40_RX_STOCK_FILE   "DM40_Pro_RX_V1.0.6_20250423.up"
#define DM40_RST_FILE        "reset_6801.bin"

void dm40_mod_opts_default(dm40_mod_opts_t *opts);
bool dm40_build_modified_up(const char *stock_up_path, const char *out_up_path,
                            const dm40_mod_opts_t *opts, char *err, size_t err_len);
bool dm40_patch_sleq(uint8_t *sleq_base, const dm40_mod_opts_t *o);
void dm40_patch_tx_tones(uint8_t *buf, dm40_tone_mode_t mode);
void dm40_patch_rx_bypass(uint8_t *buf);
void dm40_patch_tx_hw(uint8_t *buf, const dm40_mod_opts_t *o);
void dm40_patch_ascii_slot(uint8_t *slot, size_t max_chars, const char *val);
bool dm40_patcher_self_test(const char *fw_dir);

const void *dm40_memmem(const void *hay, size_t hlen, const void *ndl, size_t nlen);
bool dm40_strcasestr_has(const char *hay, const char *ndl);
void dm40_sleep_ms(unsigned int ms);
bool dm40_mkdir_p(const char *path);
bool dm40_has_valid_firmware(const char *dir);
bool dm40_scan_buffer_for_firmware(const uint8_t *buf, size_t len, const char *filename,
                                    const char *tmp_cand_path,
                                    uint8_t **tx_out, size_t *tx_len,
                                    uint8_t **rx_out, size_t *rx_len,
                                    uint8_t **rst_out, size_t *rst_len);
bool dm40_write_firmware_dir(const char *dest_dir,
                             const uint8_t *tx, size_t tx_len,
                             const uint8_t *rx, size_t rx_len,
                             const uint8_t *rst, size_t rst_len,
                             char *err, size_t err_len);
void dm40_format_summary(const dm40_mod_opts_t *o, char *out, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif

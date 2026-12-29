#pragma once
#include "import.h"
#define EB_SRAM_SIZE 8192
#define EB_SRAM "EarthBound.srm"
#define EB_CACHE "retail-v1.ebdata"

bool eb_set_folder(const char *directory);
EbResult eb_cache(void);
EbResult eb_import_memory(const uint8_t *data, size_t len);
EbResult eb_import_path(const char *path);
bool eb_validate_sram(const uint8_t *bytes);
bool eb_install_sram(const uint8_t *bytes, size_t len);
bool eb_copy_sram(uint8_t *out);
bool eb_backup_sram(uint8_t *out);
bool eb_has_snapshot(bool automatic);
void eb_use_snapshot(bool automatic);
void eb_boot_memory(bool enabled);
bool eb_save_failed(void);
int eb_pack_scratch(void);
bool eb_store_pack(int source,size_t length);
bool eb_read_controls(void *bytes,size_t length);
bool eb_store_controls(const void *bytes,size_t length);
uint8_t eb_graphics_preference(void);
bool eb_store_graphics(uint8_t mode);

#pragma once
#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>

// Thread-safe in-memory cache of downloaded bytes (pictures, search results), least recently used goes first.
void cache_init(size_t budget_bytes);
void cache_exit(void);
// Copies the bytes for key into a new malloc'd buffer. max_age_s 0 = any age.
bool cache_get(const char *key, u8 **data, size_t *len, u32 max_age_s);
bool cache_has(const char *key, u32 max_age_s);
void cache_put(const char *key, const u8 *data, size_t len);
void cache_clear(void);
size_t cache_used(void);

// Picture cache on the SD card, so pictures seen before load instantly (also after a restart).
// Files hold the full key, so a hash collision is just a miss. Wiped when it grows past ~96 MB.
void disk_cache_init(const char *dir);
bool disk_cache_get(const char *key, u8 **data, size_t *len);
bool disk_cache_has(const char *key);
void disk_cache_put(const char *key, const u8 *data, size_t len);
// Wipes the cache if it has grown past its limit. Call from a background thread.
void disk_cache_trim(void);

// ---- reading theme zips from the SD card
// The SD card is much slower when two big files are read at once, so heavy reads take this lock
// (one at a time). LightLock: not recursive.
extern LightLock g_sdlk;
// minizip on a 64 KB stdio buffer (default stdio reads the zip in tiny pieces).
#include <minizip/unzip.h>
unzFile zip_open_fast(const char *path);

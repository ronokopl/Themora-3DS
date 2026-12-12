#include "cache.h"
#include <stdio.h>
#include <minizip/ioapi.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct Ent {
	struct Ent *prev, *next;   // most recent at head
	u32 hash, born;
	char *key;
	u8 *data;
	size_t len;
} Ent;

static LightLock lk;
static Ent *head, *tail;
static size_t used, budget;

static u32 hash(const char *s)
{
	u32 h = 2166136261u;
	while (*s) h = (h ^ (u8)*s++) * 16777619u;
	return h;
}

static void unlink_e(Ent *e)
{
	if (e->prev) e->prev->next = e->next; else head = e->next;
	if (e->next) e->next->prev = e->prev; else tail = e->prev;
	e->prev = e->next = NULL;
}

static void push_front(Ent *e)
{
	e->next = head;
	if (head) head->prev = e;
	head = e;
	if (!tail) tail = e;
}

static void drop(Ent *e)
{
	unlink_e(e);
	used -= e->len + strlen(e->key);
	free(e->key); free(e->data); free(e);
}

static Ent *find(const char *key)
{
	u32 h = hash(key);
	for (Ent *e = head; e; e = e->next)
		if (e->hash == h && !strcmp(e->key, key)) return e;
	return NULL;
}

void cache_init(size_t b) { LightLock_Init(&lk); budget = b; }

void cache_clear(void)
{
	LightLock_Lock(&lk);
	while (head) drop(head);
	LightLock_Unlock(&lk);
}

void cache_exit(void) { cache_clear(); }

static bool fresh(Ent *e, u32 max_age) { return !max_age || (u32)time(NULL) - e->born <= max_age; }

bool cache_get(const char *key, u8 **data, size_t *len, u32 max_age_s)
{
	bool ok = false;
	LightLock_Lock(&lk);
	Ent *e = find(key);
	if (e && fresh(e, max_age_s)) {
		u8 *d = malloc(e->len + 1);
		if (d) {
			memcpy(d, e->data, e->len);
			d[e->len] = 0;
			*data = d; *len = e->len;
			unlink_e(e); push_front(e);
			ok = true;
		}
	}
	LightLock_Unlock(&lk);
	return ok;
}

bool cache_has(const char *key, u32 max_age_s)
{
	LightLock_Lock(&lk);
	Ent *e = find(key);
	bool ok = e && fresh(e, max_age_s);
	LightLock_Unlock(&lk);
	return ok;
}

void cache_put(const char *key, const u8 *data, size_t len)
{
	if (!len || len > budget / 4) return;
	Ent *n = calloc(1, sizeof *n);
	char *k = strdup(key);
	u8 *d = malloc(len);
	if (!n || !k || !d) { free(n); free(k); free(d); return; }
	memcpy(d, data, len);
	n->key = k; n->data = d; n->len = len; n->hash = hash(key); n->born = (u32)time(NULL);
	LightLock_Lock(&lk);
	Ent *old = find(key);
	if (old) drop(old);
	while (tail && used + len + strlen(key) > budget) drop(tail);
	push_front(n);
	used += len + strlen(key);
	LightLock_Unlock(&lk);
}

size_t cache_used(void) { return used; }

// ---------------------------------------------------------------- SD picture cache
#include <dirent.h>
#include <stdio.h>
#include <sys/stat.h>

#define DISK_MAX (96u << 20)
static char ddir[128];
static bool dready;

static void dpath(const char *key, char *out, size_t cap)
{
	u32 h1 = hash(key), h2 = 5381;
	for (const char *s = key; *s; s++) h2 = h2 * 33 + (u8)*s;
	snprintf(out, cap, "%s/%08lx%08lx.bin", ddir, (unsigned long)h1, (unsigned long)h2);
}

// Every SD cache file operation takes g_sdlk: never two threads on the same file at once
// (writing one file twice at the same time, or removing it while another reads it, can crash the
// 3DS's file system).
LightLock g_sdlk = 1;   // (1 = unlocked, same as LightLock_Init)

void disk_cache_init(const char *dir)
{
	// nothing slow here: creating folders/files can take seconds each on some SD cards
	snprintf(ddir, sizeof ddir, "%s", dir);
	struct stat st;
	if (stat(ddir, &st) != 0) mkdir(ddir, 0777);
	dready = true;   // (the size check runs later, in the background: disk_cache_trim)
}

// Total size of a folder's files in one directory read (the sizes come with the listing; a stat
// per file is slow on the 3DS, and with hundreds of files it held up the start for many seconds).
static u64 dir_total(const char *dir)
{
	const char *p = strncmp(dir, "sdmc:", 5) ? dir : dir + 5;
	FS_Archive arc;
	if (R_FAILED(FSUSER_OpenArchive(&arc, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")))) return 0;
	u64 total = 0;
	Handle h;
	if (R_SUCCEEDED(FSUSER_OpenDirectory(&h, arc, fsMakePath(PATH_ASCII, p)))) {
		static FS_DirectoryEntry ent[32];
		u32 n = 0;
		while (R_SUCCEEDED(FSDIR_Read(h, &n, 32, ent)) && n)
			for (u32 i = 0; i < n; i++) if (!(ent[i].attributes & FS_ATTRIBUTE_DIRECTORY)) total += ent[i].fileSize;
		FSDIR_Close(h);
	}
	FSUSER_CloseArchive(arc);
	return total;
}

// Past the size limit: the cache starts over. The names are read first and the files removed
// after (removing files while reading the same folder's listing crashed).
void disk_cache_trim(void)
{
	if (!dready || dir_total(ddir) <= DISK_MAX) return;
	DIR *d = opendir(ddir);
	if (!d) return;
	int cap = 2048, n = 0;
	char (*names)[40] = malloc(sizeof *names * cap);
	struct dirent *e;
	while (names && n < cap && (e = readdir(d)))
		if (e->d_name[0] != '.' && strlen(e->d_name) < 40) snprintf(names[n++], 40, "%s", e->d_name);
	closedir(d);
	char p[300];
	LightLock_Lock(&g_sdlk);
	for (int i = 0; i < n; i++) { snprintf(p, sizeof p, "%s/%s", ddir, names[i]); remove(p); }
	LightLock_Unlock(&g_sdlk);
	free(names);
}

bool disk_cache_has(const char *key)
{
	if (!dready) return false;
	char p[160];
	struct stat st;
	dpath(key, p, sizeof p);
	LightLock_Lock(&g_sdlk);
	bool r = stat(p, &st) == 0;
	LightLock_Unlock(&g_sdlk);
	return r;
}

static bool disk_get_nolock(const char *key, u8 **data, size_t *len);
bool disk_cache_get(const char *key, u8 **data, size_t *len)
{
	if (!dready) return false;
	LightLock_Lock(&g_sdlk);
	bool r = disk_get_nolock(key, data, len);
	LightLock_Unlock(&g_sdlk);
	return r;
}
static bool disk_get_nolock(const char *key, u8 **data, size_t *len)
{
	char p[160];
	dpath(key, p, sizeof p);
	FILE *f = fopen(p, "rb");
	if (!f) return false;
	bool ok = false;
	u16 kl = 0;
	size_t klen = strlen(key);
	fseek(f, 0, SEEK_END);
	long sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *k = malloc(klen + 1);
	if (k && fread(&kl, 2, 1, f) == 1 && kl == klen && fread(k, 1, kl, f) == kl && !memcmp(k, key, kl) && sz > 2 + (long)kl) {
		size_t n = sz - 2 - kl;
		u8 *d = malloc(n + 1);
		if (d && fread(d, 1, n, f) == n) { d[n] = 0; *data = d; *len = n; ok = true; }
		else free(d);
	}
	free(k);
	fclose(f);
	return ok;
}

void disk_cache_put(const char *key, const u8 *data, size_t len)
{
	size_t kl = strlen(key);
	if (!dready || !len || kl > 0xFFFF) return;
	char p[160], tmp[170];
	dpath(key, p, sizeof p);
	snprintf(tmp, sizeof tmp, "%s.tmp", p);
	LightLock_Lock(&g_sdlk);
	FILE *f = fopen(tmp, "wb");
	if (f) {
		u16 k16 = kl;
		bool ok = fwrite(&k16, 2, 1, f) == 1 && fwrite(key, 1, kl, f) == kl && fwrite(data, 1, len, f) == len;
		fclose(f);
		if (ok) { remove(p); ok = rename(tmp, p) == 0; }
		if (!ok) remove(tmp);
	}
	LightLock_Unlock(&g_sdlk);
}


static voidpf ZCALLBACK zf_open(voidpf opaque, const void *filename, int mode)
{
	(void)opaque; (void)mode;
	FILE *f = fopen((const char *)filename, "rb");
	if (f) setvbuf(f, NULL, _IOFBF, 64 * 1024);
	return f;
}

unzFile zip_open_fast(const char *path)
{
	zlib_filefunc64_def ff;
	fill_fopen64_filefunc(&ff);
	ff.zopen64_file = zf_open;
	return unzOpen2_64(path, &ff);
}

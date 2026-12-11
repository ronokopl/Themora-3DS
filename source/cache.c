#include "cache.h"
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

void disk_cache_init(const char *dir)
{
	snprintf(ddir, sizeof ddir, "%s", dir);
	mkdir(ddir, 0777);
	// add up the size; past the limit start over (simple, and rare)
	DIR *d = opendir(ddir);
	if (!d) return;
	size_t total = 0;
	struct dirent *e;
	char p[300];
	while ((e = readdir(d))) {
		struct stat st;
		snprintf(p, sizeof p, "%s/%s", ddir, e->d_name);
		if (e->d_name[0] != '.' && stat(p, &st) == 0) total += st.st_size;
	}
	closedir(d);
	if (total > DISK_MAX) {
		d = opendir(ddir);
		if (d) {
			while ((e = readdir(d))) {
				if (e->d_name[0] == '.') continue;
				snprintf(p, sizeof p, "%s/%s", ddir, e->d_name);
				remove(p);
			}
			closedir(d);
		}
	}
	dready = true;
}

bool disk_cache_has(const char *key)
{
	if (!dready) return false;
	char p[160];
	struct stat st;
	dpath(key, p, sizeof p);
	return stat(p, &st) == 0;
}

bool disk_cache_get(const char *key, u8 **data, size_t *len)
{
	if (!dready) return false;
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
	FILE *f = fopen(tmp, "wb");
	if (!f) return;
	u16 k16 = kl;
	bool ok = fwrite(&k16, 2, 1, f) == 1 && fwrite(key, 1, kl, f) == kl && fwrite(data, 1, len, f) == len;
	fclose(f);
	if (ok) { remove(p); ok = rename(tmp, p) == 0; }
	if (!ok) remove(tmp);
}

// Theme / shuffle / splash installer. Uses the publicly documented layout (3dbrew: Home Menu
// SaveData.dat, ThemeManage.bin, BodyCache.bin, BodyCache_rd.bin, BgmCache*.bin). Independent implementation.
#include "install.h"
#include "cache.h"
#include <minizip/unzip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "store.h"

ThemeInstall g_tinst;
void tlog(const char *fmt, ...);   // main.c
static u64 t_last;
static void tstep(const char *what) { u64 t = osGetTime(); tlog("INSTALL %s %llu ms", what, t - t_last); t_last = t; }

#define BODY_MAX 0x150000
#define BGM_MAX 0x337000
#define MANAGE_SIZE 0x800
#define BACKUP_DIR APP_DIR "/theme_backup"

// per region: JPN, USA, EUR, AUS(=EUR), CHN, KOR, TWN
static const u32 HOME_IDS[7] = { 0x82, 0x8f, 0x98, 0x98, 0xa1, 0xa9, 0xb1 };
static const u32 THEME_IDS[7] = { 0x2cc, 0x2cd, 0x2ce, 0x2ce, 0x2cf, 0x2d0, 0x2d1 };

static Thread th;
static volatile bool running;
static char paths[SHUFFLE_MAX][300];
static int npaths;
static int t_mode;   // single theme: TM_FULL, TM_NOBGM or TM_BGMONLY

static void fail(const char *m)
{
	snprintf(g_tinst.msg, sizeof g_tinst.msg, "%s", m);
	g_tinst.state = TI_FAIL;
}

static void doing(const char *what)
{
	snprintf(g_tinst.what, sizeof g_tinst.what, "%s", what);
	g_tinst.step++;
}

static void put32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static Result open_ext(FS_Archive *arc, u32 id)
{
	u32 path[3] = { MEDIATYPE_SD, id, 0 };
	FS_Path p = { PATH_BINARY, sizeof path, path };
	return FSUSER_OpenArchive(arc, ARCHIVE_EXTDATA, p);
}

// Opens the region's extdata; falls back to any region (region-changed consoles).
static Result open_region_ext(FS_Archive *arc, const u32 *ids, int region)
{
	if (region >= 0 && region < 7 && R_SUCCEEDED(open_ext(arc, ids[region]))) return 0;
	for (int i = 0; i < 7; i++)
		if (R_SUCCEEDED(open_ext(arc, ids[i]))) return 0;
	return -1;
}

// Reads one zip entry (top level of the zip). NULL if missing.
static u8 *zip_read(unzFile uz, const char *name, u32 max, u32 *size, bool *too_big)
{
	*size = 0;
	if (unzLocateFile(uz, name, 2) != UNZ_OK) return NULL;
	unz_file_info64 info;
	if (unzGetCurrentFileInfo64(uz, &info, NULL, 0, NULL, 0, NULL, 0) != UNZ_OK) return NULL;
	if (info.uncompressed_size > max) { *too_big = true; return NULL; }
	u32 sz = (u32)info.uncompressed_size;
	u8 *buf = malloc(sz ? sz : 1);
	if (!buf) return NULL;
	if (unzOpenCurrentFile(uz) != UNZ_OK) { free(buf); return NULL; }
	int got = unzReadCurrentFile(uz, buf, sz);
	unzCloseCurrentFile(uz);
	if (got < 0 || (u32)got != sz) { free(buf); return NULL; }
	*size = sz;
	return buf;
}

static Result open_rw(FS_Archive arc, const char *name, u32 create_size, Handle *h)
{
	FS_Path p = fsMakePath(PATH_ASCII, name);
	Result r = FSUSER_OpenFile(h, arc, p, FS_OPEN_READ | FS_OPEN_WRITE, 0);
	if (R_FAILED(r) && create_size) {
		FSUSER_CreateFile(arc, p, 0, create_size);
		r = FSUSER_OpenFile(h, arc, p, FS_OPEN_READ | FS_OPEN_WRITE, 0);
	}
	return r;
}

// Writes data at an offset in one go (HOME Menu reads only as many bytes as ThemeManage.bin says).
static bool write_at(FS_Archive arc, const char *name, u32 create_size, u32 off, const u8 *data, u32 len)
{
	Handle h = 0;
	if (R_FAILED(open_rw(arc, name, create_size, &h))) return false;
	u32 n = 0;
	bool ok = !len || (R_SUCCEEDED(FSFILE_Write(h, &n, off, data, len, FS_WRITE_FLUSH)) && n == len);
	FSFILE_Close(h);
	return ok;
}

static void backup_savedata(const u8 *buf, u32 size)
{
	struct stat st;
	if (stat(BACKUP_DIR "/SaveData.dat", &st) == 0) return;   // keep the very first one
	mkdir(BACKUP_DIR, 0777);
	FILE *f = fopen(BACKUP_DIR "/SaveData.dat", "wb");
	if (!f) return;
	fwrite(buf, 1, size, f);
	fclose(f);
}

typedef struct { u8 *body, *bgm; u32 body_size, bgm_size; } ThemeData;

// A theme/splash is either a zip or an unpacked folder (as Anemone3DS and others leave them in /Themes).
typedef struct { unzFile uz; char dir[256]; } Src;
static bool src_open(Src *s, const char *path)
{
	memset(s, 0, sizeof *s);
	struct stat st;
	if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) { snprintf(s->dir, sizeof s->dir, "%s", path); return true; }
	s->uz = zip_open_fast(path);
	return s->uz != NULL;
}
static void src_close(Src *s) { if (s->uz) unzClose(s->uz); s->uz = NULL; }
static u8 *src_read(Src *s, const char *name, u32 max, u32 *size, bool *too_big)
{
	if (s->uz) return zip_read(s->uz, name, max, size, too_big);
	*size = 0;
	char f[320];
	snprintf(f, sizeof f, "%s/%s", s->dir, name);
	FILE *fp = fopen(f, "rb");
	if (!fp) return NULL;
	fseek(fp, 0, SEEK_END);
	long n = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (n < 0 || (u32)n > max) { fclose(fp); *too_big = n > 0; return NULL; }
	u8 *buf = malloc(n ? n : 1);
	if (buf && fread(buf, 1, n, fp) != (size_t)n) { free(buf); buf = NULL; }
	fclose(fp);
	if (buf) *size = n;
	return buf;
}

static bool read_theme(const char *path, ThemeData *t, bool want_body, bool want_bgm)
{
	memset(t, 0, sizeof *t);
	bool too_big = false;
	Src src;
	LightLock_Lock(&g_sdlk);
	if (!src_open(&src, path)) { LightLock_Unlock(&g_sdlk); fail("Couldn't open the theme"); return false; }
	if (want_body) {
		t->body = src_read(&src, "body_LZ.bin", BODY_MAX, &t->body_size, &too_big);
		if (!t->body) { src_close(&src); LightLock_Unlock(&g_sdlk); fail(too_big ? "Theme body is too large for the HOME Menu" : "This theme has no body_LZ.bin"); return false; }
	}
	too_big = false;
	if (want_bgm) t->bgm = src_read(&src, "bgm.bcstm", BGM_MAX, &t->bgm_size, &too_big);
	src_close(&src);
	LightLock_Unlock(&g_sdlk);
	if (too_big) { free(t->body); t->body = NULL; fail("Theme music is too large (over 3.3 MB) - the HOME Menu can't play it"); return false; }
	if (!want_body && !t->bgm) { fail("This theme has no music (bgm.bcstm)"); return false; }
	return true;
}

static void theme_thread(void *arg)
{
	bool shuffle = arg != NULL;
	u8 *save = NULL, *manage = NULL;
	FS_Archive home = 0, theme = 0;
	Handle h = 0;
	ThemeData td[SHUFFLE_MAX];
	memset(td, 0, sizeof td);
	t_last = osGetTime();

	// ---- open HOME Menu + theme extdata for this console's region
	doing("Opening the HOME Menu data...");
	u8 region = 0xFF;
	if (R_SUCCEEDED(cfguInit())) { CFGU_SecureInfoGetRegion(&region); cfguExit(); }
	if (open_region_ext(&home, HOME_IDS, region) != 0) { fail("Couldn't open the HOME Menu data"); goto out; }
	if (open_region_ext(&theme, THEME_IDS, region) != 0) {
		fail("No theme data yet. In HOME Menu theme settings, pick any built-in theme once, then try again.");
		goto out;
	}
	if (R_FAILED(open_rw(home, "/SaveData.dat", 0, &h))) { fail("Couldn't open HOME Menu SaveData.dat"); goto out; }
	u64 ssz = 0;
	FSFILE_GetSize(h, &ssz);
	if (ssz < 0x1420 || ssz > 0x10000) { fail("HOME Menu SaveData.dat has an unexpected size"); goto out; }
	save = malloc(ssz);
	u32 n = 0;
	if (!save || R_FAILED(FSFILE_Read(h, &n, 0, save, ssz)) || n != ssz) { fail("Couldn't read SaveData.dat"); goto out; }
	FSFILE_Close(h); h = 0;
	backup_savedata(save, ssz);
	tstep("open extdata + SaveData");

	manage = calloc(1, MANAGE_SIZE);
	if (!manage) { fail("Out of memory"); goto out; }
	if (R_SUCCEEDED(open_rw(theme, "/ThemeManage.bin", MANAGE_SIZE, &h))) { FSFILE_Read(h, &n, 0, manage, MANAGE_SIZE); FSFILE_Close(h); h = 0; }
	if (shuffle || t_mode != TM_BGMONLY) memset(manage, 0, 8);
	manage[0] = 1;
	manage[0x10] = 0xFF;
	manage[0x14] = 0x01;
	manage[0x18] = 0xFF;
	manage[0x1D] = 0x02;
	if (shuffle || t_mode != TM_BGMONLY) {
		memset(manage + 0x338, 0, 4 * SHUFFLE_MAX);   // shuffle body sizes
		memset(manage + 0x360, 0, 4 * SHUFFLE_MAX);   // shuffle BGM sizes
	}

	if (!shuffle && t_mode == TM_BGMONLY) {
		// only swap the music of the custom theme that's on now
		u32 cur_body = manage[0x08] | manage[0x09] << 8 | manage[0x0A] << 16 | (u32)manage[0x0B] << 24;
		if (save[0x13BD] != 3 || save[0x141B] || !cur_body) { fail("Music only works on top of a custom theme. Install a theme first, then its music."); goto out; }
		doing("Unpacking the music...");
		if (!read_theme(paths[0], &td[0], false, true)) goto out;
		doing("Writing the music...");
		if (!write_at(theme, "/BgmCache.bin", BGM_MAX, 0, td[0].bgm, td[0].bgm_size)) { fail("Couldn't write BgmCache.bin"); goto out; }
		put32(manage + 0x0C, td[0].bgm_size);
		doing("Finishing up...");
		if (!write_at(theme, "/ThemeManage.bin", MANAGE_SIZE, 0, manage, MANAGE_SIZE)) { fail("Couldn't write ThemeManage.bin"); goto out; }
		snprintf(g_tinst.msg, sizeof g_tinst.msg, "Music installed");
		g_tinst.state = TI_DONE;
		goto out;
	}
	// ---- theme files first, so a failure never leaves HOME Menu pointing at a half-written theme
	memset(save + 0x13B8, 0, 8);        // current theme entry
	memset(save + 0x13C0, 0, 8 * 10);   // shuffle theme entries
	memset(save + 0x1410, 0, 10);       // shuffle BGM flags
	if (!shuffle) {
		doing("Unpacking the theme...");
		if (!read_theme(paths[0], &td[0], true, t_mode != TM_NOBGM)) goto out;
		tstep("read zip");
		doing("Writing the theme...");
		if (!write_at(theme, "/BodyCache.bin", BODY_MAX, 0, td[0].body, td[0].body_size)) { fail("Couldn't write BodyCache.bin"); goto out; }
		tstep("BodyCache");
		doing(td[0].bgm_size ? "Writing the music..." : "No music...");
		if (!write_at(theme, "/BgmCache.bin", BGM_MAX, 0, td[0].bgm, td[0].bgm_size)) { fail("Couldn't write BgmCache.bin"); goto out; }
		tstep("BgmCache");
		put32(manage + 0x08, td[0].body_size);
		put32(manage + 0x0C, td[0].bgm_size);
		save[0x13B8] = 0xFF;            // index: the extdata theme
		save[0x13BD] = 3;               // type: extdata (custom) theme
		save[0x141B] = 0;               // shuffle off
	} else {
		put32(manage + 0x08, 0);
		put32(manage + 0x0C, 0);
		for (int i = 0; i < npaths; i++) {
			char w[64];
			snprintf(w, sizeof w, "Theme %d of %d: unpacking...", i + 1, npaths);
			doing(w);
			if (!read_theme(paths[i], &td[i], true, true)) goto out;
			snprintf(w, sizeof w, "Theme %d of %d: writing...", i + 1, npaths);
			doing(w);
			char bgm_name[32];
			snprintf(bgm_name, sizeof bgm_name, "/BgmCache_%02d.bin", i);
			if (!write_at(theme, "/BodyCache_rd.bin", BODY_MAX * SHUFFLE_MAX, BODY_MAX * i, td[i].body, td[i].body_size) ||
			    !write_at(theme, bgm_name, BGM_MAX, 0, td[i].bgm, td[i].bgm_size)) {
				fail("Couldn't write the shuffle theme data");
				goto out;
			}
			put32(manage + 0x338 + 4 * i, td[i].body_size);
			put32(manage + 0x360 + 4 * i, td[i].bgm_size);
			save[0x13C0 + 8 * i] = i;         // index in the shuffle cache
			save[0x13C0 + 8 * i + 5] = 3;     // type: extdata theme
			save[0x1410 + i] = td[i].bgm_size ? 1 : 0;
			free(td[i].body); free(td[i].bgm);
			td[i].body = td[i].bgm = NULL;
			tstep("shuffle theme");
		}
		save[0x141B] = 1;               // shuffle on
	}

	doing("Finishing up...");
	if (!write_at(theme, "/ThemeManage.bin", MANAGE_SIZE, 0, manage, MANAGE_SIZE)) { fail("Couldn't write ThemeManage.bin"); goto out; }
	// ---- finally point HOME Menu at it
	if (!write_at(home, "/SaveData.dat", 0, 0, save, ssz)) { fail("Couldn't write SaveData.dat"); goto out; }
	tstep("ThemeManage + SaveData");
	snprintf(g_tinst.msg, sizeof g_tinst.msg, shuffle ? "Shuffle installed" : "Theme installed");
	g_tinst.state = TI_DONE;

out:
	if (h) FSFILE_Close(h);
	if (home) FSUSER_CloseArchive(home);
	if (theme) FSUSER_CloseArchive(theme);
	for (int i = 0; i < SHUFFLE_MAX; i++) { free(td[i].body); free(td[i].bgm); }
	free(save); free(manage);
	running = false;
}

// Luma3DS shows sdmc:/luma/splash.bin (top) and splashbottom.bin (bottom) at boot.
static bool write_file(const char *path, const u8 *d, u32 n)
{
	FILE *f = fopen(path, "wb");
	if (!f) return false;
	bool ok = fwrite(d, 1, n, f) == n;
	fclose(f);
	if (!ok) remove(path);
	return ok;
}

static void splash_thread(void *arg)
{
	(void)arg;
	u8 *top = NULL, *bot = NULL;
	u32 tn = 0, bn = 0;
	bool big = false;
	t_last = osGetTime();
	doing("Unpacking the splash...");
	Src src;
	LightLock_Lock(&g_sdlk);
	if (!src_open(&src, paths[0])) { LightLock_Unlock(&g_sdlk); fail("Couldn't open the splash"); goto out; }
	top = src_read(&src, "splash.bin", 0x80000, &tn, &big);
	bot = src_read(&src, "splashbottom.bin", 0x80000, &bn, &big);
	src_close(&src);
	LightLock_Unlock(&g_sdlk);
	if (!top && !bot) { fail("This zip has no splash.bin or splashbottom.bin"); goto out; }
	doing("Writing to /luma/...");
	mkdir("sdmc:/luma", 0777);
	// a missing half is removed, so an old splash doesn't stay paired with the new one
	if (top) { if (!write_file("sdmc:/luma/splash.bin", top, tn)) { fail("Couldn't write sdmc:/luma/splash.bin"); goto out; } }
	else remove("sdmc:/luma/splash.bin");
	if (bot) { if (!write_file("sdmc:/luma/splashbottom.bin", bot, bn)) { fail("Couldn't write sdmc:/luma/splashbottom.bin"); goto out; } }
	else remove("sdmc:/luma/splashbottom.bin");
	tstep("splash");
	snprintf(g_tinst.msg, sizeof g_tinst.msg, "Splash installed");
	g_tinst.state = TI_DONE;
out:
	free(top); free(bot);
	running = false;
}

bool theme_install_busy(void) { return running; }

// The installer thread is made once at startup and waits for jobs, so starting an install can
// never fail for lack of memory later on.
static LightEvent job_ev;
static ThreadFunc job_fn;
static void *job_arg;
static volatile bool job_quit;
static Thread job_th;

static void job_loop(void *arg)
{
	(void)arg;
	for (;;) {
		LightEvent_Wait(&job_ev);
		if (job_quit) break;
		if (job_fn) job_fn(job_arg);
	}
}

void theme_install_init(void)
{
	LightEvent_Init(&job_ev, RESET_ONESHOT);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	job_th = threadCreate(job_loop, NULL, 32 * 1024, prio - 1, -2, false);   // above the UI: it's short
}

void theme_install_exit(void)
{
	if (!job_th) return;
	job_quit = true;
	LightEvent_Signal(&job_ev);
	threadJoin(job_th, 5000000000ULL);
	threadFree(job_th);
	job_th = NULL;
}

void app_free_memory(void);   // main.c: drops the picture caches (they reload as needed)

static void start(int job, ThreadFunc fn, void *arg, int steps, const char *hex, const char *name)
{
	if (running) return;
	if (th) { threadJoin(th, U64_MAX); threadFree(th); th = NULL; }
	g_tinst.job = job;
	snprintf(g_tinst.hex, sizeof g_tinst.hex, "%s", hex ? hex : "");
	snprintf(g_tinst.name, sizeof g_tinst.name, "%s", name ? name : "");
	g_tinst.msg[0] = g_tinst.what[0] = 0;
	g_tinst.step = 0;
	g_tinst.steps = steps;
	g_tinst.state = TI_BUSY;
	if (job != TJ_SPLASH) aptSetHomeAllowed(false);   // never let HOME Menu run while its theme files are being written
	running = true;
	app_free_memory();   // room for the theme's files (body + music can be ~5 MB)
	if (job_th) {
		job_fn = fn; job_arg = arg;
		LightEvent_Signal(&job_ev);
		return;
	}
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	th = threadCreate(fn, arg, 32 * 1024, prio - 1, -2, false);   // above the UI: it's short
	if (!th) th = threadCreate(fn, arg, 32 * 1024, prio + 1, -2, false);
	if (!th) {
		th = threadCreate(fn, arg, 32 * 1024, prio + 1, -2, false);
	}
	if (!th) { running = false; fail("Couldn't start the installer (out of memory)"); if (job != TJ_SPLASH) aptSetHomeAllowed(true); }
}

void theme_install_start(const char *path, const char *hex, const char *name, int mode)
{
	if (running) return;
	t_mode = mode;
	snprintf(paths[0], sizeof paths[0], "%s", path);
	npaths = 1;
	start(TJ_THEME, theme_thread, NULL, 5, hex, name);
}

void shuffle_install_start(const char *const *zip_paths, int n)
{
	if (running) return;
	if (n > SHUFFLE_MAX) n = SHUFFLE_MAX;
	for (int i = 0; i < n; i++) snprintf(paths[i], sizeof paths[i], "%s", zip_paths[i]);
	npaths = n;
	char name[48];
	snprintf(name, sizeof name, "Shuffle: %d themes", n);
	start(TJ_SHUFFLE, theme_thread, (void *)1, 2 + 2 * n, "", name);
}

void splash_install_start(const char *path, const char *hex, const char *name)
{
	if (running) return;
	snprintf(paths[0], sizeof paths[0], "%s", path);
	npaths = 1;
	start(TJ_SPLASH, splash_thread, NULL, 2, hex, name);
}

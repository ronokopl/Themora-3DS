// Single-theme installer: writes a theme into the HOME Menu theme extdata and selects it.
// Uses the publicly documented layout (3dbrew: Home Menu SaveData.dat, ThemeManage.bin,
// BodyCache.bin, BgmCache.bin). Independent implementation.
#include "install.h"
#include <minizip/unzip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "store.h"

ThemeInstall g_tinst;

#define BODY_MAX 0x150000
#define BGM_MAX 0x337000
#define MANAGE_SIZE 0x800
#define BACKUP_DIR APP_DIR "/theme_backup"

// per region: JPN, USA, EUR, AUS(=EUR), CHN, KOR, TWN
static const u32 HOME_IDS[7] = { 0x82, 0x8f, 0x98, 0x98, 0xa1, 0xa9, 0xb1 };
static const u32 THEME_IDS[7] = { 0x2cc, 0x2cd, 0x2ce, 0x2ce, 0x2cf, 0x2d0, 0x2d1 };

static Thread th;
static volatile bool running;
static char zip_path[300];

static void fail(const char *m)
{
	snprintf(g_tinst.msg, sizeof g_tinst.msg, "%s", m);
	g_tinst.state = TI_FAIL;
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

// Reads one zip entry (any folder depth not supported, same as the download check). NULL if missing.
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

// Writes data and zero-fills the rest of a fixed-size cache file (extdata files can't grow).
static bool write_padded(Handle h, const u8 *data, u32 len, u32 total)
{
	static u8 zero[0x10000];
	u32 n = 0;
	u64 fsz = 0;
	if (R_SUCCEEDED(FSFILE_GetSize(h, &fsz)) && fsz && fsz < total) total = (u32)fsz;
	if (len > total) return false;
	if (len && (R_FAILED(FSFILE_Write(h, &n, 0, data, len, 0)) || n != len)) return false;
	for (u32 o = len; o < total;) {
		u32 want = total - o < sizeof zero ? total - o : sizeof zero;
		if (R_FAILED(FSFILE_Write(h, &n, o, zero, want, 0)) || n != want) return false;
		o += want;
	}
	return R_SUCCEEDED(FSFILE_Flush(h));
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

static void install_thread(void *arg)
{
	(void)arg;
	u8 *body = NULL, *bgm = NULL, *save = NULL, *manage = NULL;
	u32 body_size = 0, bgm_size = 0;
	FS_Archive home = 0, theme = 0;
	Handle h = 0;
	bool too_big = false;

	// ---- read the theme files from the zip
	unzFile uz = unzOpen64(zip_path);
	if (!uz) { fail("Couldn't open the theme zip"); goto out; }
	body = zip_read(uz, "body_LZ.bin", BODY_MAX, &body_size, &too_big);
	if (!body) { unzClose(uz); fail(too_big ? "Theme body is too large for the HOME Menu" : "This zip has no body_LZ.bin"); goto out; }
	too_big = false;
	bgm = zip_read(uz, "bgm.bcstm", BGM_MAX, &bgm_size, &too_big);
	unzClose(uz);
	if (too_big) { fail("Theme music is too large (over 3.3 MB) - the HOME Menu can't play it"); goto out; }

	// ---- open HOME Menu + theme extdata for this console's region
	u8 region = 0xFF;
	if (R_SUCCEEDED(cfguInit())) { CFGU_SecureInfoGetRegion(&region); cfguExit(); }
	if (open_region_ext(&home, HOME_IDS, region) != 0) { fail("Couldn't open the HOME Menu data"); goto out; }
	if (open_region_ext(&theme, THEME_IDS, region) != 0) {
		fail("No theme data yet. In HOME Menu theme settings, pick any built-in theme once, then try again.");
		goto out;
	}

	// ---- SaveData.dat: select the "custom" theme slot, turn shuffle off
	if (R_FAILED(open_rw(home, "/SaveData.dat", 0, &h))) { fail("Couldn't open HOME Menu SaveData.dat"); goto out; }
	u64 ssz = 0;
	FSFILE_GetSize(h, &ssz);
	if (ssz < 0x1420 || ssz > 0x10000) { fail("HOME Menu SaveData.dat has an unexpected size"); goto out; }
	save = malloc(ssz);
	u32 n = 0;
	if (!save || R_FAILED(FSFILE_Read(h, &n, 0, save, ssz)) || n != ssz) { fail("Couldn't read SaveData.dat"); goto out; }
	backup_savedata(save, ssz);

	// ---- theme files first, so a failure never leaves HOME Menu pointing at a half-written theme
	FSFILE_Close(h); h = 0;
	if (R_FAILED(open_rw(theme, "/BodyCache.bin", BODY_MAX, &h)) || !write_padded(h, body, body_size, BODY_MAX)) {
		fail("Couldn't write BodyCache.bin");
		goto out;
	}
	FSFILE_Close(h); h = 0;
	if (R_FAILED(open_rw(theme, "/BgmCache.bin", BGM_MAX, &h)) || !write_padded(h, bgm, bgm_size, BGM_MAX)) {
		fail("Couldn't write BgmCache.bin");
		goto out;
	}
	FSFILE_Close(h); h = 0;

	manage = calloc(1, MANAGE_SIZE);
	if (!manage) { fail("Out of memory"); goto out; }
	if (R_FAILED(open_rw(theme, "/ThemeManage.bin", MANAGE_SIZE, &h))) { fail("Couldn't open ThemeManage.bin"); goto out; }
	FSFILE_Read(h, &n, 0, manage, MANAGE_SIZE);
	memset(manage, 0, 8);
	manage[0] = 1;
	put32(manage + 0x08, body_size);
	put32(manage + 0x0C, bgm_size);
	manage[0x10] = 0xFF;
	manage[0x14] = 0x01;
	manage[0x18] = 0xFF;
	manage[0x1D] = 0x02;
	memset(manage + 0x338, 0, 4);   // shuffle sizes
	memset(manage + 0x340, 0, 4);
	memset(manage + 0x360, 0, 4);
	memset(manage + 0x368, 0, 4);
	if (R_FAILED(FSFILE_Write(h, &n, 0, manage, MANAGE_SIZE, FS_WRITE_FLUSH)) || n != MANAGE_SIZE) { fail("Couldn't write ThemeManage.bin"); goto out; }
	FSFILE_Close(h); h = 0;

	// ---- finally point HOME Menu at it
	memset(save + 0x13B8, 0, 8);        // current theme entry
	save[0x13B8] = 0xFF;                // index: the extdata theme
	save[0x13BD] = 3;                   // type: extdata (custom) theme
	memset(save + 0x13C0, 0, 8 * 10);   // shuffle theme entries
	memset(save + 0x1410, 0, 10);       // shuffle BGM flags
	save[0x141B] = 0;                   // shuffle off
	if (R_FAILED(open_rw(home, "/SaveData.dat", 0, &h)) ||
	    R_FAILED(FSFILE_Write(h, &n, 0, save, ssz, FS_WRITE_FLUSH)) || n != ssz) {
		fail("Couldn't write SaveData.dat");
		goto out;
	}

	snprintf(g_tinst.msg, sizeof g_tinst.msg, "Theme installed");
	g_tinst.state = TI_DONE;

out:
	if (h) FSFILE_Close(h);
	if (home) FSUSER_CloseArchive(home);
	if (theme) FSUSER_CloseArchive(theme);
	free(body); free(bgm); free(save); free(manage);
	running = false;
}

bool theme_install_busy(void) { return running; }

void theme_install_start(const char *path, const char *hex)
{
	if (running) return;
	if (th) { threadJoin(th, U64_MAX); threadFree(th); th = NULL; }
	snprintf(zip_path, sizeof zip_path, "%s", path);
	snprintf(g_tinst.hex, sizeof g_tinst.hex, "%s", hex ? hex : "");
	g_tinst.msg[0] = 0;
	g_tinst.state = TI_BUSY;
	aptSetHomeAllowed(false);   // never let HOME Menu run while its theme files are being written
	running = true;
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	th = threadCreate(install_thread, NULL, 32 * 1024, prio + 2, -2, false);
	if (!th) { running = false; fail("Couldn't start the installer"); aptSetHomeAllowed(true); }
}

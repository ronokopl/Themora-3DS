// Included by main.c (uses its screens, lists and helpers).
// Extras: ratings, your own tags, followed creators, recently viewed, shuffle sets, duplicate
// finder, storage view, theme roulette, theme of the day, seasonal picks, random boot splash,
// share by QR code, achievements and bug reports.
#include <jansson.h>
#include <ctype.h>

// ================================================================ LIBRARY (one small file)
// library.txt keeps everything above in one file. It's written by the API worker when nothing
// is loading (lib_flush), never while you wait: making/growing files is slow on some SD cards.
#define LIB_FILE APP_DIR "/library.txt"
#define LIB_MAX 1500
typedef struct { char key[16]; s8 rating; u16 tags; bool nodup; } LibItem;   // key "<kind>:<hex>"
static LibItem lib_it[LIB_MAX];
static int lib_n;
#define FOLLOW_MAX 50
static char lib_follow[FOLLOW_MAX][48];
static int lib_nfollow;
#define SETS_MAX 20
typedef struct { char name[32]; char hex[SHUFFLE_MAX][12]; int n; } ShufSet;
static ShufSet lib_sets[SETS_MAX];
static int lib_nsets;
static const char *const CN_KEY[CN_COUNT] = { "dl", "inst", "shuf", "roul", "totd", "share", "bug", "view", "season" };
static int lib_cnt[CN_COUNT];
static u32 lib_ach;              // unlocked achievements (bits)
static bool lib_rsplash;         // random boot splash each launch
static int lib_totd_day;         // last day the theme of the day was opened
#define RECENT_MAX 40
static List g_recent = { NULL, 0, APP_DIR "/recent.txt" };   // (kept in library.txt)
static LightLock lib_lk = 1;
static volatile bool lib_dirty;
static volatile u64 lib_dirty_at;

static const char *const TAG_NAME[] = { "Cute", "Dark", "Anime", "Games", "Minimal", "Nature", "Cozy", "Retro",
                                        "Pixel art", "Seasonal", "Colourful", "Music" };
#define NTAGS (int)(sizeof TAG_NAME / sizeof TAG_NAME[0])

static void lib_touch(void) { lib_dirty = true; lib_dirty_at = osGetTime(); }

static LibItem *lib_find(int k, const char *hex, bool make)
{
	char key[16];
	snprintf(key, sizeof key, "%d:%s", k, hex);
	for (int i = 0; i < lib_n; i++) if (!strcmp(lib_it[i].key, key)) return &lib_it[i];
	if (!make || lib_n >= LIB_MAX) return NULL;
	LibItem *it = &lib_it[lib_n++];
	memset(it, 0, sizeof *it);
	snprintf(it->key, sizeof it->key, "%s", key);
	return it;
}

static int lib_rating(int k, const char *hex) { LibItem *it = lib_find(k, hex, false); return it ? it->rating : 0; }
static u16 lib_tags(int k, const char *hex) { LibItem *it = lib_find(k, hex, false); return it ? it->tags : 0; }
static bool lib_nodup(int k, const char *hex) { LibItem *it = lib_find(k, hex, false); return it && it->nodup; }

static int lib_follow_find(const char *c)
{
	for (int i = 0; i < lib_nfollow; i++) if (!strcasecmp(lib_follow[i], c)) return i;
	return -1;
}

static void lib_count(int id) { if (id >= 0 && id < CN_COUNT) { lib_cnt[id]++; lib_touch(); } }

static void lib_load(void)
{
	g_recent.e = calloc(RECENT_MAX + 1, sizeof(Entry));
	FILE *f = fopen(LIB_FILE, "r");
	if (!f) return;
	static char line[1200];
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *tab = strchr(line, '\t');
		if (!tab) continue;
		*tab = 0;
		char *v = tab + 1;
		if (!strcmp(line, "item") && lib_n < LIB_MAX) {
			LibItem *it = &lib_it[lib_n];
			int r = 0, t = 0, d = 0;
			char key[16];
			if (sscanf(v, "%15s %d %d %d", key, &r, &t, &d) == 4) {
				snprintf(it->key, sizeof it->key, "%s", key);
				it->rating = r; it->tags = t; it->nodup = d;
				lib_n++;
			}
		} else if (!strcmp(line, "follow") && lib_nfollow < FOLLOW_MAX) {
			snprintf(lib_follow[lib_nfollow++], 48, "%s", v);
		} else if (!strcmp(line, "set") && lib_nsets < SETS_MAX) {
			ShufSet *s = &lib_sets[lib_nsets];
			memset(s, 0, sizeof *s);
			char *t2 = strchr(v, '\t');
			if (!t2) continue;
			*t2 = 0;
			snprintf(s->name, sizeof s->name, "%s", v);
			for (char *h = strtok(t2 + 1, ","); h && s->n < SHUFFLE_MAX; h = strtok(NULL, ","))
				snprintf(s->hex[s->n++], 12, "%s", h);
			if (s->n >= 2) lib_nsets++;
		} else if (!strcmp(line, "cnt")) {
			char k[16]; int n = 0;
			if (sscanf(v, "%15s %d", k, &n) == 2)
				for (int i = 0; i < CN_COUNT; i++) if (!strcmp(k, CN_KEY[i])) lib_cnt[i] = n;
		} else if (!strcmp(line, "ach")) {
			lib_ach = (u32)strtoul(v, NULL, 16);
		} else if (!strcmp(line, "rsplash")) {
			lib_rsplash = atoi(v) != 0;
		} else if (!strcmp(line, "totd")) {
			lib_totd_day = atoi(v);
		} else if (!strcmp(line, "recent") && g_recent.e && g_recent.n < RECENT_MAX) {
			// kind, hex, name, creator, thumb, path, time
			Entry *e = &g_recent.e[g_recent.n];
			memset(e, 0, sizeof *e);
			char *fld[7] = { 0 };
			int nf = 0;
			char *p = v;
			while (nf < 7) { fld[nf++] = p; char *q = strchr(p, '\t'); if (!q) break; *q = 0; p = q + 1; }
			if (nf < 7) continue;
			e->kind = atoi(fld[0]);
			snprintf(e->hex, sizeof e->hex, "%s", fld[1]);
			snprintf(e->name, sizeof e->name, "%s", fld[2]);
			snprintf(e->creator, sizeof e->creator, "%s", fld[3]);
			snprintf(e->thumb, sizeof e->thumb, "%s", fld[4]);
			snprintf(e->path, sizeof e->path, "%s", fld[5]);
			e->time = strtoull(fld[6], NULL, 10);
			g_recent.n++;
		}
	}
	fclose(f);
}

// Writes library.txt (API worker, when nothing is loading; and at exit)
static void lib_flush(void)
{
	if (!lib_dirty) return;
	size_t cap = 64 * 1024 + (size_t)lib_n * 40 + (size_t)g_recent.n * 800, o = 0;
	char *b = malloc(cap);
	if (!b) return;
	LightLock_Lock(&lib_lk);
	lib_dirty = false;
#define PUT(...) do { if (o < cap) o += snprintf(b + o, cap - o, __VA_ARGS__); } while (0)
	for (int i = 0; i < lib_n; i++)
		if (lib_it[i].rating || lib_it[i].tags || lib_it[i].nodup)
			PUT("item\t%s %d %d %d\n", lib_it[i].key, lib_it[i].rating, lib_it[i].tags, lib_it[i].nodup);
	for (int i = 0; i < lib_nfollow; i++) PUT("follow\t%s\n", lib_follow[i]);
	for (int i = 0; i < lib_nsets; i++) {
		PUT("set\t%s\t", lib_sets[i].name);
		for (int j = 0; j < lib_sets[i].n; j++) PUT("%s%s", j ? "," : "", lib_sets[i].hex[j]);
		PUT("\n");
	}
	for (int i = 0; i < CN_COUNT; i++) if (lib_cnt[i]) PUT("cnt\t%s %d\n", CN_KEY[i], lib_cnt[i]);
	PUT("ach\t%lx\nrsplash\t%d\ntotd\t%d\n", (unsigned long)lib_ach, lib_rsplash, lib_totd_day);
	for (int i = 0; i < g_recent.n; i++) {
		Entry *e = &g_recent.e[i];
		PUT("recent\t%d\t%s\t%s\t%s\t%s\t%s\t%llu\n", e->kind, e->hex, e->name, e->creator, e->thumb, e->path, (unsigned long long)e->time);
	}
#undef PUT
	LightLock_Unlock(&lib_lk);
	if (o > cap) o = cap;
	FILE *f = fopen(LIB_FILE, "w");
	if (f) { fwrite(b, 1, o, f); fclose(f); }
	free(b);
}

// called by the API worker when it's idle
static void lib_idle_save(void)
{
	if (lib_dirty && osGetTime() > lib_dirty_at + 1500 && osGetTime() > g_load_busy_at + 2000 && !theme_install_busy()) lib_flush();
}

// ================================================================ ACHIEVEMENTS
typedef struct { const char *name, *desc; int what, need; } Ach;
enum { AW_HAVE = 100, AW_RATED, AW_TAGGED, AW_FOLLOWS, AW_SETS };
static const Ach ACH[] = {
	{ "Starter pack",      "Have 1 theme, splash or badge set",       AW_HAVE, 1 },
	{ "Collector",         "Have 25 items",                           AW_HAVE, 25 },
	{ "Hoarder",           "Have 100 items",                          AW_HAVE, 100 },
	{ "Fresh look",        "Install a theme or splash",               CN_INST, 1 },
	{ "Interior designer", "Install 10 times",                        CN_INST, 10 },
	{ "Shuffler",          "Install a theme shuffle",                 CN_SHUF, 1 },
	{ "Set designer",      "Save a shuffle set",                      AW_SETS, 1 },
	{ "Critic",            "Rate 5 of your themes",                   AW_RATED, 5 },
	{ "Organiser",         "Tag 5 of your themes",                    AW_TAGGED, 5 },
	{ "Fan",               "Follow a creator",                        AW_FOLLOWS, 1 },
	{ "Feeling lucky",     "Spin the theme roulette",                 CN_ROUL, 1 },
	{ "Daily visitor",     "Open the theme of the day on 3 days",     CN_TOTD, 3 },
	{ "In season",         "Open the seasonal picks",                 CN_SEASON, 1 },
	{ "Sharing is caring", "Share a theme by QR code",                CN_SHARE, 1 },
	{ "Window shopper",    "Look at 50 themes",                       CN_VIEW, 50 },
	{ "Bug hunter",        "Send a bug report",                       CN_BUG, 1 },
};
#define NACH (int)(sizeof ACH / sizeof ACH[0])

static int ach_value(const Ach *a)
{
	int n = 0;
	switch (a->what) {
	case AW_HAVE: return g_hist.n;
	case AW_RATED: for (int i = 0; i < lib_n; i++) n += lib_it[i].rating > 0; return n;
	case AW_TAGGED: for (int i = 0; i < lib_n; i++) n += lib_it[i].tags != 0; return n;
	case AW_FOLLOWS: return lib_nfollow;
	case AW_SETS: return lib_nsets;
	default: return a->what < CN_COUNT ? lib_cnt[a->what] : 0;
	}
}

static int ach_done_count(void) { int n = 0; for (int i = 0; i < NACH; i++) n += (lib_ach >> i) & 1; return n; }

// (main loop, now and then) unlocks at most one per call, with a toast
static void ach_check(void)
{
	static u64 last;
	if (osGetTime() - last < 700) return;
	last = osGetTime();
	for (int i = 0; i < NACH; i++) {
		if ((lib_ach >> i) & 1) continue;
		if (ach_value(&ACH[i]) >= ACH[i].need) {
			lib_ach |= 1u << i;
			lib_touch();
			char m[96];
			snprintf(m, sizeof m, "Achievement: %s!", ACH[i].name);
			toast(m, C_AMBER);
			sfx_play(S_DONE);
			return;
		}
	}
}

// ================================================================ RECENTLY VIEWED
static void recent_add(const Item *it)
{
	if (!g_recent.e || !it->hex[0]) return;
	Entry e;
	memset(&e, 0, sizeof e);
	int h = list_find(&g_hist, it->kind, it->hex);
	if (h >= 0) e = g_hist.e[h];   // (has its file and picture)
	else {
		e.kind = it->kind;
		snprintf(e.hex, sizeof e.hex, "%s", it->hex);
		snprintf(e.name, sizeof e.name, "%s", it->name);
		snprintf(e.creator, sizeof e.creator, "%s", it->creator);
		if (strncmp(it->thumb, "list:", 5) && strncmp(it->thumb, "zip:", 4)) snprintf(e.thumb, sizeof e.thumb, "%s", it->thumb);
	}
	e.time = (u64)time(NULL);
	LightLock_Lock(&lib_lk);
	list_add(&g_recent, &e);
	if (g_recent.n > RECENT_MAX) g_recent.n = RECENT_MAX;
	LightLock_Unlock(&lib_lk);
	lib_count(CN_VIEW);
}

// ================================================================ SHARE (QR code)
static bool xqr_on;
static uint8_t xqr[QR_MAX * QR_MAX];
static int xqr_n;
static char xqr_url[200];

static bool share_url(const Item *it, char *out, size_t cap)
{
	if (it->hex[0] == '~' || !it->hex[0]) return false;
	if (it->hex[0] == 'P') { snprintf(out, cap, "https://themeplaza.art/item/%s", it->hex + 1); return true; }
	static const char *const K[3] = { "themes", "splashes", "badges" };
	snprintf(out, cap, "https://themezer.net/3ds/%s/%s", K[it->kind >= 0 && it->kind < 3 ? it->kind : 0], it->hex);
	return true;
}

static void share_open(const Item *it)
{
	if (!share_url(it, xqr_url, sizeof xqr_url)) { toast("Only themes from Themezer or Theme Plaza can be shared", C_AMBER); sfx_play(S_ERROR); return; }
	xqr_n = qr_encode(xqr_url, xqr);
	if (!xqr_n) { toast("Couldn't make the QR code", C_RED); return; }
	xqr_on = true;
	lib_count(CN_SHARE);
	sfx_play(S_OPEN);
}

static void share_draw(void)
{
	if (!xqr_on) return;
	rect(0, 0, 320, 240, C_SHADE);
	rrect(20, 10, 280, 220, 14, C_CARD);
	text(160, 16, 0.5f, C_TEXT, C2D_AlignCenter, "Scan to open this theme");
	float s = 150.0f / (xqr_n + 8);
	draw_qr(xqr, xqr_n, 160 - (xqr_n + 8) * s / 2, 36, s);
	text_fit(30, 192, 0.36f, C_DIM, 0, 260, xqr_url);
	text(160, 208, 0.42f, C_DIM, C2D_AlignCenter, "Tap or " G_B " to close");
}

// ================================================================ BROWSE SEARCHES (more like this, creators, seasons)
static void browse_search_for(int k, const char *q)
{
	if (!q || !q[0]) { toast("Nothing to search for", C_AMBER); sfx_play(S_ERROR); return; }
	if (bgm_state) stop_bgm();
	kind = k >= 0 && k < K_COUNT ? k : K_THEME;
	snprintf(filt[kind].query, sizeof filt[kind].query, "%s", q);
	page[kind] = 1;
	sel = 0;
	mode = M_BROWSE;
	request_search();
	char m[160];
	snprintf(m, sizeof m, "Searching: %s", q);
	toast(m, C_GREEN_L);
	sfx_play(S_OPEN);
}

static void more_like_this(const Item *it)
{
	char q[64] = "";
	if (it->tags[0]) {
		snprintf(q, sizeof q, "%s", it->tags);
		q[strcspn(q, ",")] = 0;
	} else if (it->creator[0]) snprintf(q, sizeof q, "%s", it->creator);
	else { snprintf(q, sizeof q, "%s", it->name); q[strcspn(q, " -_")] = 0; }
	browse_search_for(it->kind, q);
}

static void follow_toggle(const char *creator)
{
	if (!creator || !creator[0]) { toast("No creator for this one", C_AMBER); sfx_play(S_ERROR); return; }
	int i = lib_follow_find(creator);
	if (i >= 0) {
		memmove(lib_follow[i], lib_follow[i + 1], sizeof lib_follow[0] * (lib_nfollow - i - 1));
		lib_nfollow--;
		toast("Unfollowed", C_DIM);
		sfx_play(S_BACK);
	} else if (lib_nfollow < FOLLOW_MAX) {
		snprintf(lib_follow[lib_nfollow++], 48, "%s", creator);
		char m[96];
		snprintf(m, sizeof m, "Following %s (Menu > Extras)", creator);
		toast(m, C_GREEN_L);
		sfx_play(S_TOGGLE);
	}
	lib_touch();
}

static const char *season_query(const char **label)
{
	time_t t = time(NULL);
	struct tm *tm = localtime(&t);
	int m = tm ? tm->tm_mon : 0;
	static const char *const Q[12] = { "winter", "valentine", "spring", "spring", "flowers", "summer",
	                                   "summer", "beach", "autumn", "halloween", "autumn", "christmas" };
	static const char *const L[12] = { "Winter", "Valentine's", "Spring", "Spring", "Flowers", "Summer",
	                                   "Summer", "Beach", "Autumn", "Halloween", "Autumn", "Christmas" };
	if (label) *label = L[m];
	return Q[m];
}

// ================================================================ THEME OF THE DAY
static int today(void) { return (int)(time(NULL) / 86400); }

static void open_theme_of_day(int from)
{
	FILE *f = fopen(PLAZA_TOP_ROMFS, "rb");
	if (!f) { toast("No theme list", C_RED); return; }
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *d = malloc(n + 1);
	if (!d) { fclose(f); return; }
	fread(d, 1, n, f);
	fclose(f);
	json_error_t je;
	json_t *root = json_loadb(d, n, 0, &je);
	free(d);
	json_t *arr = json_object_get(json_object_get(root, "themes"), "most-downloaded");
	int cnt = json_is_array(arr) ? (int)json_array_size(arr) : 0;
	if (!cnt) { json_decref(root); toast("No theme list", C_RED); return; }
	u32 h = (u32)today() * 2654435761u;
	long long id = json_integer_value(json_array_get(arr, (h >> 7) % (u32)cnt));
	json_decref(root);
	if (lib_totd_day != today()) { lib_totd_day = today(); lib_count(CN_TOTD); }
	char hex[12];
	snprintf(hex, sizeof hex, "P%lld", id);
	open_detail_id(K_THEME, hex, "Theme of the day", from);
}

// ================================================================ RANDOM BOOT SPLASH
static bool rs_done;

// (main loop) once per launch, after the SD card scan
static void random_splash_tick(void)
{
	if (rs_done || !lib_rsplash) return;
	if (osGetTime() - tlog_t0 < 4000 || sc_running || theme_install_busy()) return;
	rs_done = true;
	int idx[LIST_MAX], n = 0;
	for (int i = 0; i < g_hist.n; i++) if (g_hist.e[i].kind == K_SPLASH && g_hist.e[i].path[0]) idx[n++] = i;
	if (n < 2) return;
	const Entry *e = &g_hist.e[idx[(osGetTime() * 2654435761u >> 9) % n]];
	g_quiet_install = true;
	snprintf(inst_name, sizeof inst_name, "%s", e->name);
	splash_install_start(e->path, e->hex, e->name);
}

// ================================================================ STORAGE
typedef struct { char name[64]; u64 size; } StBig;
static volatile int st_state;   // 0 not yet, 1 counting, 2 done
static u64 st_bytes[4];
static int st_items[4];
static StBig st_big[6];
static const char *const ST_DIR[4] = { "/Themes", "/Splashes", "/Badges", "/3ds/Themora/imgcache" };
static const char *const ST_NAME[4] = { "Themes", "Splashes", "Badge sets", "Picture cache" };

static void st_note_big(const char *name, u64 sz)
{
	int at = -1;
	for (int i = 0; i < 6; i++) if (sz > st_big[i].size) { at = i; break; }
	if (at < 0) return;
	memmove(&st_big[at + 1], &st_big[at], sizeof st_big[0] * (5 - at));
	snprintf(st_big[at].name, sizeof st_big[at].name, "%s", name);
	st_big[at].size = sz;
}

static u64 st_dir(FS_Archive arc, const char *path, int *items, bool sub, bool big)
{
	Handle h;
	u64 total = 0;
	if (R_FAILED(FSUSER_OpenDirectory(&h, arc, fsMakePath(PATH_ASCII, path)))) return 0;
	static FS_DirectoryEntry entb[2][16];   // (one per level: sub-folders are counted inside the loop)
	FS_DirectoryEntry *ent = entb[sub ? 0 : 1];
	u32 n = 0;
	char nm[200], p[300];
	while (R_SUCCEEDED(FSDIR_Read(h, &n, 16, ent)) && n) {
		for (u32 i = 0; i < n; i++) {
			ssize_t l = utf16_to_utf8((uint8_t *)nm, ent[i].name, sizeof nm - 1);
			nm[l > 0 ? l : 0] = 0;
			u64 sz = ent[i].fileSize;
			if (ent[i].attributes & FS_ATTRIBUTE_DIRECTORY) {
				if (!sub) continue;
				snprintf(p, sizeof p, "%s/%s", path, nm);
				sz = st_dir(arc, p, NULL, false, false);
			}
			total += sz;
			if (items) (*items)++;
			if (big) st_note_big(nm, sz);
		}
	}
	FSDIR_Close(h);
	return total;
}

static void storage_job(void *arg)
{
	(void)arg;
	FS_Archive arc;
	if (R_FAILED(FSUSER_OpenArchive(&arc, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")))) { st_state = 2; return; }
	memset(st_big, 0, sizeof st_big);
	for (int i = 0; i < 4; i++) {
		st_items[i] = 0;
		st_bytes[i] = st_dir(arc, ST_DIR[i], &st_items[i], i < 3, i < 3);
	}
	FSUSER_CloseArchive(arc);
	st_state = 2;
}

static void fmt_size(u64 b, char *o, size_t cap)
{
	if (b >= 1024ull * 1024 * 1024) snprintf(o, cap, "%.2f GB", b / 1073741824.0);
	else if (b >= 1024 * 1024) snprintf(o, cap, "%.1f MB", b / 1048576.0);
	else snprintf(o, cap, "%llu KB", (unsigned long long)(b / 1024));
}

// ================================================================ DUPLICATES
#define DUP_MAX 200
static int dup_idx[DUP_MAX], dup_grp[DUP_MAX], dup_n;

static void dupes_build(void)
{
	static char key[LIST_MAX][64];
	int n = g_hist.n < LIST_MAX ? g_hist.n : LIST_MAX;
	for (int i = 0; i < n; i++) norm_name(g_hist.e[i].name, key[i], sizeof key[i]);
	static bool used[LIST_MAX];
	memset(used, 0, sizeof used);
	dup_n = 0;
	int g = 0;
	for (int i = 0; i < n && dup_n < DUP_MAX; i++) {
		const Entry *a = &g_hist.e[i];
		if (used[i] || a->kind == K_BADGE || !key[i][0] || lib_nodup(a->kind, a->hex)) continue;
		int start = dup_n, cnt = 1;
		for (int j = i + 1; j < n; j++) {
			const Entry *b = &g_hist.e[j];
			if (used[j] || b->kind != a->kind || strcmp(key[i], key[j]) || lib_nodup(b->kind, b->hex)) continue;
			if (cnt == 1 && dup_n < DUP_MAX) { dup_idx[dup_n] = i; dup_grp[dup_n++] = g; used[i] = true; }
			if (dup_n < DUP_MAX) { dup_idx[dup_n] = j; dup_grp[dup_n++] = g; used[j] = true; }
			cnt++;
		}
		if (dup_n > start) g++;
	}
}

// ================================================================ EXTRAS HUB + LISTS
enum { XR_TOTD, XR_SEASON, XR_RECENT, XR_FOLLOW, XR_SETS, XR_ROUL, XR_DUPES, XR_STORAGE, XR_ACH, XR_RSPLASH, XR_COUNT };
static int xsel, xscroll;
enum { XL_FOLLOW, XL_SETS, XL_DUPES, XL_STORAGE, XL_ACH };
static int xl_type, xl_sel, xl_scroll;
static float xl_armed = -10;
static int xl_armed_i = -1;
static Rect B_X_BACK = { 2, 2, 64, 24 };

static void open_extras(void) { mode = M_EXTRAS; sfx_play(S_OPEN); }

static void open_xlist(int t)
{
	xl_type = t; xl_sel = 0; xl_scroll = 0; xl_armed_i = -1;
	if (t == XL_DUPES) dupes_build();
	if (t == XL_STORAGE && st_state != 1) { st_state = 1; if (!jobs_run(storage_job, NULL, 1)) st_state = 2; }
	mode = M_XLIST;
	sfx_play(S_OPEN);
}

static int xl_count(void)
{
	switch (xl_type) {
	case XL_FOLLOW: return lib_nfollow;
	case XL_SETS: return lib_nsets;
	case XL_DUPES: return dup_n;
	case XL_STORAGE: return st_state == 2 ? 4 + 1 + 6 : 0;
	default: return NACH;
	}
}

static const char *xl_title(void)
{
	static const char *const T[] = { "Followed creators", "Shuffle sets", "Duplicate finder", "Storage", "Achievements" };
	return T[xl_type];
}

// one row's text; returns its colour
static u32 xl_row(int i, char *lab, size_t lc, char *val, size_t vc)
{
	val[0] = 0;
	switch (xl_type) {
	case XL_FOLLOW: snprintf(lab, lc, "%s", lib_follow[i]); snprintf(val, vc, "search"); return C_TEXT;
	case XL_SETS: snprintf(lab, lc, "%s", lib_sets[i].name); snprintf(val, vc, "%d themes", lib_sets[i].n); return C_TEXT;
	case XL_DUPES: {
		const Entry *e = &g_hist.e[dup_idx[i]];
		snprintf(lab, lc, "%s", e->name);
		snprintf(val, vc, "group %d%s", dup_grp[i] + 1, e->hex[0] == '~' ? " - SD" : "");
		return dup_grp[i] & 1 ? C_TEXT : C_GREEN_L;
	}
	case XL_STORAGE:
		if (i < 4) { snprintf(lab, lc, "%s (%d)", ST_NAME[i], st_items[i]); fmt_size(st_bytes[i], val, vc); return C_TEXT; }
		if (i == 4) { snprintf(lab, lc, "Biggest in Themes, Splashes, Badges:"); return C_DIM; }
		snprintf(lab, lc, "%s", st_big[i - 5].name);
		if (st_big[i - 5].size) fmt_size(st_big[i - 5].size, val, vc); else lab[0] = 0;
		return C_TEXT;
	default: {
		bool done = (lib_ach >> i) & 1;
		snprintf(lab, lc, "%s", ACH[i].name);
		int v = ach_value(&ACH[i]);
		if (done) snprintf(val, vc, "Done!");
		else snprintf(val, vc, "%d / %d", v < ACH[i].need ? v : ACH[i].need, ACH[i].need);
		return done ? C_AMBER : C_DIM;
	}
	}
}

static void draw_top_extras(void)
{
	background(400, 240);
	top_header(mode == M_XLIST ? xl_title() : "Extras");
	char m[200];
	const char *what = "";
	if (mode == M_EXTRAS) {
		static const char *const D[XR_COUNT] = {
			"One theme from Theme Plaza's most downloaded, a new one every day.",
			"Themes that fit the time of year.",
			"Themes you looked at lately.",
			"Creators you follow. Follow one from any theme's details page.",
			"Saved shuffles: install a whole group in one go. In Downloaded, pick themes with " G_R ", then press ZR to save them as a set.",
			"Spin the wheel: a random theme from your downloads.",
			"Themes you have twice. Delete the extra, or mark it as not a duplicate.",
			"How much space your themes, splashes, badges and the picture cache use.",
			"Little goals for using the app.",
			"Each time you open Themora, one of your downloaded splashes becomes the Luma3DS boot splash.",
		};
		text(200, 60, 0.7f, C_TEXT, C2D_AlignCenter, "Extras");
		text_wrap(30, 96, 0.5f, C_DIM, 340, 4, D[xsel]);
	} else {
		char lab[96], val[48];
		int n = xl_count();
		if (xl_type == XL_STORAGE && st_state != 2) what = "Counting...";
		else if (!n) what = xl_type == XL_FOLLOW ? "Not following anyone yet. Open any theme and tap Follow."
		                  : xl_type == XL_SETS ? "No sets yet. In Downloaded, pick themes with R, then press ZR to save them as a set."
		                  : xl_type == XL_DUPES ? "No duplicates found." : "";
		if (what[0]) text_wrap(30, 90, 0.5f, C_DIM, 340, 4, what);
		else if (xl_sel < n) {
			u32 c = xl_row(xl_sel, lab, sizeof lab, val, sizeof val);
			text_wrap(20, 50, 0.6f, c == C_DIM ? C_TEXT : c, 360, 2, lab);
			if (xl_type == XL_ACH) text_wrap(20, 90, 0.48f, C_DIM, 360, 3, ACH[xl_sel].desc);
			if (xl_type == XL_DUPES) {
				const Entry *e = &g_hist.e[dup_idx[xl_sel]];
				snprintf(m, sizeof m, "%s", e->path[0] ? e->path + 5 : "(no file)");
				text_wrap(20, 90, 0.42f, C_DIM2, 360, 3, m);
				text_wrap(20, 130, 0.44f, C_DIM, 360, 3, "Same name as another item in the same group. " G_A " not a duplicate (never asked again)   " G_X " delete the file (press twice)");
			}
			if (xl_type == XL_SETS) {
				m[0] = 0;
				for (int j = 0; j < lib_sets[xl_sel].n; j++) {
					int h = list_find(&g_hist, K_THEME, lib_sets[xl_sel].hex[j]);
					size_t l = strlen(m);
					snprintf(m + l, sizeof m - l, "%s%s", j ? ", " : "", h >= 0 ? g_hist.e[h].name : "(gone)");
				}
				text_wrap(20, 90, 0.44f, C_DIM, 360, 5, m);
			}
			if (xl_type == XL_ACH) {
				snprintf(m, sizeof m, "%d of %d done", ach_done_count(), NACH);
				text(20, 150, 0.5f, C_GREEN_L, 0, m);
			}
		}
	}
	rect(0, 214, 400, 26, rgba(P_BG, 0xe0));
	const char *hint = mode == M_EXTRAS ? G_A " open   " G_B " back"
	                 : xl_type == XL_FOLLOW ? G_A " search their themes   " G_X " unfollow   " G_B " back"
	                 : xl_type == XL_SETS ? G_A " install this shuffle   " G_X " delete set   " G_B " back"
	                 : xl_type == XL_DUPES ? G_A " not a duplicate   " G_X " delete   " G_B " back"
	                 : G_B " back";
	text(200, 219, 0.42f, C_DIM, C2D_AlignCenter, hint);
	draw_toast(190);
}

static void draw_rows(int n, int selr, int scroll, u32 (*row)(int, char *, size_t, char *, size_t), const int *icons)
{
	for (int i = scroll; i < n && i < scroll + MN_VIS; i++) {
		float y = MN_TOP + (i - scroll) * MN_H;
		bool s = i == selr;
		char lab[96], val[48];
		u32 c = row(i, lab, sizeof lab, val, sizeof val);
		rrect(4, y, 306, MN_H - 3, 9, s ? rgba(P_ACC_DARK, 255) : C_CARD);
		float x = 12;
		if (icons) { icon(icons[i], 20, y + 11.5f, 12, s ? C_GREEN_L : C_DIM); x = 34; }
		text_fit(x, y + 4, 0.48f, c, 0, val[0] ? 200 - x + 40 : 290 - x, lab);
		if (val[0]) text_fit(302, y + 5, 0.44f, s ? C_GREEN_L : C_DIM, C2D_AlignRight, 110, val);
	}
	if (n > MN_VIS) {
		float th = MN_H * MN_VIS * MN_VIS / (float)n, ty = MN_TOP + (MN_VIS * MN_H - th) * scroll / (float)(n - MN_VIS);
		rrect(313, ty, 4, th, 2, C_DIM2);
	}
}

static u32 hub_row(int i, char *lab, size_t lc, char *val, size_t vc)
{
	const char *sl;
	val[0] = 0;
	switch (i) {
	case XR_TOTD: snprintf(lab, lc, "Theme of the day"); snprintf(val, vc, "%s", lib_totd_day == today() ? "" : "New!"); break;
	case XR_SEASON: season_query(&sl); snprintf(lab, lc, "Seasonal picks"); snprintf(val, vc, "%s", sl); break;
	case XR_RECENT: snprintf(lab, lc, "Recently viewed"); snprintf(val, vc, "%d", g_recent.n); break;
	case XR_FOLLOW: snprintf(lab, lc, "Followed creators"); snprintf(val, vc, "%d", lib_nfollow); break;
	case XR_SETS: snprintf(lab, lc, "Shuffle sets"); snprintf(val, vc, "%d", lib_nsets); break;
	case XR_ROUL: snprintf(lab, lc, "Theme roulette"); break;
	case XR_DUPES: snprintf(lab, lc, "Duplicate finder"); break;
	case XR_STORAGE: snprintf(lab, lc, "Storage"); break;
	case XR_ACH: snprintf(lab, lc, "Achievements"); snprintf(val, vc, "%d / %d", ach_done_count(), NACH); break;
	default: snprintf(lab, lc, "Random boot splash"); snprintf(val, vc, "%s", lib_rsplash ? "On" : "Off"); break;
	}
	return C_TEXT;
}

static void draw_bottom_extras(void)
{
	background(320, 240);
	button(B_X_BACK, I_BACK, "Back", 0);
	if (mode == M_EXTRAS) {
		text(76, 5, 0.54f, C_TEXT, 0, "Extras");
		static const int ic[XR_COUNT] = { I_STAR, I_CLOCK, I_LIST, I_USER, I_LIST, I_PLAY, I_TRASH, I_INFO, I_BADGE, I_DOWNLOAD };
		if (xsel < xscroll) xscroll = xsel;
		if (xsel >= xscroll + MN_VIS) xscroll = xsel - MN_VIS + 1;
		draw_rows(XR_COUNT, xsel, xscroll, hub_row, ic);
	} else {
		text_fit(76, 5, 0.54f, C_TEXT, 0, 236, xl_title());
		int n = xl_count();
		if (xl_sel >= n) xl_sel = n ? n - 1 : 0;
		if (xl_sel < xl_scroll) xl_scroll = xl_sel;
		if (xl_sel >= xl_scroll + MN_VIS) xl_scroll = xl_sel - MN_VIS + 1;
		if (xl_type == XL_STORAGE && st_state != 2) { spinner(160, 120, 12, C_GREEN); return; }
		draw_rows(n, xl_sel, xl_scroll, xl_row, NULL);
	}
}

static void roulette_open(void);

static void extras_activate(int i)
{
	const char *sl;
	switch (i) {
	case XR_TOTD: open_theme_of_day(M_EXTRAS); break;
	case XR_SEASON: lib_count(CN_SEASON); browse_search_for(K_THEME, season_query(&sl)); break;
	case XR_RECENT: open_list(&g_recent); break;
	case XR_FOLLOW: open_xlist(XL_FOLLOW); break;
	case XR_SETS: open_xlist(XL_SETS); break;
	case XR_ROUL: roulette_open(); break;
	case XR_DUPES: open_xlist(XL_DUPES); break;
	case XR_STORAGE: open_xlist(XL_STORAGE); break;
	case XR_ACH: open_xlist(XL_ACH); break;
	default:
		lib_rsplash = !lib_rsplash;
		lib_touch();
		toast(lib_rsplash ? "A random splash of yours becomes the boot splash each time Themora opens" : "Random boot splash off", C_GREEN_L);
		sfx_play(S_TOGGLE);
		break;
	}
}

static void hist_delete_idx(int i)
{
	if (i < 0 || i >= g_hist.n) return;
	if (g_hist.e[i].path[0]) rm_tree(g_hist.e[i].path);
	list_remove(&g_hist, i);
	list_save(&g_hist);
	lv_dirty = true;
}

static void xlist_action(bool a, bool x)
{
	int n = xl_count();
	if (xl_sel >= n) return;
	switch (xl_type) {
	case XL_FOLLOW:
		if (a) browse_search_for(K_THEME, lib_follow[xl_sel]);
		if (x) follow_toggle(lib_follow[xl_sel]);
		break;
	case XL_SETS:
		if (a) {
			if (theme_install_busy()) { toast("Already installing something", C_AMBER); return; }
			shuf_n = 0;
			for (int j = 0; j < lib_sets[xl_sel].n; j++) snprintf(shuf[shuf_n++], sizeof shuf[0], "%s", lib_sets[xl_sel].hex[j]);
			shuf_install();
		}
		if (x) {
			if (xl_armed_i != xl_sel || g_time - xl_armed > 3) { xl_armed_i = xl_sel; xl_armed = g_time; toast("Press " G_X " again to delete this set", C_AMBER); return; }
			memmove(&lib_sets[xl_sel], &lib_sets[xl_sel + 1], sizeof lib_sets[0] * (lib_nsets - xl_sel - 1));
			lib_nsets--;
			xl_armed_i = -1;
			lib_touch();
			toast("Set deleted", C_DIM);
			sfx_play(S_BACK);
		}
		break;
	case XL_DUPES: {
		const Entry *e = &g_hist.e[dup_idx[xl_sel]];
		if (a) {
			LibItem *it = lib_find(e->kind, e->hex, true);
			if (it) { it->nodup = true; lib_touch(); }
			toast("OK - won't ask about that one again", C_GREEN_L);
			sfx_play(S_TOGGLE);
			dupes_build();
		}
		if (x) {
			if (xl_armed_i != xl_sel || g_time - xl_armed > 3) { xl_armed_i = xl_sel; xl_armed = g_time; toast("Press " G_X " again to delete the file from the SD card", C_AMBER); return; }
			hist_delete_idx(dup_idx[xl_sel]);
			xl_armed_i = -1;
			toast("Deleted from the SD card", C_DIM);
			sfx_play(S_BACK);
			dupes_build();
		}
		break;
	}
	default: break;
	}
}

static void extras_input(u32 down, u32 rep, touchPosition tp)
{
	bool t = down & KEY_TOUCH;
	if ((down & KEY_B) || (t && hit(B_X_BACK, tp))) {
		mode = mode == M_XLIST ? M_EXTRAS : M_MENU;
		sfx_play(S_BACK);
		return;
	}
	int *s = mode == M_EXTRAS ? &xsel : &xl_sel, *sc = mode == M_EXTRAS ? &xscroll : &xl_scroll;
	int n = mode == M_EXTRAS ? XR_COUNT : xl_count();
	int old = *s;
	if ((rep & KEY_DOWN) && *s + 1 < n) (*s)++;
	if ((rep & KEY_UP) && *s > 0) (*s)--;
	if (*s != old) sfx_play(S_MOVE);
	int tapped = -1;
	if (t && tp.py >= MN_TOP && tp.py < MN_TOP + MN_VIS * MN_H) {
		int i = *sc + (tp.py - MN_TOP) / MN_H;
		if (i < n) { if (i == *s) tapped = i; else { *s = i; sfx_play(S_MOVE); } }
	}
	bool a = (down & KEY_A) || tapped >= 0;
	if (mode == M_EXTRAS) { if (a) extras_activate(xsel); return; }
	xlist_action(a, down & KEY_X);
}

// ================================================================ THEME ROULETTE
static int rl_idx[LIST_MAX], rl_n, rl_cur;
static float rl_t0, rl_next, rl_step;
static bool rl_spinning;
static Rect B_RL_SPIN = { 20, 140, 136, 40 }, B_RL_OPEN = { 164, 140, 136, 40 };

static void roulette_spin(void)
{
	if (rl_n < 2) { toast("Download at least 2 themes first", C_AMBER); sfx_play(S_ERROR); return; }
	rl_spinning = true;
	rl_t0 = g_time;
	rl_next = g_time;
	rl_step = 0.04f;
	lib_count(CN_ROUL);
}

static void roulette_open(void)
{
	rl_n = 0;
	for (int i = 0; i < g_hist.n; i++) if (g_hist.e[i].kind == K_THEME && g_hist.e[i].path[0]) rl_idx[rl_n++] = i;
	rl_cur = 0;
	mode = M_ROUL;
	sfx_play(S_OPEN);
	roulette_spin();
}

static void roulette_tick(void)
{
	if (!rl_spinning || rl_n < 2) return;
	if (g_time < rl_next) return;
	int r;
	do r = (int)((osGetTime() * 2654435761u >> 11) % rl_n); while (r == rl_cur && rl_n > 1);
	rl_cur = r;
	sfx_play(S_MOVE);
	rl_step *= 1.13f;
	rl_next = g_time + rl_step;
	if (g_time - rl_t0 > 2.6f) { rl_spinning = false; sfx_play(S_DONE); }
}

static void draw_top_roulette(void)
{
	background(400, 240);
	top_header("Theme roulette");
	if (rl_n < 2) { text(200, 110, 0.55f, C_TEXT, C2D_AlignCenter, "Download at least 2 themes first"); return; }
	const Entry *e = &g_hist.e[rl_idx[rl_cur]];
	float sc = rl_spinning ? 0.7f : 0.8f + 0.04f * sinf(g_time * 6);
	text(200, 60, 0.5f, C_DIM, C2D_AlignCenter, rl_spinning ? "Spinning..." : "Your theme is...");
	text_fit(200 - 180, 96, sc, rl_spinning ? C_TEXT : C_GREEN_L, 0, 360, e->name);
	if (e->creator[0]) text(200, 140, 0.48f, C_DIM, C2D_AlignCenter, e->creator);
	rect(0, 214, 400, 26, rgba(P_BG, 0xe0));
	text(200, 219, 0.42f, C_DIM, C2D_AlignCenter, G_A " open it   " G_Y " spin again   " G_B " back");
	draw_toast(190);
}

static void draw_bottom_roulette(void)
{
	background(320, 240);
	button(B_X_BACK, I_BACK, "Back", 0);
	text(76, 5, 0.54f, C_TEXT, 0, "Theme roulette");
	// little wheel
	for (int i = 0; i < 12; i++) {
		float a = i * 6.2832f / 12 + (rl_spinning ? g_time * 9 : 0);
		circle(160 + cosf(a) * 40, 80 + sinf(a) * 40, 7, i & 1 ? C_GREEN : C_CARD2);
	}
	icon(I_STAR, 160, 80, 18, C_AMBER);
	button(B_RL_SPIN, I_PLAY, G_Y " Spin again", rl_spinning ? 3 : 0);
	button(B_RL_OPEN, I_CHECK, G_A " Open", rl_spinning || rl_n < 2 ? 3 : 1);
}

static void roulette_input(u32 down, touchPosition tp)
{
	bool t = down & KEY_TOUCH;
	if ((down & KEY_B) || (t && hit(B_X_BACK, tp))) { rl_spinning = false; mode = M_EXTRAS; sfx_play(S_BACK); return; }
	if (rl_spinning) return;
	if ((down & KEY_Y) || (t && hit(B_RL_SPIN, tp))) roulette_spin();
	else if (rl_n >= 2 && ((down & KEY_A) || (t && hit(B_RL_OPEN, tp)))) {
		Entry *e = &g_hist.e[rl_idx[rl_cur]];
		if (is_sd_only(e)) open_local_detail(e, M_ROUL);
		else open_detail_id(e->kind, e->hex, e->name, M_ROUL);
	}
}

// ================================================================ DETAILS PAGE: extra row
// site items: Follow, Share, More like this. Your own (opened from Downloaded): Tags, Rating, More.
static Rect B_DX1 = { 10, 176, 96, 30 }, B_DX2 = { 112, 176, 96, 30 }, B_DX3 = { 214, 176, 96, 30 };
static bool xtag_on;
static Rect B_XT_DONE = { 236, 2, 82, 24 };

static void detail_row_draw(void)
{
	bool local = det_local();
	if (local) {
		u16 tg = lib_tags(det.kind, det.hex);
		int nt = 0;
		for (int i = 0; i < NTAGS; i++) nt += (tg >> i) & 1;
		char m[32];
		snprintf(m, sizeof m, nt ? "Tags (%d)" : "Tags", nt);
		button(B_DX1, I_LIST, m, nt ? 2 : 0);
		button(B_DX2, -1, "", 0);
		int r = lib_rating(det.kind, det.hex);
		for (int i = 0; i < 5; i++) icon(I_STAR, B_DX2.x + 18 + i * 15, B_DX2.y + 15, 11, i < r ? C_AMBER : C_DIM2);
	} else {
		bool f = det.creator[0] && lib_follow_find(det.creator) >= 0;
		button(B_DX1, I_USER, f ? "Following" : "Follow", !det.creator[0] ? 3 : f ? 2 : 0);
		button(B_DX2, I_LINK, "Share", det.hex[0] == '~' ? 3 : 0);
	}
	button(B_DX3, I_SEARCH, "More like", 0);
}

static void tags_draw(void)
{
	if (!xtag_on) return;
	background(320, 240);
	text(10, 5, 0.56f, C_TEXT, 0, "Your tags");
	button(B_XT_DONE, I_CHECK, "Done", 1);
	u16 tg = lib_tags(det.kind, det.hex);
	for (int i = 0; i < NTAGS; i++) {
		float x = 8 + (i % 3) * 102, y = 36 + (i / 3) * 40;
		bool on = (tg >> i) & 1;
		rrect(x, y, 96, 32, 12, on ? C_GREEN_D : C_CARD2);
		text_fit(x + 48 - text_w(0.5f, TAG_NAME[i]) / 2, y + 7, 0.5f, on ? C_ON_ACC : C_TEXT, 0, 90, TAG_NAME[i]);
	}
	text(160, 204, 0.4f, C_DIM, C2D_AlignCenter, "Tap tags to add or remove them. Filter by them with L in Downloaded.");
}

static bool tags_input(u32 down, touchPosition tp)
{
	if (!xtag_on) return false;
	if ((down & (KEY_B | KEY_A)) || ((down & KEY_TOUCH) && hit(B_XT_DONE, tp))) { xtag_on = false; sfx_play(S_BACK); return true; }
	if (down & KEY_TOUCH) {
		for (int i = 0; i < NTAGS; i++) {
			float x = 8 + (i % 3) * 102, y = 36 + (i / 3) * 40;
			if (tp.px >= x && tp.px < x + 96 && tp.py >= y && tp.py < y + 32) {
				LibItem *it = lib_find(det.kind, det.hex, true);
				if (it) { it->tags ^= 1u << i; lib_touch(); lv_dirty = true; }
				sfx_play(S_TOGGLE);
			}
		}
	}
	return true;
}

// true if it used the tap
static bool detail_row_input(u32 down, touchPosition tp)
{
	if (!(down & KEY_TOUCH)) return false;
	bool local = det_local();
	if (hit(B_DX1, tp)) {
		if (local) { xtag_on = true; sfx_play(S_OPEN); }
		else follow_toggle(det.creator);
		return true;
	}
	if (hit(B_DX2, tp)) {
		if (local) {
			LibItem *it = lib_find(det.kind, det.hex, true);
			if (it) { it->rating = (it->rating + 1) % 6; lib_touch(); lv_dirty = true; }
			sfx_play(S_TOGGLE);
		} else share_open(&det);
		return true;
	}
	if (hit(B_DX3, tp)) { more_like_this(&det); return true; }
	return false;
}

// ================================================================ SHUFFLE SETS: save from Downloaded (SELECT)
static void shuffle_set_keyboard(void)
{
	if (shuf_n < 2) return;
	if (lib_nsets >= SETS_MAX) { toast("You have 20 sets already - delete one first", C_AMBER); return; }
	SwkbdState kb;
	char out[32];
	swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, sizeof out - 1);
	swkbdSetHintText(&kb, "Name for this shuffle set");
	if (swkbdInputText(&kb, out, sizeof out) != SWKBD_BUTTON_CONFIRM || !out[0]) return;
	ShufSet *s = &lib_sets[lib_nsets];
	memset(s, 0, sizeof *s);
	snprintf(s->name, sizeof s->name, "%s", out);
	for (int i = 0; i < shuf_n; i++) snprintf(s->hex[s->n++], 12, "%s", shuf[i]);
	lib_nsets++;
	lib_touch();
	toast("Saved (Menu > Extras > Shuffle sets)", C_GREEN_L);
	sfx_play(S_DONE);
}

// ================================================================ BUG REPORTS
// The report is saved on the SD card (bug_reports.txt) and turned into a QR code that opens a
// new GitHub issue with it filled in (no account details or keys in the app).
#define BUG_REPO_ISSUE "https://github.com/ronokopl/Themora-3DS/issues/new"
static char bug_text[600];
static char bug_url[320];
static uint8_t bug_qr[QR_MAX * QR_MAX];
static int bug_qr_n;
static bool want_kb_bug;
static Rect B_BUG_WRITE = { 20, 40, 280, 40 }, B_BUG_WEB = { 20, 196, 280, 30 };

static void url_enc(const char *s, char *o, size_t cap)
{
	size_t n = 0;
	for (; *s && n + 4 < cap; s++) {
		unsigned char c = *s;
		if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') o[n++] = c;
		else if (c == ' ') o[n++] = '+';
		else n += snprintf(o + n, cap - n, "%%%02X", c);
	}
	o[n] = 0;
}

static void bug_make_qr(void)
{
	bool n3ds = false;
	APT_CheckNew3DS(&n3ds);
	char title[64], body[600], te[200], be[900];
	// as much of the text as fits in the QR code (the full text is in bug_reports.txt)
	for (int keep = strlen(bug_text); keep >= 0; keep -= 8) {
		snprintf(title, sizeof title, "Bug report v%s", APP_VERSION);
		snprintf(body, sizeof body, "v%s %s: %.*s", APP_VERSION, n3ds ? "N3DS" : "O3DS", keep, bug_text);
		url_enc(title, te, sizeof te);
		url_enc(body, be, sizeof be);
		snprintf(bug_url, sizeof bug_url, BUG_REPO_ISSUE "?title=%s&body=%s", te, be);
		if (strlen(bug_url) < sizeof bug_url - 1 && (bug_qr_n = qr_encode(bug_url, bug_qr))) return;
	}
	bug_qr_n = 0;
}

static void bug_keyboard(void)
{
	SwkbdState kb;
	char out[sizeof bug_text];
	swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, sizeof out - 1);
	swkbdSetHintText(&kb, "What went wrong? What did you do just before?");
	swkbdSetFeatures(&kb, SWKBD_MULTILINE);
	if (swkbdInputText(&kb, out, sizeof out) != SWKBD_BUTTON_CONFIRM || !out[0]) return;
	snprintf(bug_text, sizeof bug_text, "%s", out);
	FILE *f = fopen(APP_DIR "/bug_reports.txt", "a");
	if (f) {
		time_t t = time(NULL);
		char d[32];
		strftime(d, sizeof d, "%Y-%m-%d %H:%M", localtime(&t));
		fprintf(f, "==== %s  v%s\n%s\n\n", d, APP_VERSION, bug_text);
		fclose(f);
	}
	bug_make_qr();
	lib_count(CN_BUG);
	sfx_play(S_DONE);
}

static void open_bug(void) { mode = M_BUG; sfx_play(S_OPEN); }

static void draw_top_bug(void)
{
	background(400, 240);
	top_header("Report a bug");
	if (!bug_text[0]) {
		text_wrap(20, 50, 0.52f, C_TEXT, 360, 3, "Found something broken? Write what happened and what you did just before.");
		text_wrap(20, 100, 0.46f, C_DIM, 360, 5, "It's saved on your SD card (3ds/Themora/bug_reports.txt). You also get a QR code: scan it with your phone to send it as a GitHub issue, so it can get fixed.");
	} else {
		text(20, 40, 0.5f, C_GREEN_L, 0, "Saved! Scan the QR code to send it:");
		text_wrap(20, 62, 0.44f, C_TEXT, 360, 8, bug_text);
		if (!bug_qr_n) text(20, 190, 0.44f, C_AMBER, 0, "Too long for a QR code - it's saved in bug_reports.txt");
	}
	rect(0, 214, 400, 26, rgba(P_BG, 0xe0));
	text(200, 219, 0.42f, C_DIM, C2D_AlignCenter, G_A " write a report   " G_B " back");
	draw_toast(190);
}

static void draw_bottom_bug(void)
{
	background(320, 240);
	button(B_X_BACK, I_BACK, "Back", 0);
	text(76, 5, 0.54f, C_TEXT, 0, "Report a bug");
	if (bug_text[0] && bug_qr_n) {
		float s = 150.0f / (bug_qr_n + 8);
		draw_qr(bug_qr, bug_qr_n, 160 - (bug_qr_n + 8) * s / 2, 34, s);
		button(B_BUG_WEB, I_PLAY, G_A " Write another", 0);
	} else {
		button(B_BUG_WRITE, I_INFO, G_A " Write a report", 1);
	}
}

static void bug_input(u32 down, touchPosition tp)
{
	bool t = down & KEY_TOUCH;
	if ((down & KEY_B) || (t && hit(B_X_BACK, tp))) { mode = M_MENU; sfx_play(S_BACK); return; }
	if ((down & KEY_A) || (t && (hit(B_BUG_WRITE, tp) || hit(B_BUG_WEB, tp)))) want_kb_bug = true;
}

// ================================================================ main-loop hooks
static void extras_tick(void)
{
	ach_check();
	random_splash_tick();
	roulette_tick();
	if (want_kb_set) { want_kb_set = false; shuffle_set_keyboard(); }
	if (want_kb_bug) { want_kb_bug = false; bug_keyboard(); }
}

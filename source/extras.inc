// Included by main.c (uses its screens, lists and helpers).
// Extras: ratings, your own tags, followed creators, recently viewed, shuffle sets, duplicate
// finder, storage view, theme roulette, theme of the day, seasonal picks, random boot splash,
// share by QR code and achievements.
#include <jansson.h>
#include <ctype.h>

// ================================================================ LIBRARY (one small file)
// library.txt keeps everything above in one file. It's written by the API worker when nothing
// is loading (lib_flush), never while you wait: making/growing files is slow on some SD cards.
#define LIB_FILE APP_DIR "/library.txt"
#define LIB_MAX 1500
typedef struct { char key[16]; s8 rating; bool nodup; u64 tags; } LibItem;   // tags: bits 0-31 presets, 32-63 your own   // key "<kind>:<hex>"
static LibItem lib_it[LIB_MAX];
static int lib_n;
#define FOLLOW_MAX 50
static char lib_follow[FOLLOW_MAX][48];
static char lib_fuuid[FOLLOW_MAX][40];   // Themezer creator id ("" = not known yet)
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
                                        "Pixel art", "Seasonal", "Colourful", "Music", "Sexy", "Sus", "Pokemon", "Zelda",
                                        "Mario", "Kirby", "Animal Crossing", "Sonic", "Funny", "Aesthetic", "Space", "Cats",
                                        "Horror", "Kawaii", "Vaporwave", "Fantasy", "Meme", "Sports", "Favourite", "To try" };
#define NTAGS (int)(sizeof TAG_NAME / sizeof TAG_NAME[0])
#define CTAG_MAX 32
static char lib_ctag[CTAG_MAX][24];   // your own tags ("" = free slot); bit 32 + slot

// every tag in order (presets, then yours): returns its bit, or -1 past the end
static int tag_bit_at(int i)
{
	if (i < NTAGS) return i;
	i -= NTAGS;
	for (int j = 0; j < CTAG_MAX; j++) if (lib_ctag[j][0] && i-- == 0) return 32 + j;
	return -1;
}
static int tag_total(void) { int n = NTAGS; for (int j = 0; j < CTAG_MAX; j++) n += lib_ctag[j][0] != 0; return n; }
static const char *tag_label(int bit) { return bit < 32 ? (bit < NTAGS ? TAG_NAME[bit] : "?") : lib_ctag[bit - 32]; }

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
static u64 lib_tags(int k, const char *hex) { LibItem *it = lib_find(k, hex, false); return it ? it->tags : 0; }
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
			int r = 0, d = 0;
			unsigned long long t = 0;
			char key[16];
			if (sscanf(v, "%15s %d %llu %d", key, &r, &t, &d) == 4) {
				snprintf(it->key, sizeof it->key, "%s", key);
				it->rating = r; it->tags = t; it->nodup = d;
				lib_n++;
			}
		} else if (!strcmp(line, "ctag")) {
			int slot = atoi(v);
			char *nm = strchr(v, '\t');
			if (nm && slot >= 0 && slot < CTAG_MAX) snprintf(lib_ctag[slot], sizeof lib_ctag[0], "%s", nm + 1);
		} else if (!strcmp(line, "follow") && lib_nfollow < FOLLOW_MAX) {
			char *u = strchr(v, '\t');
			if (u) *u++ = 0;
			snprintf(lib_fuuid[lib_nfollow], 40, "%s", u ? u : "");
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
			PUT("item\t%s %d %llu %d\n", lib_it[i].key, lib_it[i].rating, (unsigned long long)lib_it[i].tags, lib_it[i].nodup);
	for (int j = 0; j < CTAG_MAX; j++) if (lib_ctag[j][0]) PUT("ctag\t%d\t%s\n", j, lib_ctag[j]);
	for (int i = 0; i < lib_nfollow; i++) PUT("follow\t%s\t%s\n", lib_follow[i], lib_fuuid[i]);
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
	filt[kind].creator_uuid[0] = filt[kind].creator_name[0] = 0;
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

static void follow_toggle(const char *creator, const char *uuid)
{
	if (!creator || !creator[0]) { toast("No creator for this one", C_AMBER); sfx_play(S_ERROR); return; }
	int i = lib_follow_find(creator);
	if (i >= 0) {
		memmove(lib_follow[i], lib_follow[i + 1], sizeof lib_follow[0] * (lib_nfollow - i - 1));
		memmove(lib_fuuid[i], lib_fuuid[i + 1], sizeof lib_fuuid[0] * (lib_nfollow - i - 1));
		lib_nfollow--;
		toast("Unfollowed", C_DIM);
		sfx_play(S_BACK);
	} else if (lib_nfollow < FOLLOW_MAX) {
		snprintf(lib_fuuid[lib_nfollow], 40, "%s", uuid ? uuid : "");
		snprintf(lib_follow[lib_nfollow++], 48, "%s", creator);
		char m[96];
		snprintf(m, sizeof m, "Following %s (Menu > Extras)", creator);
		toast(m, C_GREEN_L);
		sfx_play(S_TOGGLE);
	}
	lib_touch();
}

// ---- searching a followed creator's themes (Themezer's creator filter; the words search
// doesn't look at creator names)
static volatile int fr_state;   // 0 idle, 1 looking up, 2 done
static int fr_idx;
static char fr_name[48], fr_uuid[40];

static void follow_show(const char *name, const char *uuid)
{
	if (bgm_state) stop_bgm();
#ifdef PLAZA
	if (src != SRC_TZ) { src = SRC_TZ; for (int k = 0; k < K_COUNT; k++) page[k] = 1; }
#endif
	kind = K_THEME;
	Filters *f = &filt[kind];
	f->query[0] = 0;
	snprintf(f->creator_uuid, sizeof f->creator_uuid, "%s", uuid);
	snprintf(f->creator_name, sizeof f->creator_name, "%s", name);
	page[kind] = 1;
	sel = 0;
	mode = M_BROWSE;
	request_search();
	char m[120];
	snprintf(m, sizeof m, "Themes by %s  (" G_Y " search shows everything again)", name);
	toast(m, C_GREEN_L);
	sfx_play(S_OPEN);
}

// (job, on loader 0 with its own connection) Themezer user name -> creator id
static void follow_resolve_job(void *arg)
{
	(void)arg;
	char body[300], err[96];
	json_t *nm = json_string(fr_name);
	char *lit = nm ? json_dumps(nm, JSON_ENCODE_ANY) : NULL;
	json_decref(nm);
	char q[200];
	snprintf(q, sizeof q, "{ users { creator(username: %s) { uuid } } }", lit ? lit : "\"\"");
	free(lit);
	json_t *jq = json_pack("{s:s}", "query", q);
	char *js = jq ? json_dumps(jq, 0) : NULL;
	json_decref(jq);
	snprintf(body, sizeof body, "%s", js ? js : "{}");
	free(js);
	Buf b = { 0 };
	fr_uuid[0] = 0;
	if (fetch(lconn[0], API_URL, body, &b, NULL, 0, err, sizeof err, NULL, NULL, 0) == 200 && b.data) {
		json_error_t je;
		json_t *r = json_loadb((char *)b.data, b.len, 0, &je);
		const char *u = json_string_value(json_object_get(json_object_get(json_object_get(json_object_get(r, "data"), "users"), "creator"), "uuid"));
		if (u) snprintf(fr_uuid, sizeof fr_uuid, "%s", u);
		json_decref(r);
	}
	free(b.data);
	fr_state = 2;
}

static void follow_search(int i)
{
	if (i < 0 || i >= lib_nfollow) return;
	if (lib_fuuid[i][0]) { follow_show(lib_follow[i], lib_fuuid[i]); return; }
	if (fr_state == 1) return;
	fr_idx = i;
	snprintf(fr_name, sizeof fr_name, "%s", lib_follow[i]);
	fr_state = 1;
	if (!jobs_run(follow_resolve_job, NULL, 0)) { fr_state = 0; return; }
	toast("Looking them up...", C_DIM);
}

// (main loop) the lookup finished
static void follow_tick(void)
{
	if (fr_state != 2) return;
	fr_state = 0;
	if (fr_idx < lib_nfollow && !strcmp(lib_follow[fr_idx], fr_name) && fr_uuid[0]) {
		snprintf(lib_fuuid[fr_idx], 40, "%s", fr_uuid);
		lib_touch();
		if (mode == M_XLIST) follow_show(fr_name, fr_uuid);
	} else if (!fr_uuid[0]) {
		// not on Themezer (e.g. a Theme Plaza creator): search the name on the current site
		if (mode == M_XLIST) browse_search_for(K_THEME, fr_name);
	}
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
		                  : xl_type == XL_DUPES ? "No duplicates found. (" G_Y " shows the ones you marked as not duplicates again)" : "";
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
	                 : xl_type == XL_DUPES ? G_A " not a duplicate   " G_X " delete   " G_Y " show hidden again   " G_B " back"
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
		if (a) follow_search(xl_sel);
		if (x) follow_toggle(lib_follow[xl_sel], NULL);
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
	if (xl_type == XL_DUPES && (down & KEY_Y)) {
		int c = 0;
		for (int i = 0; i < lib_n; i++) if (lib_it[i].nodup) { lib_it[i].nodup = false; c++; }
		if (c) lib_touch();
		dupes_build();
		char m[96];
		snprintf(m, sizeof m, c ? "Showing %d hidden item%s again" : "Nothing was hidden", c, c == 1 ? "" : "s");
		toast(m, C_GREEN_L);
		sfx_play(S_TOGGLE);
		return;
	}
	xlist_action(a, down & KEY_X);
}

// ================================================================ THEME ROULETTE
// A strip of preview cards from your downloaded themes slides past a pointer and slows down
// onto the winner. Previews come from the same loader as the Downloaded list (pvm memory cache).
#define RL_CARDS 8
#define RL_DUR 4.6f
typedef struct { int hist; GTex tex; bool none; char key[600]; } RlCard;
static RlCard rl_card[RL_CARDS];
static int rl_nc;
static int rl_state;          // 0 waiting for a spin, 1 spinning, 2 landed
static float rl_pos, rl_from, rl_to, rl_t0, rl_land_t;
static int rl_tick_i;
static float rl_pf_t;
static Rect B_RL_MAIN = { 20, 150, 280, 44 }, B_RL_OPEN = { 20, 150, 136, 40 }, B_RL_AGAIN = { 164, 150, 136, 40 }, B_RL_INST = { 20, 198, 280, 30 };

static void roulette_free(void)
{
	for (int i = 0; i < RL_CARDS; i++) gtex_free(&rl_card[i].tex);
	rl_nc = 0;
}

static void roulette_open(void)
{
	roulette_free();
	int pool[LIST_MAX], n = 0;
	for (int i = 0; i < g_hist.n; i++) if (g_hist.e[i].kind == K_THEME && g_hist.e[i].path[0]) pool[n++] = i;
	u32 r = (u32)osGetTime() * 2654435761u;
	for (int i = 0; i < n && rl_nc < RL_CARDS; i++) {   // (random picks without repeats)
		r = r * 1664525u + 1013904223u;
		int j = i + (int)((r >> 8) % (u32)(n - i));
		int t = pool[i]; pool[i] = pool[j]; pool[j] = t;
		RlCard *c = &rl_card[rl_nc++];
		memset(c, 0, sizeof *c);
		c->hist = pool[i];
		const Entry *e = &g_hist.e[pool[i]];
		snprintf(c->key, sizeof c->key, "list:%s\t%s", e->thumb, e->path);
	}
	rl_state = 0;
	rl_pos = 0;
	rl_pf_t = -10;
	mode = M_ROUL;
	sfx_play(S_OPEN);
}

static void roulette_spin(void)
{
	if (rl_nc < 2) { toast("Download at least 2 themes first", C_AMBER); sfx_play(S_ERROR); return; }
	u32 r = (u32)osGetTime() * 2246822519u;
	int win = (int)((r >> 9) % (u32)rl_nc);
	int cur = ((int)floorf(rl_pos + 0.5f)) % rl_nc;
	if (cur < 0) cur += rl_nc;
	rl_from = rl_pos;
	rl_to = floorf(rl_pos + 0.5f) + rl_nc * 3 + ((win - cur + rl_nc) % rl_nc);
	rl_t0 = g_time;
	rl_tick_i = (int)floorf(rl_pos + 0.5f);
	rl_state = 1;
	lib_count(CN_ROUL);
	sfx_play(S_SELECT);
}

static int rl_winner(void) { int i = ((int)floorf(rl_pos + 0.5f)) % rl_nc; return i < 0 ? i + rl_nc : i; }

static void roulette_tick(void)
{
	if (mode != M_ROUL) {
		bool peek = detail_from == M_ROUL && (mode == M_DETAIL || mode == M_FULL || mode == M_SFX);   // (opened the winner: keep the cards)
		if (!peek && rl_nc) roulette_free();
		return;
	}
	// previews: copy finished ones into textures, ask the loader for the rest (4 at a time)
	bool missing = false;
	for (int i = 0; i < rl_nc; i++) {
		RlCard *c = &rl_card[i];
		if (c->tex.ok || c->none) continue;
		Pixels px = { 0 };
		bool none = false;
		if (pvm_get(c->key, &px, &none)) {
			if (none || !gtex_load(&c->tex, &px)) c->none = true;
			else c->tex.born = g_time;
			img_free(&px);
		} else missing = true;
	}
	if (missing && g_time - rl_pf_t > 0.4f) {
		rl_pf_t = g_time;
		LightLock_Lock(&L);
		lpf_n = 0;
		for (int i = 0; i < rl_nc && lpf_n < LPF_N; i++)
			if (!rl_card[i].tex.ok && !rl_card[i].none && !pvm_has(rl_card[i].key)) snprintf(lpf_url[lpf_n++], 600, "%s", rl_card[i].key);
		LightLock_Unlock(&L);
		kick();
	}
	if (rl_state == 0) rl_pos += 0.004f;                 // a slow drift while waiting
	else if (rl_state == 1) {
		float t = (g_time - rl_t0) / RL_DUR;
		if (t >= 1) { t = 1; rl_state = 2; rl_land_t = g_time; sfx_play(S_DONE); }
		float e = 1 - (1 - t) * (1 - t) * (1 - t) * (1 - t);   // fast, then slowing right down
		rl_pos = rl_from + (rl_to - rl_from) * e;
		int ti = (int)floorf(rl_pos + 0.5f);
		if (ti != rl_tick_i) { rl_tick_i = ti; if (rl_state == 1) sfx_play(S_MOVE); }
	}
}

static void rl_draw_card(int ci, float cx, float cy, float sc, float alpha, bool win)
{
	RlCard *c = &rl_card[ci];
	float w = 112 * sc, h = 131 * sc, x = cx - w / 2, y = cy - h / 2;
	u8 a = (u8)(255 * alpha);
	if (win) {
		float pulse = 0.5f + 0.5f * sinf(g_time * 6);
		rrect(x - 6, y - 6, w + 12, h + 12, 14, rgba(P_ACC_HI, (u8)(90 + 120 * pulse)));
	}
	rrect(x - 2, y - 2, w + 4, h + 4, 10, rgba(P_CARD, a));
	if (c->tex.ok) {
		float fa = (g_time - c->tex.born) / 0.3f;
		gtex_draw_fit(&c->tex, x, y, w, h, (fa > 1 ? 1 : fa) * alpha);
	} else if (!c->none) {
		spinner(cx, cy, 10 * sc, rgba(P_ACC, a));
	} else {
		icon(I_STAR, cx, cy - 8, 20 * sc, C_DIM);
	}
	if (!c->tex.ok) text_fit(x + 6, y + h - 22 * sc, 0.4f * sc + 0.05f, C_TEXT, 0, w - 12, g_hist.e[c->hist].name);
	if (alpha < 1) rrect(x - 2, y - 2, w + 4, h + 4, 10, rgba(P_BG, (u8)(255 * (1 - alpha) * 0.7f)));
}

static void draw_top_roulette(void)
{
	background(400, 240);
	top_header("Theme roulette");
	if (rl_nc < 2) {
		text(200, 100, 0.6f, C_TEXT, C2D_AlignCenter, "Download at least 2 themes first");
		text(200, 126, 0.45f, C_DIM, C2D_AlignCenter, "The roulette picks from your downloaded themes.");
		return;
	}
	const float CY = 112, STEP = 124;
	float base = floorf(rl_pos);
	float frac = rl_pos - base;
	// cards from the far left to the far right; the closest to the middle is biggest
	for (int k = -3; k <= 3; k++) {
		float d = k - frac;                // distance from the middle in cards
		float ad = fabsf(d);
		if (ad > 2.6f) continue;
		int ci = ((int)base + k) % rl_nc;
		if (ci < 0) ci += rl_nc;
		float sc = 1.12f - 0.28f * (ad > 1 ? 1 : ad);
		float alpha = ad < 1 ? 1 : 1 - (ad - 1) * 0.45f;
		bool win = rl_state == 2 && ad < 0.5f;
		if (ad < 0.5f) continue;           // (the middle one is drawn last, on top)
		rl_draw_card(ci, 200 + d * STEP, CY, sc, alpha, win);
	}
	{
		float d = frac > 0.5f ? 1 - frac : -frac;
		int ci = ((int)base + (frac > 0.5f ? 1 : 0)) % rl_nc;
		if (ci < 0) ci += rl_nc;
		float ad = fabsf(d);
		rl_draw_card(ci, 200 + d * STEP, CY, 1.12f - 0.28f * ad, 1, rl_state == 2);
	}
	// pointer
	float bob = rl_state == 1 ? 0 : sinf(g_time * 4) * 2;
	for (int i = 0; i < 8; i++) rect(200 - (8 - i), 34 + i + bob, (8 - i) * 2, 1, C_AMBER);
	for (int i = 0; i < 8; i++) rect(200 - (8 - i), 197 - i - bob, (8 - i) * 2, 1, C_AMBER);
	// result / prompt
	rect(0, 214, 400, 26, rgba(P_BG, 0xe0));
	if (rl_state == 2) {
		const Entry *e = &g_hist.e[rl_card[rl_winner()].hist];
		float pop = g_time - rl_land_t < 0.25f ? (g_time - rl_land_t) / 0.25f : 1;
		text_fit(200 - 190, 200 - 12 * pop, 0.5f, C_GREEN_L, 0, 380, e->name);
		// a few sparkles
		for (int i = 0; i < 10; i++) {
			float a = i * 0.628f + g_time * 1.5f, rr = 70 + 8 * sinf(g_time * 3 + i);
			float t2 = g_time - rl_land_t;
			if (t2 < 2.5f) circle(200 + cosf(a) * rr * (0.6f + t2 * 0.3f), CY + sinf(a) * rr * 0.8f, 2.2f, rgba(i & 1 ? P_ACC_HI : 0xfbbf24, (u8)(255 * (1 - t2 / 2.5f))));
		}
		text(200, 219, 0.42f, C_DIM, C2D_AlignCenter, G_A " open it   " G_X " install   " G_Y " spin again   " G_B " back");
	} else {
		text(200, 219, 0.42f, C_DIM, C2D_AlignCenter, rl_state == 1 ? "Spinning..." : G_A " spin   " G_B " back");
	}
	draw_toast(170);
}

static void draw_bottom_roulette(void)
{
	background(320, 240);
	button(B_X_BACK, I_BACK, "Back", 0);
	text(76, 5, 0.54f, C_TEXT, 0, "Theme roulette");
	if (rl_nc < 2) return;
	char m[96];
	if (rl_state == 2) {
		const Entry *e = &g_hist.e[rl_card[rl_winner()].hist];
		text(160, 40, 0.46f, C_DIM, C2D_AlignCenter, "The roulette picked:");
		text_wrap(16, 60, 0.6f, C_GREEN_L, 288, 2, e->name);
		if (e->creator[0]) { snprintf(m, sizeof m, "by %s", e->creator); text_fit(16, 112, 0.44f, C_DIM, 0, 288, m); }
		button(B_RL_OPEN, I_INFO, G_A " Open", 1);
		button(B_RL_AGAIN, I_PLAY, G_Y " Spin again", 0);
		button(B_RL_INST, I_DOWNLOAD, theme_install_busy() ? "Installing..." : G_X " Install now", theme_install_busy() ? 3 : 0);
	} else {
		snprintf(m, sizeof m, "%d of your themes are on the wheel", rl_nc);
		text(160, 52, 0.46f, C_DIM, C2D_AlignCenter, m);
		// little spinning wheel
		float sp = rl_state == 1 ? (1 - (g_time - rl_t0) / RL_DUR) * 14 : 0.6f;
		static float ang;
		ang += sp / 60;
		for (int i = 0; i < 12; i++) {
			float a = i * 6.2832f / 12 + ang;
			circle(160 + cosf(a) * 34, 106 + sinf(a) * 34, 6, i & 1 ? C_GREEN : C_CARD2);
		}
		icon(I_STAR, 160, 106, 16, C_AMBER);
		button(B_RL_MAIN, I_PLAY, rl_state == 1 ? "Spinning..." : G_A " Spin!", rl_state == 1 ? 3 : 1);
	}
}

static void roulette_input(u32 down, touchPosition tp)
{
	bool t = down & KEY_TOUCH;
	if ((down & KEY_B) || (t && hit(B_X_BACK, tp))) { rl_state = 0; mode = M_EXTRAS; sfx_play(S_BACK); return; }
	if (rl_nc < 2 || rl_state == 1) return;
	if (rl_state == 0) {
		if ((down & KEY_A) || (t && hit(B_RL_MAIN, tp))) roulette_spin();
		return;
	}
	Entry *e = &g_hist.e[rl_card[rl_winner()].hist];
	if ((down & KEY_Y) || (t && hit(B_RL_AGAIN, tp))) roulette_spin();
	else if ((down & KEY_X) || (t && hit(B_RL_INST, tp))) list_install(e);
	else if ((down & KEY_A) || (t && hit(B_RL_OPEN, tp))) {
		if (is_sd_only(e)) open_local_detail(e, M_ROUL);
		else open_detail_id(e->kind, e->hex, e->name, M_ROUL);
	}
}

// ================================================================ DETAILS PAGE: extra row
// site items: Follow, Share, More like this. Your own (opened from Downloaded): Tags, Rating, More.
static Rect B_DX1 = { 10, 176, 96, 30 }, B_DX2 = { 112, 176, 96, 30 }, B_DX3 = { 214, 176, 96, 30 };
static bool xtag_on;
static void detail_focus_draw(void);
static Rect B_XT_DONE = { 236, 2, 82, 24 };

static void detail_row_draw(void)
{
	bool local = det_local();
	if (local) {
		u64 tg = lib_tags(det.kind, det.hex);
		int nt = 0;
		for (int i = 0; i < 64; i++) nt += (tg >> i) & 1;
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
	detail_focus_draw();
}

// tag picker (bottom screen over the details page): presets, your own tags, "+ New tag"
#define TG_COLS 3
#define TG_TOP 32
#define TG_STEP 34
#define TG_ROWS 5
static int tg_sel, tg_scroll;
static float tg_del_t = -10;
static int tg_del_i = -1;
static bool want_kb_ctag;
static int tg_ty0, tg_tx0, tg_scroll0;   // (where the finger went down: on release the 3DS reports 0,0)
static bool tg_drag, tg_moved;

static void tag_cell(int i, float *x, float *y) { *x = 8 + (i % TG_COLS) * 102; *y = TG_TOP + (i / TG_COLS - tg_scroll) * TG_STEP; }

static void tags_draw(void)
{
	if (!xtag_on) return;
	background(320, 240);
	text(10, 5, 0.56f, C_TEXT, 0, "Your tags");
	button(B_XT_DONE, I_CHECK, "Done", 1);
	u64 tg = lib_tags(det.kind, det.hex);
	{
		int on = 0;
		for (int i = 0; i < 64; i++) on += (tg >> i) & 1;
		char m[32];
		snprintf(m, sizeof m, on ? "%d on" : "none on", on);
		text(118, 7, 0.46f, on ? C_GREEN_L : C_DIM, 0, m);
	}
	int n = tag_total() + 1;
	int rows = (n + TG_COLS - 1) / TG_COLS;
	for (int i = 0; i < n; i++) {
		float x, y;
		tag_cell(i, &x, &y);
		if (y < TG_TOP - 1 || y > TG_TOP + (TG_ROWS - 1) * TG_STEP + 1) continue;
		bool add = i == n - 1, s = i == tg_sel;
		int bit = add ? -1 : tag_bit_at(i);
		bool on = bit >= 0 && ((tg >> bit) & 1);
		// on = filled with the accent colour and a tick; off = plain card
		if (on) rrect2(x, y, 96, 30, 12, rgba(P_ACC_HI, 255), C_GREEN);
		else rrect(x, y, 96, 30, 12, add ? C_CARD : C_CARD2);
		if (s) {
			float p = 0.5f + 0.5f * sinf(g_time * 6);
			rframe(x - 3, y - 3, 102, 36, 15, 2.5f, C_TEXT, 0);                 // (outline only: the tag stays visible)
			rframe(x - 5, y - 5, 106, 40, 17, 1.2f, rgba(P_ACC_HI, (u8)(70 + 120 * p)), 0);
		}
		const char *lab = add ? "+ New tag" : tag_label(bit);
		float lw = on ? 64 : 88;   // (room for the tick on both sides, so the name stays centred)
		float w = text_w(0.46f, lab);
		if (w > lw) w = lw;
		float tx = x + 48 - w / 2;
		if (on) icon(I_CHECK, x + 11, y + 15, 10, C_ON_ACC);
		text_fit(tx, y + 6, 0.46f, add ? C_GREEN_L : on ? C_ON_ACC : bit >= 32 ? C_AMBER : C_TEXT, 0, lw, lab);
	}
	if (rows > TG_ROWS) {
		float th = TG_ROWS * TG_STEP * TG_ROWS / (float)rows, ty = TG_TOP + (TG_ROWS * TG_STEP - th) * tg_scroll / (float)(rows - TG_ROWS);
		rrect(313, ty, 4, th, 2, C_DIM2);
	}
	rect(0, 204, 320, 36, rgba(P_BG, 0xe0));
	bool own = tg_sel < n - 1 && tag_bit_at(tg_sel) >= 32;
	text(160, 207, 0.4f, C_DIM, C2D_AlignCenter, own ? G_A " on/off   " G_X " delete this tag   " G_B " done" : G_A " on/off   " G_DPAD " move   " G_B " done");
	text(160, 222, 0.38f, C_DIM2, C2D_AlignCenter, "Yellow = your own tags. Filter by any tag with L in Downloaded.");
}

static void tags_keep_visible(void)
{
	int row = tg_sel / TG_COLS;
	if (row < tg_scroll) tg_scroll = row;
	if (row >= tg_scroll + TG_ROWS) tg_scroll = row - TG_ROWS + 1;
}

static void tag_activate(int i)
{
	int n = tag_total() + 1;
	if (i == n - 1) { want_kb_ctag = true; return; }
	int bit = tag_bit_at(i);
	if (bit < 0) return;
	LibItem *it = lib_find(det.kind, det.hex, true);
	if (it) { it->tags ^= 1ull << bit; lib_touch(); lv_dirty = true; }
	sfx_play(S_TOGGLE);
}

static void ctag_keyboard(void)
{
	int slot = -1;
	for (int j = 0; j < CTAG_MAX; j++) if (!lib_ctag[j][0]) { slot = j; break; }
	if (slot < 0) { toast("You have 32 tags of your own already - delete one first", C_AMBER); return; }
	SwkbdState kb;
	char out[24];
	swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, sizeof out - 1);
	swkbdSetHintText(&kb, "New tag (like a folder name)");
	if (swkbdInputText(&kb, out, sizeof out) != SWKBD_BUTTON_CONFIRM || !out[0]) return;
	for (char *c = out; *c; c++) if (*c == '\t' || *c == '\n') *c = ' ';
	snprintf(lib_ctag[slot], sizeof lib_ctag[0], "%s", out);
	LibItem *it = lib_find(det.kind, det.hex, true);   // (and put it on this theme)
	if (it) it->tags |= 1ull << (32 + slot);
	lib_touch();
	lv_dirty = true;
	sfx_play(S_DONE);
}

static bool tags_input(u32 down, u32 rep, touchPosition tp)
{
	if (!xtag_on) return false;
	int n = tag_total() + 1;
	u32 held = hidKeysHeld();
	if ((down & KEY_B) || ((down & KEY_TOUCH) && hit(B_XT_DONE, tp))) { xtag_on = false; sfx_play(S_BACK); return true; }
	int old = tg_sel;
	if ((rep & KEY_RIGHT) && tg_sel + 1 < n) tg_sel++;
	if ((rep & KEY_LEFT) && tg_sel > 0) tg_sel--;
	if ((rep & KEY_DOWN) && tg_sel + TG_COLS < n) tg_sel += TG_COLS;
	if ((rep & KEY_UP) && tg_sel >= TG_COLS) tg_sel -= TG_COLS;
	if (tg_sel >= n) tg_sel = n - 1;
	if (tg_sel != old) { sfx_play(S_MOVE); tags_keep_visible(); }
	if (down & KEY_A) tag_activate(tg_sel);
	if ((down & KEY_X) && tg_sel < n - 1) {
		int bit = tag_bit_at(tg_sel);
		if (bit >= 32) {
			if (tg_del_i != tg_sel || g_time - tg_del_t > 3) { tg_del_i = tg_sel; tg_del_t = g_time; toast("Press " G_X " again to delete this tag from everything", C_AMBER); }
			else {
				for (int i = 0; i < lib_n; i++) lib_it[i].tags &= ~(1ull << bit);
				lib_ctag[bit - 32][0] = 0;
				tg_del_i = -1;
				lib_touch(); lv_dirty = true;
				toast("Tag deleted", C_DIM);
				sfx_play(S_BACK);
			}
		}
	}
	// touch: drag scrolls, a tap toggles
	int rows = (n + TG_COLS - 1) / TG_COLS, maxs = rows > TG_ROWS ? rows - TG_ROWS : 0;
	if ((down & KEY_TOUCH) && tp.py >= TG_TOP && tp.py < 204) { tg_drag = true; tg_moved = false; tg_ty0 = tp.py; tg_tx0 = tp.px; tg_scroll0 = tg_scroll; }
	else if (tg_drag && (held & KEY_TOUCH)) {
		int dy = tp.py - tg_ty0;
		if (abs(dy) > 8) tg_moved = true;
		if (tg_moved) { tg_scroll = tg_scroll0 - dy / TG_STEP; if (tg_scroll < 0) tg_scroll = 0; if (tg_scroll > maxs) tg_scroll = maxs; }
	} else if (tg_drag) {
		tg_drag = false;
		if (!tg_moved) {
			for (int i = 0; i < n; i++) {
				float x, y;
				tag_cell(i, &x, &y);
				if (y < TG_TOP - 1 || y > TG_TOP + (TG_ROWS - 1) * TG_STEP + 1) continue;
				if (tg_ty0 >= y && tg_ty0 < y + 30 && tg_tx0 >= x && tg_tx0 < x + 96) { tg_sel = i; tag_activate(i); break; }
			}
		}
	}
	return true;
}

// ---- D-pad / circle pad focus on the details page buttons. A presses the focused button
// (the top-left one keeps A's usual job: Get / Install). The ring shows once you use the D-pad.
static int df_r, df_c;
static bool df_vis;
static char df_hex[12];

// the buttons of row r (only the ones on screen); returns how many
static int df_row(int r, Rect *out)
{
	int n = 0;
	bool local = det_local();
	switch (r) {
	case 0:
		if (!local && B_D_DL.w > 0) out[n++] = B_D_DL;
		if (det.kind != K_BADGE) out[n++] = B_D_INST;
		break;
	case 1: out[n++] = B_D_FAV; out[n++] = B_D_BGM; break;
	case 2: out[n++] = B_D_FULL; out[n++] = B_D_SFX; break;
	default: out[n++] = B_DX1; out[n++] = B_DX2; out[n++] = B_DX3; break;
	}
	return n;
}

// (main loop, details page) turns D-pad moves into focus and A on a focused button into its tap
static void detail_focus_input(u32 *down, u32 rep, touchPosition *tp)
{
	if (strcmp(df_hex, det.hex)) { snprintf(df_hex, sizeof df_hex, "%s", det.hex); df_r = df_c = 0; df_vis = false; }
	if (*down & KEY_TOUCH) { df_vis = false; return; }
	Rect row[3];
	int n = df_row(df_r, row);
	if (!n) { df_r = 1; n = df_row(df_r, row); }
	int or_ = df_r, oc = df_c;
	if (rep & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) {
		if (!df_vis) df_vis = true;                     // (first press just shows where you are)
		else {
			if ((rep & KEY_RIGHT) && df_c + 1 < n) df_c++;
			if ((rep & KEY_LEFT) && df_c > 0) df_c--;
			int nr = df_r + ((rep & KEY_DOWN) ? 1 : (rep & KEY_UP) ? -1 : 0);
			if (nr != df_r && nr >= 0 && nr <= 3) {
				Rect r2[3];
				int n2 = df_row(nr, r2);
				if (!n2 && nr == 0) n2 = 0;
				if (n2) {
					// keep about the same horizontal spot
					float cx = row[df_c < n ? df_c : n - 1].x + row[df_c < n ? df_c : n - 1].w / 2;
					int best = 0;
					for (int i = 1; i < n2; i++)
						if (fabsf(r2[i].x + r2[i].w / 2 - cx) < fabsf(r2[best].x + r2[best].w / 2 - cx)) best = i;
					df_r = nr; df_c = best;
				}
			}
		}
		if (df_r != or_ || df_c != oc || df_vis) sfx_play(S_MOVE);
	}
	n = df_row(df_r, row);
	if (df_c >= n) df_c = n ? n - 1 : 0;
	// A on anything but the first button: press that button (same as tapping it)
	if ((*down & KEY_A) && df_vis && n && !(df_r == 0 && df_c == 0)) {
		Rect b = row[df_c];
		*down = (*down & ~KEY_A) | KEY_TOUCH;
		tp->px = (u16)(b.x + b.w / 2);
		tp->py = (u16)(b.y + b.h / 2);
		df_vis = true;
	}
}

static void detail_focus_draw(void)
{
	if (!df_vis || xtag_on || xqr_on) return;
	Rect row[3];
	int n = df_row(df_r, row);
	if (!n) return;
	Rect b = row[df_c < n ? df_c : n - 1];
	float p = 0.5f + 0.5f * sinf(g_time * 6);
	rframe(b.x - 3, b.y - 3, b.w + 6, b.h + 6, 14, 2.5f, C_TEXT, 0);
	rframe(b.x - 5, b.y - 5, b.w + 10, b.h + 10, 16, 1.5f, rgba(P_ACC_HI, (u8)(80 + 120 * p)), 0);
}

// true if it used the tap
static bool detail_row_input(u32 down, touchPosition tp)
{
	if (!(down & KEY_TOUCH)) return false;
	bool local = det_local();
	if (hit(B_DX1, tp)) {
		if (local) { xtag_on = true; tg_sel = 0; tg_scroll = 0; sfx_play(S_OPEN); }
		else follow_toggle(det.creator, det.hex[0] == 'P' ? "" : det.creator_uuid);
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

// ================================================================ main-loop hooks
static void extras_tick(void)
{
	ach_check();
	follow_tick();
	random_splash_tick();
	roulette_tick();
	if (want_kb_set) { want_kb_set = false; shuffle_set_keyboard(); }
	if (want_kb_ctag) { want_kb_ctag = false; ctag_keyboard(); }
}

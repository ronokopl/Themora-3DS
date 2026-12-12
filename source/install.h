#pragma once
#include <3ds.h>
#include <stdbool.h>

// Installs downloaded zips, like Anemone3DS:
//  - one theme (body_LZ.bin + optional bgm.bcstm) into the HOME Menu theme data, selected right away
//  - 2..10 themes as HOME Menu theme shuffle
//  - a splash screen (splash.bin / splashbottom.bin) to sdmc:/luma/ for Luma3DS
// Runs in a background thread.
enum { TI_IDLE, TI_BUSY, TI_DONE, TI_FAIL };
enum { TJ_THEME, TJ_SHUFFLE, TJ_SPLASH };
#define SHUFFLE_MAX 10

typedef struct {
	volatile int state;
	volatile int step, steps;  // progress: step of steps
	int job;                   // TJ_*
	char hex[12];              // which item is being installed (single theme / splash)
	char name[96];
	char what[64];             // what it is doing right now
	char msg[160];
} ThemeInstall;

extern ThemeInstall g_tinst;
enum { TM_FULL, TM_NOBGM, TM_BGMONLY };
void theme_install_start(const char *zip_path, const char *hex, const char *name, int mode);
void shuffle_install_start(const char *const *zip_paths, int n);
void splash_install_start(const char *zip_path, const char *hex, const char *name);
bool theme_install_busy(void);
void theme_install_init(void);   // once at startup: makes the installer thread
void theme_install_exit(void);

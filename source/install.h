#pragma once
#include <3ds.h>
#include <stdbool.h>

// Installs a downloaded theme zip (body_LZ.bin + optional bgm.bcstm) straight into the HOME Menu,
// like Anemone3DS's single-theme install. Runs in a background thread.
enum { TI_IDLE, TI_BUSY, TI_DONE, TI_FAIL };

typedef struct {
	volatile int state;
	char hex[12];      // which item is being installed
	char msg[160];
} ThemeInstall;

extern ThemeInstall g_tinst;
void theme_install_start(const char *zip_path, const char *hex);
bool theme_install_busy(void);

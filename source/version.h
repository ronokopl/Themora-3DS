#pragma once
// build.sh reads APP_VERSION_BASE for the CIA title version. Keep the release tag (vX.Y.Z) in step.
#define APP_VERSION_BASE "2.4.2"
// Test builds (./build.sh test): shown as "x.y.z-test", the CIA version is 0.0.1 so any public
// release installs over them, and the updater always offers the latest public release.
#ifdef TEST_BUILD
#define APP_VERSION APP_VERSION_BASE "-test"
#else
#define APP_VERSION APP_VERSION_BASE
#endif

#pragma once
#include <3ds.h>

// Background jobs (theme and badge installs, the SD card scan, the colour check) run one after
// another on the first picture loader, between pictures: the 3DS lets an app have only 32
// threads and most are taken before the app starts, so making a thread per job failed.
void jobs_init(void (*kick)(void));
// prio_delta: the job's priority next to the main thread's (-1: above the UI, +1: below).
// after_ms: not before this many ms from now. false if the queue is full.
bool jobs_run(ThreadFunc fn, void *arg, int prio_delta);
bool jobs_run_after(ThreadFunc fn, void *arg, int prio_delta, u32 after_ms);
// the loader calls this between pictures: runs one job that's due. true if it ran one.
bool jobs_poll(void);
// an install (or other job) is waiting: long jobs should stop early to let it run
bool jobs_waiting(void);

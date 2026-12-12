#pragma once
#include <3ds.h>

// One background thread, made once at startup, that runs jobs one after another (theme and
// badge installs, the SD card scan, the colour check). The 3DS only lets an app have a few
// threads; making a new one per job could fail later on ("couldn't start the installer").
void jobs_init(void);
void jobs_exit(void);
// prio_delta: the job's priority next to the main thread's (-1: above the UI, +1: below).
// false if the job thread is missing or the queue is full.
bool jobs_run(ThreadFunc fn, void *arg, int prio_delta);
// an install (or other job) is waiting: long jobs should stop early to let it run
bool jobs_waiting(void);

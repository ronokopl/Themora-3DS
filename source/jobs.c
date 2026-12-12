#include "jobs.h"

#define JOBS_MAX 8
typedef struct { ThreadFunc fn; void *arg; int delta; } Job;
static Job q[JOBS_MAX];
static int qn;
static LightLock lk = 1;
static LightEvent ev;
static Thread th;
static volatile bool quit;
static s32 base_prio = 0x30;

static void loop(void *arg)
{
	(void)arg;
	while (!quit) {
		Job j = { 0 };
		LightLock_Lock(&lk);
		if (qn) { j = q[0]; for (int i = 1; i < qn; i++) q[i - 1] = q[i]; qn--; }
		LightLock_Unlock(&lk);
		if (!j.fn) { LightEvent_WaitTimeout(&ev, 500 * 1000000LL); continue; }
		svcSetThreadPriority(CUR_THREAD_HANDLE, base_prio + j.delta);
		j.fn(j.arg);
	}
}

void jobs_init(void)
{
	LightEvent_Init(&ev, RESET_ONESHOT);
	svcGetThreadPriority(&base_prio, CUR_THREAD_HANDLE);
	th = threadCreate(loop, NULL, 64 * 1024, base_prio - 1, -2, false);
}

void jobs_exit(void)
{
	if (!th) return;
	quit = true;
	LightEvent_Signal(&ev);
	threadJoin(th, 5000000000ULL);
	threadFree(th);
	th = NULL;
}

bool jobs_run(ThreadFunc fn, void *arg, int prio_delta)
{
	if (!th) return false;
	bool ok = false;
	LightLock_Lock(&lk);
	if (qn < JOBS_MAX) { q[qn++] = (Job){ fn, arg, prio_delta }; ok = true; }
	LightLock_Unlock(&lk);
	if (ok) LightEvent_Signal(&ev);
	return ok;
}

bool jobs_waiting(void) { return qn > 0; }

#include "jobs.h"

#define JOBS_MAX 8
typedef struct { ThreadFunc fn; void *arg; int delta; u64 at; } Job;
static Job q[JOBS_MAX];
static int qn;
static LightLock lk = 1;
static s32 main_prio = 0x30;
static void (*kick_fn)(void);

void jobs_init(void (*kick)(void))
{
	kick_fn = kick;
	svcGetThreadPriority(&main_prio, CUR_THREAD_HANDLE);
}

bool jobs_run_after(ThreadFunc fn, void *arg, int prio_delta, u32 after_ms)
{
	bool ok = false;
	LightLock_Lock(&lk);
	if (qn < JOBS_MAX) { q[qn++] = (Job){ fn, arg, prio_delta, osGetTime() + after_ms }; ok = true; }
	LightLock_Unlock(&lk);
	if (ok && kick_fn) kick_fn();
	return ok;
}

bool jobs_run(ThreadFunc fn, void *arg, int prio_delta) { return jobs_run_after(fn, arg, prio_delta, 0); }

bool jobs_poll(void)
{
	Job j = { 0 };
	u64 now = osGetTime();
	LightLock_Lock(&lk);
	for (int i = 0; i < qn; i++) {
		if (q[i].at > now) continue;
		j = q[i];
		for (int k = i + 1; k < qn; k++) q[k - 1] = q[k];
		qn--;
		break;
	}
	LightLock_Unlock(&lk);
	if (!j.fn) return false;
	s32 mine = main_prio + 1;
	svcGetThreadPriority(&mine, CUR_THREAD_HANDLE);
	svcSetThreadPriority(CUR_THREAD_HANDLE, main_prio + j.delta);
	j.fn(j.arg);
	svcSetThreadPriority(CUR_THREAD_HANDLE, mine);
	return true;
}

bool jobs_waiting(void)
{
	u64 now = osGetTime();
	bool r = false;
	LightLock_Lock(&lk);
	for (int i = 0; i < qn && !r; i++) r = q[i].at <= now;
	LightLock_Unlock(&lk);
	return r;
}

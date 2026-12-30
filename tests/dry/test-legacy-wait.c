/*
 * Host test for 0x00222C00 and the family-2 timer. It runs the real functions,
 * extracted from driver/Ioctl.c. The kernel waits are modelled: a wait returns
 * at once and records the time it would have taken.
 */
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
#define LECS65_MAX_LEGACY_WAIT_MS 214748UL
typedef struct { int Signaled; } KEVENT;
typedef struct { int Signaled; } KTIMER;
typedef struct _LECS65_DEVICE_EXTENSION {
    KEVENT IoClosingEvent;
    BOOLEAN LegacyTimerInitialized;
    KTIMER LegacyTimer;
    LARGE_INTEGER LegacyTimerStartTime;
    ULONG LegacyTimerDurationMs;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static LECS65_DEVICE_EXTENSION Dev;
static LONGLONG Waited, Due, Now; /* 100 ns, 100 ns, performance counter at 10 MHz */
static int Sets, Checks, Failures;

static NTSTATUS HostWait(void* object, LARGE_INTEGER* timeout)
{
    Waited = 0;
    if (object == (void*)&Dev.IoClosingEvent ? Dev.IoClosingEvent.Signaled : Dev.LegacyTimer.Signaled) return STATUS_SUCCESS;
    Waited = -timeout->QuadPart;
    return STATUS_TIMEOUT;
}
static NTSTATUS HostWaitMany(ULONG n, PVOID* o, int alertable, LARGE_INTEGER* timeout)
{
    if (n != 2 || o[0] != (PVOID)&Dev.LegacyTimer || o[1] != (PVOID)&Dev.IoClosingEvent || !alertable || timeout != NULL) return STATUS_UNSUCCESSFUL;
    if (Dev.LegacyTimer.Signaled) return STATUS_WAIT_0;
    if (Dev.IoClosingEvent.Signaled) return STATUS_WAIT_1;
    return STATUS_ALERTED; /* the model has no other way to end this wait */
}
static LARGE_INTEGER HostCounter(LARGE_INTEGER* f) { LARGE_INTEGER n; f->QuadPart = 10000000; n.QuadPart = Now; return n; }

#define Executive 0
#define KernelMode 0
#define NotificationTimer 0
#define WaitAny 1
#define KeWaitForSingleObject(o, a, b, c, t) HostWait((void*)(o), (t))
#define KeWaitForMultipleObjects(n, o, w, a, b, c, t, k) HostWaitMany((n), (o), (c), (t))
#define KeInitializeTimerEx(t, k) ((t)->Signaled = 1) /* never armed: treated as expired */
#define KeSetTimer(t, d, p) (Sets++, Due = -(d).QuadPart, (t)->Signaled = 0)
#define KeQueryPerformanceCounter(f) HostCounter(f)

#pragma warning(disable: 4127 4245)
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++; if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
}
static void Reset(void) { memset(&Dev, 0, sizeof(Dev)); Waited = Due = Now = 0; Sets = 0; }

int main(void)
{
    const LONGLONG limit = 2147480000LL; /* 214748 ms; 2^31 units are 214748.3648 ms */

    Reset(); Check(LecLegacyDelay(&Dev, 1) == STATUS_SUCCESS && Waited == 10000, "delay of 1 ms");
    Reset(); Check(LecLegacyDelay(&Dev, 214748) == STATUS_SUCCESS && Waited == limit, "longest delay of the original is kept");
    Reset(); Check(LecLegacyDelay(&Dev, 214749) == STATUS_SUCCESS && Waited == limit, "delay above it is limited");
    Reset(); Check(LecLegacyDelay(&Dev, 0xFFFFFFFFUL) == STATUS_SUCCESS && Waited == limit, "49-day delay is limited");
    Reset(); Dev.IoClosingEvent.Signaled = 1;
    Check(LecLegacyDelay(&Dev, 0xFFFFFFFFUL) == STATUS_DEVICE_NOT_READY && Waited == 0, "delay ends when admission closes");

    Reset(); Check(LecLegacyTimerArmOrExtend(&Dev, 100) == STATUS_SUCCESS && Sets == 1 && Due == 1000000 && Dev.LegacyTimerDurationMs == 100, "timer of 100 ms");
    Now = 300000; Check(LecLegacyTimerArmOrExtend(&Dev, 10) == STATUS_SUCCESS && Sets == 1, "shorter request keeps the running timer");
    Now = 950000; Check(LecLegacyTimerArmOrExtend(&Dev, 10) == STATUS_SUCCESS && Sets == 2 && Due == 100000, "request beyond the rest extends the timer");
    Reset(); Check(LecLegacyTimerArmOrExtend(&Dev, 0) == STATUS_SUCCESS && Sets == 1 && Due == 10000, "timer of 0 ms still arms 1 ms");
    Reset(); Check(LecLegacyTimerArmOrExtend(&Dev, 0xFFFFFFFFUL) == STATUS_SUCCESS && Due == limit && Dev.LegacyTimerDurationMs == LECS65_MAX_LEGACY_WAIT_MS, "49-day timer is limited");
    Now = 10000000; Check(LecLegacyTimerArmOrExtend(&Dev, 10) == STATUS_SUCCESS && Sets == 1, "a limited timer is still compared correctly");

    Reset(); Dev.LegacyTimer.Signaled = 1; Check(LecLegacyTimerWait(&Dev) == STATUS_SUCCESS, "wait ends when the timer expires");
    Dev.IoClosingEvent.Signaled = 1; Check(LecLegacyTimerWait(&Dev) == STATUS_SUCCESS, "an expired timer wins over closing");
    Dev.LegacyTimer.Signaled = 0; Check(LecLegacyTimerWait(&Dev) == STATUS_DEVICE_NOT_READY, "wait ends when admission closes");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

/*
 * Host test for the register sequence after sleep. It runs the real functions,
 * extracted from driver/Ioctl.c and driver/Device.c, against recorded registers and compares every
 * access with the order of the original driver (0x1381E, 0x1260E, 0x126EE,
 * 0x11A30, 0x174C8) and of its startup probe (0x12FDE).
 */
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
typedef UCHAR HOST_IRQL;
#define KIRQL HOST_IRQL
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define LECS65_BAR_COUNT 3
#define LECS65_BAR0_START_OFFSET 0x000
#define LECS65_BAR1_ITMODE_OFFSET 0x000
#define LECS65_BAR2_BUZZER_OFFSET 0x000
#define KeDelayExecutionThread(m, a, t) (sprintf(Log + strlen(Log), "%lldus ", -(t)->QuadPart / 10), 0)
#define IO_NO_INCREMENT 0
typedef struct { UCHAR* Bar[3]; ULONG BarLength[3]; BOOLEAN Started; volatile LONG DmaHardwareUnavailable, LegacyErrmShadow;
    volatile ULONG InterruptEnableShadow; ULONG ResumeInterruptMask; int LegacyEventLock; int *LegacyEvent0, *LegacyEvent2, *LegacyEvent3, *LegacyEvent4; void* LegacyClientFile; BOOLEAN LegacyClientPaused;
    USHORT LegacyCommandPendingMask, LegacyCommandEnableMask, LegacyMamShadow[256], LegacyMamSeqShadow[256];
    BOOLEAN LegacyMamShadowInitialized, LegacyMamSeqShadowInitialized; } LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static UCHAR Bar0[0x200], Bar1[0x1000], Bar2[0x10];
static LECS65_DEVICE_EXTENSION Dev;
static char Log[1024];
static int Checks, Failures, Lock, Event0, Event2, Down, Ready, Answers, References, Base, CloseInWait, FileA, FileB;
typedef int* PKEVENT;
typedef void* PFILE_OBJECT;
typedef char KPROCESSOR_MODE;
static int EventType, *ExEventObjectType = &EventType;

static const char* Name(const volatile void* p, char* text)
{
    const UCHAR* b = (const UCHAR*)p;
    if (b >= Bar0 && b < Bar0 + sizeof(Bar0)) sprintf(text, "0:%03X", (unsigned)(b - Bar0));
    else if (b >= Bar2 && b < Bar2 + sizeof(Bar2)) sprintf(text, "2:%03X", (unsigned)(b - Bar2));
    else sprintf(text, "1:%03X", (unsigned)(b - Bar1));
    return text;
}
static ULONG HostRead(volatile ULONG* p) { char n[16]; sprintf(Log + strlen(Log), "r%s ", Name(p, n)); return *p; }
static void HostWrite(volatile ULONG* p, ULONG v)
{
    char n[16]; sprintf(Log + strlen(Log), "w%s=%lX ", Name(p, n), v);
    if (p == (volatile ULONG*)(Bar0 + 0x84) && Dev.DmaHardwareUnavailable) strcat(Log, "TOO-EARLY ");
}
#define READ_REGISTER_ULONG(r) HostRead(r)
#define WRITE_REGISTER_ULONG(r, v) HostWrite((r), (v))
#define KeAcquireSpinLock(l, i) (*(i) = 0, Lock++)
#define KeReleaseSpinLock(l, i) ((void)(i), Lock--)
#define KeSetEvent(e, a, b) (*(e) = Lock)
#define KeClearEvent(e) (*(e) = 0)
#define ObReferenceObject(e) (References++)
#define ObDereferenceObject(e) (References--)
#define LECS65_CLIENT_PAUSE_MS 30000UL
void LecReleaseClientEvents(PLECS65_DEVICE_EXTENSION, PFILE_OBJECT);
static NTSTATUS HostWait(int* e, LARGE_INTEGER* t)
{
    sprintf(Log + strlen(Log), "%swait%lld ", e == &Ready && !Ready && Down && !Lock && References == Base + 1 ? "" : "WRONG-", -t->QuadPart / 10000);
    if (CloseInWait) { LecReleaseClientEvents(&Dev, &FileA); return Ready ? STATUS_SUCCESS : (strcat(Log, "NOT-WOKEN "), STATUS_TIMEOUT); }
    Dev.LegacyEvent3 = Dev.LegacyEvent4 = NULL;
    return Answers ? STATUS_SUCCESS : STATUS_TIMEOUT;
}
static NTSTATUS HostByHandle(void* h, PKEVENT* e)
{
    static PKEVENT events[] = { NULL, &Event2, &Down, &Ready };
    if ((size_t)h == 0 || (size_t)h > 3) return STATUS_INVALID_HANDLE;
    *e = events[(size_t)h]; References++; return STATUS_SUCCESS;
}
#define ObReferenceObjectByHandle(h, a, t, m, e, i) ((void)(m), (void)(t), HostByHandle((h), (PKEVENT*)(e)))
#define KeWaitForSingleObject(e, a, b, c, t) HostWait((e), (t))
#define LecTrace(...) ((void)0)
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++; if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) printf("      log: %s\n", Log);
}
static void Reset(ULONG intst, ULONG errs, ULONG hwint)
{
    memset(&Dev, 0, sizeof(Dev)); memset(Bar0, 0, sizeof(Bar0)); memset(Bar1, 0, sizeof(Bar1)); memset(Bar2, 0, sizeof(Bar2)); Log[0] = 0; Event0 = Event2 = 0;
    Dev.Bar[0] = Bar0; Dev.Bar[1] = Bar1; Dev.BarLength[0] = sizeof(Bar0); Dev.BarLength[1] = sizeof(Bar1); Dev.Bar[2] = Bar2; Dev.BarLength[2] = sizeof(Bar2);
    Dev.Started = TRUE; Dev.DmaHardwareUnavailable = 1; Dev.LegacyErrmShadow = 0x55; Dev.ResumeInterruptMask = 0x0E;
    memset(Dev.LegacyMamShadow, 0xFF, sizeof(Dev.LegacyMamShadow)); memset(Dev.LegacyMamSeqShadow, 0xFF, sizeof(Dev.LegacyMamSeqShadow));
    *(ULONG*)(Bar0 + 0x80) = intst; *(ULONG*)(Bar0 + 0x04) = errs; *(ULONG*)(Bar1 + 0x410) = hwint;
}
#define CLEAR "w1:008=3 w0:080=FFFFFFFF r0:080 "

int main(void)
{
    Reset(0, 0, 0);
    Check(NT_SUCCESS(LecRestoreHardwareState(&Dev)) &&
        strcmp(Log, "r0:080 w0:080=0 w0:008=FFFFFFFF w1:080=0 " CLEAR "r1:410 w0:084=E ") == 0, "an untouched board gets the original sequence");
    Check(!Dev.DmaHardwareUnavailable && Dev.InterruptEnableShadow == 0x0E && Dev.LegacyErrmShadow == -1, "the driver state matches the registers");

    Reset(0x0F, 0x0C01, 0);
    Check(NT_SUCCESS(LecRestoreHardwareState(&Dev)) &&
        strcmp(Log, "r0:080 w0:048=0 r0:004 w1:004=3 w0:004=C01 w1:008=1 w1:008=2 w0:080=F w0:008=FFFFFFFF w1:080=0 " CLEAR "r1:410 w0:084=E ") == 0,
        "latched sources are acknowledged first");

    Reset(0, 0, 0); Dev.LegacyMamShadowInitialized = Dev.LegacyMamSeqShadowInitialized = TRUE;
    Dev.LegacyMamShadow[1] = 0x1234; Dev.LegacyMamShadow[255] = 0; Dev.LegacyMamSeqShadow[0] = 0x41;
    Check(NT_SUCCESS(LecRestoreHardwareState(&Dev)) &&
        strcmp(Log, "r0:080 w0:080=0 w0:008=FFFFFFFF w1:080=0 w1:040=11234 w1:040=FF0000 w1:040=FF0000 w1:060=41 w1:060=41 " CLEAR "r1:410 w0:084=E ") == 0,
        "memory settings of the client are written again, the last one twice");

    Reset(0, 0, 0x1220); Dev.LegacyCommandEnableMask = 0x0A20; Dev.LegacyEvent0 = &Event0;
    Check(NT_SUCCESS(LecRestoreHardwareState(&Dev)) && strstr(Log, "r1:410 w1:410=1200 w0:084=E ") != NULL &&
        Dev.LegacyCommandPendingMask == 0x20 && Event0 == 1 && Lock == 0, "command status 0x20 is cleared alone and reported");
    Reset(0, 0, 0x1200); Dev.LegacyCommandEnableMask = 0x0A20; Dev.LegacyEvent0 = &Event0;
    Check(NT_SUCCESS(LecRestoreHardwareState(&Dev)) && strstr(Log, "w1:410") == NULL && Dev.LegacyCommandPendingMask == 0 && Event0 == 0, "other command status is left for the interrupt");

    Reset(0, 0, 0); Dev.BarLength[1] = 0x400;
    Check(!NT_SUCCESS(LecRestoreHardwareState(&Dev)) && Log[0] == 0 && Dev.DmaHardwareUnavailable, "a missing register stops it before the first access");

    Reset(0x0D, 0, 0);
    Check(NT_SUCCESS(LecResetLegacyInterruptState(&Dev)) && strcmp(Log, "r0:080 w0:048=0 w1:008=1 w1:008=2 w0:080=D " CLEAR) == 0, "the reset command keeps its sequence");

    Reset(0, 0, 0); LecPauseLegacyClient(&Dev); LecSignalLegacyResume(&Dev);
    Check(Log[0] == 0 && Lock == 0 && !Dev.LegacyClientPaused, "without a client nothing is asked");
    for (Answers = 1; Answers >= 0; Answers--) {
        Reset(0, 0, 0); Dev.LegacyEvent2 = &Event2; Dev.LegacyEvent3 = &Down; Dev.LegacyEvent4 = &Ready; Down = 0; Ready = 1;
        LecPauseLegacyClient(&Dev);
        Check(strcmp(Log, "wait30000 ") == 0 && Down == 1 && Event2 == 0 && References == 0 && Lock == 0 && Dev.LegacyClientPaused, "the client is asked once and gets 30 s, an old answer does not count");
        Dev.LegacyEvent3 = &Down; Dev.LegacyEvent4 = &Ready; LecPauseLegacyClient(&Dev);
        Check(strcmp(Log, "wait30000 ") == 0, "a paused client is not asked again");
        LecSignalLegacyResume(&Dev);
        Check(Event2 == 1 && Event0 == 0 && Lock == 0 && !Dev.LegacyClientPaused, "it learns of the wake through the first of its three events");
        Event2 = 0; LecSignalLegacyResume(&Dev);
        Check(Event2 == 0, "a client that is not paused gets no signal it would keep");
    }
    for (CloseInWait = 0; CloseInWait <= 1; CloseInWait++) {
        ULONG handles[3] = { 1, 2, 3 };
        Reset(0, 0, 0); References = 0; Base = 3; Down = Ready = 0;
        Check(LecIoctlSetThreeEvents(&Dev, handles, sizeof(handles), 0, 1, &FileA) == STATUS_SUCCESS && References == 3 && Dev.LegacyClientFile == &FileA, "the driver keeps the events and the handle they came through");
        LecReleaseClientEvents(&Dev, &FileB); LecReleaseClientEvents(&Dev, NULL);
        Check(References == 3 && Dev.LegacyEvent4 == &Ready, "another handle that closes changes nothing");
        if (CloseInWait) {
            LecPauseLegacyClient(&Dev);
            Check(strcmp(Log, "wait30000 ") == 0, "a client that ends while it is asked also ends the wait");
        } else LecReleaseClientEvents(&Dev, &FileA);
        Check(References == 0 && Lock == 0 && !Dev.LegacyEvent2 && !Dev.LegacyEvent3 && !Dev.LegacyEvent4 && !Dev.LegacyClientFile && !Dev.LegacyClientPaused, "after its handle is closed nothing is left");
        Log[0] = 0; Down = 0; Event2 = 0; LecPauseLegacyClient(&Dev); LecSignalLegacyResume(&Dev);
        Check(Log[0] == 0 && Down == 0 && Event2 == 0, "a client that is gone is not asked, so sleep does not wait");
        handles[2] = 9; References = 0;
        Check(LecIoctlSetThreeEvents(&Dev, handles, sizeof(handles), 0, 1, &FileA) == STATUS_INVALID_HANDLE && References == 0 && !Dev.LegacyClientFile, "a bad handle registers nothing");
    }
    CloseInWait = 0;

    Reset(0, 0, 0); *(ULONG*)Bar0 = 0x41;
    Check(LecRunLegacyStartupProbe(&Dev) == STATUS_SUCCESS &&
        strcmp(Log, "w0:000=1 100us r0:000 w2:000=1 300000us w2:000=0 w1:000=7 500us w2:000=1 300000us w2:000=0 w1:000=3 ") == 0, "the startup probe keeps its sequence");
    Reset(0, 0, 0); *(ULONG*)Bar0 = 0x40;
    Check(LecRunLegacyStartupProbe(&Dev) == STATUS_UNSUCCESSFUL && strcmp(Log, "w0:000=1 100us r0:000 w2:000=1 1200000us w2:000=0 ") == 0, "a clear bit 0 is refused with the long signal");
    Reset(0, 0, 0); *(ULONG*)Bar0 = 0xFFFFFFFF;
    Check(LecRunLegacyStartupProbe(&Dev) == STATUS_DEVICE_NOT_CONNECTED && strcmp(Log, "w0:000=1 100us r0:000 ") == 0, "a board that does not answer is not touched further");

    Reset(0, 0, 0); *(ULONG*)Bar0 = 0x41;
    Check(LecStartBoard(&Dev) == STATUS_SUCCESS && strcmp(Log, "r0:000 w0:000=1 100us r0:000 ") == 0, "a START attempt is silent and touches only START");
    Reset(0, 0, 0); *(ULONG*)Bar0 = 0x40;
    Check(LecStartBoard(&Dev) == STATUS_DEVICE_NOT_READY && strcmp(Log, "r0:000 w0:000=1 100us r0:000 ") == 0, "it fails silently while bit 0 stays clear");
    Reset(0, 0, 0); *(ULONG*)Bar0 = 0xFFFFFFFF;
    Check(LecStartBoard(&Dev) == STATUS_DEVICE_NOT_CONNECTED, "and while the board does not answer");
    Reset(0, 0, 0); Dev.Started = FALSE;
    Check(!NT_SUCCESS(LecStartBoard(&Dev)) && Log[0] == 0, "a device that is not started is not touched");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

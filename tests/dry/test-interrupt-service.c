/*
 * Host test for the interrupt service routine and its DPC. It runs the real
 * functions, extracted from driver/Acquisition.c, with the real completion
 * tracker against a small register model.
 */
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../../driver/DmaCompletion.c"

#define LECS65_BAR0_ERRS 0x004
#define LECS65_BAR0_ERRM 0x008
#define LECS65_BAR0_IIMCL 0x048
#define LECS65_BAR0_INTST 0x080
#define LECS65_BAR1_CLRERR 0x004
#define LECS65_BAR1_CLRIRQ 0x008
#define LECS65_BAR1_HWINT 0x410

typedef void* PKINTERRUPT;
typedef int KDPC, *PKDPC, KEVENT, *PKEVENT;
typedef struct _LECS65_TRANSFER { KEVENT CompletionEvent; } LECS65_TRANSFER, *PLECS65_TRANSFER;
typedef struct _LECS65_DEVICE_EXTENSION {
    BOOLEAN Started; volatile LONG DmaHardwareUnavailable;
    UCHAR* Bar[2]; ULONG BarLength[2];
    volatile ULONG InterruptEnableShadow, InterruptPendingShadow;
    volatile LONG LegacyErrorStatusLatch, LegacyErrmShadow;
    KDPC InterruptDpc; KSPIN_LOCK DmaCompletionLock, LegacyEventLock;
    LECS65_DMA_COMPLETION_TRACKER DmaCompletion; volatile LONG64 DmaActiveGeneration;
    volatile PLECS65_TRANSFER CurrentTransfer;
    PKEVENT LegacyEvent0, LegacyEvent1; USHORT LegacyCommandPendingMask, LegacyCommandEnableMask;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static LECS65_DEVICE_EXTENSION Dev;
static LECS65_TRANSFER Transfer;
static UCHAR Bar0[0x200], Bar1[0x1000];
static KEVENT CommandEvent, ErrorEvent;
static int Queued, Persistent, Gone, Traces, Checks, Failures;
static ULONGLONG Generation;
static char Log[512];

static ULONG* Reg(UCHAR* bar, ULONG offset) { return (ULONG*)(bar + offset); }
static void Note(const char* format, ...)
{
    size_t n = strlen(Log); va_list a;
    va_start(a, format); vsnprintf(Log + n, sizeof(Log) - n, format, a); va_end(a);
}
static ULONG HostRead(volatile ULONG* r) { return Gone ? 0xFFFFFFFFUL : *r; }
static void HostWrite(volatile ULONG* r, ULONG v)
{
    int second = (UCHAR*)r >= Bar1 && (UCHAR*)r < Bar1 + sizeof(Bar1);
    ULONG offset = (ULONG)((UCHAR*)r - (second ? Bar1 : Bar0));
    Note("%d.%03lX=%lX ", second, offset, v);
    if (!second && (offset == LECS65_BAR0_INTST || offset == LECS65_BAR0_ERRS)) {
        *r &= ~v; /* write one to clear */
        if (Persistent && offset == LECS65_BAR0_INTST) *r |= 2UL;
        if (Persistent && offset == LECS65_BAR0_ERRS) *r |= v;
    } else *r = v;
}
static void HostTrace(const char* format, ...) { (void)format; Traces++; }

#undef UNREFERENCED_PARAMETER
#define UNREFERENCED_PARAMETER(p) ((void)(p))
#define READ_REGISTER_ULONG(r) HostRead(r)
#define WRITE_REGISTER_ULONG(r, v) HostWrite((r), (v))
#define KeStallExecutionProcessor(us) ((void)0)
#define KeInsertQueueDpc(d, a, b) (Queued = 1)
#define KeAcquireSpinLockAtDpcLevel(l) ((void)(l))
#define KeReleaseSpinLockFromDpcLevel(l) ((void)(l))
#define KeSetEvent(e, i, w) (++*(e))
#define IO_NO_INCREMENT 0
#define LecTrace HostTrace
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++; if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) printf("      phase %d done %d error %d latch %lX log %s\n", (int)LecDmaCompletionReadPhase(&Dev.DmaCompletion),
        Transfer.CompletionEvent, ErrorEvent, (ULONG)Dev.LegacyErrorStatusLatch, Log);
}
/* XStream leaves 0x0E enabled; a running transfer adds bit 0. */
static void Reset(int active)
{
    memset(&Dev, 0, sizeof(Dev)); memset(Bar0, 0, sizeof(Bar0)); memset(Bar1, 0, sizeof(Bar1));
    Dev.Started = TRUE; Dev.Bar[0] = Bar0; Dev.Bar[1] = Bar1; Dev.BarLength[0] = sizeof(Bar0); Dev.BarLength[1] = sizeof(Bar1);
    Dev.InterruptEnableShadow = 0x0F; Dev.LegacyErrmShadow = -1; Dev.LegacyEvent0 = &CommandEvent; Dev.LegacyEvent1 = &ErrorEvent;
    Transfer.CompletionEvent = CommandEvent = ErrorEvent = Queued = Persistent = Gone = Traces = 0; Log[0] = 0;
    LecDmaCompletionInitialize(&Dev.DmaCompletion); ++Generation;
    if (LecDmaCompletionPrepare(&Dev.DmaCompletion, Generation) && LecDmaCompletionArm(&Dev.DmaCompletion, Generation)) {
        Dev.CurrentTransfer = &Transfer; Dev.DmaActiveGeneration = (LONG64)Generation;
        if (active) (void)LecDmaCompletionPublishDeviceActive(&Dev.DmaCompletion, Generation);
    }
}
static int Interrupt(ULONG source, ULONG error)
{
    int mine;
    *Reg(Bar0, LECS65_BAR0_INTST) |= source; *Reg(Bar0, LECS65_BAR0_ERRS) |= error;
    mine = LecInterruptService(NULL, &Dev);
    if (Queued) { Queued = 0; LecInterruptDpc(NULL, &Dev, NULL, NULL); }
    return mine;
}
/* The request ends the way the wait and cleanup path does. TRUE: data go to the client. */
static int Delivered(void)
{
    BOOLEAN ok = Transfer.CompletionEvent != 0;
    return !LecDmaCompletionFinishCleanup(&Dev.DmaCompletion, Generation, ok, ok);
}

int main(void)
{
    Reset(1);
    Check(Interrupt(1, 0) && strcmp(Log, "0.048=0 0.080=1 ") == 0 && Transfer.CompletionEvent == 1 && ErrorEvent == 0 && Traces == 0 && Delivered(), "completion alone");
    Reset(1);
    Check(Interrupt(3, 0x0400) && Transfer.CompletionEvent == 1 && Delivered(), "completion together with a board error delivers the data");
    Check(ErrorEvent == 1 && Dev.LegacyErrorStatusLatch == 0x0400 && Traces == 1, "the error is still reported to the client");
    Check(strcmp(Log, "1.004=1 0.004=400 0.048=0 0.080=3 ") == 0 && *Reg(Bar0, LECS65_BAR0_INTST) == 0, "both sources are acknowledged in the original order");
    Reset(1);
    Check(Interrupt(2, 0x0400) && Transfer.CompletionEvent == 0 && Interrupt(1, 0) && Transfer.CompletionEvent == 1 && ErrorEvent == 1 && Delivered(), "error first, completion next: the same result");
    Reset(1);
    Check(Interrupt(1, 0) && Interrupt(2, 0x0400) && Transfer.CompletionEvent == 1 && ErrorEvent == 1 && Delivered(), "completion first, error next: the same result");
    Reset(1); Persistent = 1;
    Check(Interrupt(3, 0x2000) && Transfer.CompletionEvent == 1 && (ULONG)Dev.LegacyErrorStatusLatch == 0x80002000UL && strstr(Log, "0.008=") != NULL && Delivered(), "an error that stays asserted is masked and does not block the data");
    Reset(1);
    Check(Interrupt(2, 0x0400) && Transfer.CompletionEvent == 0 && ErrorEvent == 1 && !Delivered(), "an error without completion still ends in quarantine");
    Reset(1); Gone = 1;
    Check(!Interrupt(0, 0) && Log[0] == 0 && Transfer.CompletionEvent == 0 && ErrorEvent == 0 && Dev.LegacyErrorStatusLatch == 0 && !Delivered(), "a board that reads as all ones is no completion and leaves the shared line alone");
    Reset(0);
    Check(Interrupt(3, 0x0400) && Transfer.CompletionEvent == 0 && LecDmaCompletionReadPhase(&Dev.DmaCompletion) == LecDmaCompletionUnknownActive, "a completion before GO is still refused");
    Reset(1); Interrupt(3, 0x0400);
    Check(Interrupt(3, 0x0400) && Transfer.CompletionEvent == 1 && Delivered(), "a repeated completion signals once");
    Reset(1); Dev.InterruptEnableShadow = 0x0E;
    Check(Interrupt(3, 0x0400) && Transfer.CompletionEvent == 0 && LecDmaCompletionReadPhase(&Dev.DmaCompletion) == LecDmaCompletionDeviceActive, "a completion bit that is not enabled is ignored");
    Reset(1); Dev.CurrentTransfer = NULL; Dev.DmaActiveGeneration = 0;
    Check(Interrupt(3, 0x0400) && Transfer.CompletionEvent == 0 && ErrorEvent == 1, "without a transfer only the error is reported");
    Reset(1); Dev.InterruptEnableShadow = 0;
    Check(!Interrupt(3, 0x0400) && Log[0] == 0, "nothing enabled: the interrupt belongs to another device");
    Reset(1); Check(!Interrupt(0x20, 0) && Log[0] == 0, "a source that is not enabled is left alone");
    Reset(1); Dev.DmaHardwareUnavailable = 1; Check(!Interrupt(3, 0x0400) && Log[0] == 0, "a removed board is not touched");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

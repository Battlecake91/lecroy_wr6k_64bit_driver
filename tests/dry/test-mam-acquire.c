/*
 * Host test for the two MAM acquisition requests. It runs the real handlers,
 * extracted from driver/Ioctl.c, against a recorded register log.
 */
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
typedef char KPROCESSOR_MODE;
typedef void* PFILE_OBJECT;
#define KernelMode 0
#define UserMode 1
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define LECS65_BAR_COUNT 2

typedef struct _LECS65_TRANSFER {
    ULONG Token, DataBytes, TotalDwords, DescriptorTablePhysical;
    UCHAR* UserBuffer;
    int CompletionEvent;
} LECS65_TRANSFER, *PLECS65_TRANSFER;

typedef struct _LECS65_DEVICE_EXTENSION {
    UCHAR* Bar[LECS65_BAR_COUNT];
    ULONG BarLength[LECS65_BAR_COUNT];
    BOOLEAN Started, DmaHardwareUnavailable;
    BOOLEAN LegacyMamShadowInitialized, LegacyMamSeqShadowInitialized;
    USHORT LegacyMamShadow[8], LegacyMamSeqShadow[8];
    ULONG InterruptEnableShadow, InterruptPendingShadow;
    PLECS65_TRANSFER CurrentTransfer;
    int TransferMutex;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static UCHAR Bar0[0x1000], Bar1[0x1000];
static LECS65_DEVICE_EXTENSION Dev;
static LECS65_TRANSFER Fake;
static char Log[2048];
static int Registered, MutexDepth, Checks, Failures;
static int StealToken, ProtectOutput, Pinned, PinDepth, PinErrors;
static NTSTATUS WaitResult, PrepareResult, StaleResult, PinResult;

static void Note(const char* format, ...)
{
    size_t n = strlen(Log); va_list a;
    va_start(a, format); vsnprintf(Log + n, sizeof(Log) - n, format, a); va_end(a);
}
static ULONG Where(const volatile void* p)
{
    const UCHAR* b = (const UCHAR*)p;
    return b >= Bar1 && b < Bar1 + sizeof(Bar1) ? 0x1000UL + (ULONG)(b - Bar1) : (ULONG)(b - Bar0);
}
static ULONG HostRead(volatile ULONG* p) { Note("r%04lX ", Where(p)); return *p; }
static void HostWrite(volatile ULONG* p, ULONG v) { Note("w%04lX=%lX ", Where(p), v); *p = v; }

static NTSTATUS LecRegisterTransfer(PLECS65_DEVICE_EXTENSION d, void* file, PVOID user, ULONG total, KPROCESSOR_MODE mode, PULONG token)
{
    (void)d; (void)mode; (void)file;
    if (((total - 4) & 3) != 0) return STATUS_DATATYPE_MISALIGNMENT;
    memset(&Fake, 0, sizeof(Fake));
    Fake.Token = *token = 7; Fake.DataBytes = total - 4;
    Fake.TotalDwords = Fake.DataBytes / 4; Fake.UserBuffer = user;
    Registered++;
    return STATUS_SUCCESS;
}
static PLECS65_TRANSFER LecFindTransferOwned(PLECS65_DEVICE_EXTENSION d, ULONG token, HANDLE pid)
{
    (void)d; (void)pid;
    return MutexDepth == 1 && !StealToken && token == Fake.Token ? &Fake : NULL;
}
static NTSTATUS LecUnregisterTransfer(PLECS65_DEVICE_EXTENSION d, ULONG token, HANDLE pid)
{
    (void)pid;
    if (MutexDepth != 0 || d->CurrentTransfer == &Fake || token != Fake.Token) return STATUS_DEVICE_BUSY;
    Registered--;
    return STATUS_SUCCESS;
}
/* The pages must be pinned under the mutex and for the whole run only. */
static NTSTATUS LecPinTransfer(PLECS65_TRANSFER t)
{
    if (t != &Fake || MutexDepth != 1 || PinDepth != 0) PinErrors++;
    if (!NT_SUCCESS(PinResult)) return PinResult;
    PinDepth++; Pinned++; return STATUS_SUCCESS;
}
static void LecUnpinTransfer(PLECS65_TRANSFER t)
{
    if (t != &Fake || MutexDepth != 1 || PinDepth != 1 || Dev.CurrentTransfer != NULL) PinErrors++;
    PinDepth--;
}
static NTSTATUS LecDmaPrepareTransfer(PLECS65_DEVICE_EXTENSION d, PLECS65_TRANSFER t)
{
    (void)d; Note("prepare ");
    if (NT_SUCCESS(PrepareResult)) t->DescriptorTablePhysical = 0x11110000UL;
    return PrepareResult;
}
static NTSTATUS LecDmaClearStaleCompletion(PLECS65_DEVICE_EXTENSION d, volatile ULONG* s, volatile ULONG* control)
{
    Note("stale%04lX,%04lX ", Where(s), Where(control));
    return d->CurrentTransfer != NULL ? STATUS_DEVICE_NOT_READY : StaleResult;
}
static NTSTATUS LecDmaSelectTransfer(PLECS65_DEVICE_EXTENSION d, PLECS65_TRANSFER t)
{
    Note("select "); d->CurrentTransfer = t; return STATUS_SUCCESS;
}
static void LecDmaDeselectTransfer(PLECS65_DEVICE_EXTENSION d, PLECS65_TRANSFER t)
{
    (void)t; Note("deselect "); d->CurrentTransfer = NULL;
}
static NTSTATUS LecCommitLegacyInterruptMask(PLECS65_DEVICE_EXTENSION d, ULONG mask)
{
    Note("inten=%lX ", mask); d->InterruptEnableShadow = mask; return STATUS_SUCCESS;
}
static NTSTATUS LecDmaLaunchTransfer(PLECS65_DEVICE_EXTENSION d, volatile ULONG* control, volatile ULONG* go, ULONG value)
{
    (void)d; Note("go%04lX,%04lX=%lX ", Where(control), Where(go), value); return STATUS_SUCCESS;
}
static NTSTATUS LecDmaFinishTransfer(PLECS65_DEVICE_EXTENSION d, PLECS65_TRANSFER t, NTSTATUS s)
{
    DWORD old;
    (void)d; Note("finish");
    if (s == STATUS_SUCCESS && t->UserBuffer != NULL) memset(t->UserBuffer, 0x5A, t->DataBytes);
    if (ProtectOutput) VirtualProtect(t->UserBuffer, 1, PAGE_NOACCESS, &old);
    return s;
}
static NTSTATUS HostWait(void* object)
{
    if (object == (void*)&Dev.TransferMutex) { MutexDepth++; return STATUS_SUCCESS; }
    Note("wait "); return WaitResult;
}
static void HostTouch(const volatile UCHAR* p, SIZE_T n) { (void)p[0]; (void)p[n - 1]; }

#define READ_REGISTER_ULONG(r) HostRead(r)
#define WRITE_REGISTER_ULONG(r, v) HostWrite((r), (v))
#define KeWaitForSingleObject(o, a, b, c, d) HostWait((void*)(o))
#define KeReleaseMutex(o, w) (MutexDepth--)
#define KeResetEvent(e) ((void)(e))
#define PsGetCurrentProcessId() ((HANDLE)1)
#define ProbeForRead(p, n, a) HostTouch((const volatile UCHAR*)(p), (n))
#define ProbeForWrite(p, n, a) HostTouch((const volatile UCHAR*)(p), (n))
#define LecTrace(...) ((void)0)

#pragma warning(disable: 4127 4245)
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++; if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) printf("      log: %s\n", Log);
}
static void Reset(void)
{
    memset(&Dev, 0, sizeof(Dev)); memset(Bar0, 0, sizeof(Bar0)); memset(Bar1, 0, sizeof(Bar1));
    Dev.Bar[0] = Bar0; Dev.Bar[1] = Bar1; Dev.BarLength[0] = Dev.BarLength[1] = 0x1000;
    Dev.Started = TRUE; Dev.InterruptEnableShadow = 0x1A; *(ULONG*)(Bar1 + 0xC4) = 0x10001UL;
    memset(&Fake, 0, sizeof(Fake));
    Registered = MutexDepth = StealToken = ProtectOutput = Pinned = PinDepth = 0; Log[0] = 0;
    WaitResult = PrepareResult = StaleResult = PinResult = STATUS_SUCCESS;
}

/* Exact requests of XStream 8.5.1.1 in roll mode. */
static const UCHAR OneUnit[11] = { 1, 1, 2, 0xC0,0,0,0, 1,0,0,0 };
static const UCHAR TwoUnits[11] = { 1, 1, 2, 0xC0,0,0,0, 2,0,0,0 };
static UCHAR Out[0x2000];
static ULONG_PTR Info;

static NTSTATUS Neither(const void* in, ULONG inLen, void* out, ULONG outLen)
{
    Info = 0xDEAD; memset(Out, 0xCC, sizeof(Out));
    return LecIoctlAcquireNeitherOneChannel(&Dev, NULL, (PVOID)in, inLen, out, outLen, UserMode, &Info);
}
static int Filled(ULONG bytes)
{
    ULONG i; for (i = 0; i < bytes; i++) if (Out[i] != 0x5A) return 0;
    return *(ULONG*)(Out + bytes) == bytes && Out[bytes + 4] == 0xCC;
}
static int Balanced(void) { return PinDepth == 0 && PinErrors == 0 && Registered == 0 && MutexDepth == 0 && Dev.CurrentTransfer == NULL; }

static void Rejects(UCHAR count, UCHAR marker, UCHAR channel, ULONG unit, ULONG launches, ULONG outLen, NTSTATUS want, const char* name)
{
    UCHAR in[11]; NTSTATUS s;
    in[0] = count; in[1] = marker; in[2] = channel; memcpy(in + 3, &unit, 4); memcpy(in + 7, &launches, 4);
    Reset(); s = Neither(in, 11, Out, outLen);
    Check(s == want && Info == 0 && Log[0] == 0 && Balanced(), name);
}

int main(void)
{
    static const char roll1[] = "prepare r10C4 w10C4=1 w1060=42 w0040=11110000 w0044=30 stale0080,0048 select inten=1B go0048,1064=1 wait inten=1A deselect r004C r0004 finish";
    static const char roll2[] = "prepare r10C4 w10C4=1 w0040=11110000 w0044=60 stale0080,0048 select inten=1B go0048,1064=2 wait inten=1A deselect r004C r0004 finish";
    static const char full[] = "prepare r10C4 w10C4=1 w1040=E01 w1040=10003 w1040=20000 w1040=30400 w1040=40000 w1044=105 w1060=41 "
        "w0040=11110000 w0044=200 stale0080,0048 select inten=1B go0048,1064=2 wait inten=1A deselect r004C r0004 finish";
    UCHAR buffered[15] = { 7,0,0,0, 1,1,1, 3,0,0,0, 0,8,0,0 }, sys[15];
    UCHAR in[11]; UCHAR* page; DWORD old; ULONG token = 0, unit = 4, launches = 0x500; NTSTATUS s;

    Reset(); s = Neither(OneUnit, 11, Out, 196);
    Check(s == 0 && Info == 196 && Filled(192) && Balanced() && strcmp(Log, roll1) == 0, "one unit: samples, size word and MAMSEQ-only register sequence");
    Log[0] = 0; s = Neither(TwoUnits, 11, Out, 388);
    Check(s == 0 && Info == 388 && Filled(384) && Balanced() && strcmp(Log, roll2) == 0, "two units: MAMRGO 2, unchanged MAMSEQ is not rewritten");

    Reset(); LecRegisterTransfer(&Dev, NULL, NULL, 0x804, UserMode, &token); memcpy(sys, buffered, 15); Info = 0;
    s = LecIoctlAcquireBufferedOneChannel(&Dev, sys, 15, 4, &Info);
    Check(s == 0 && Info == 4 && *(ULONG*)sys == 0x800 && MutexDepth == 0 && strcmp(Log, full) == 0, "CFDC2138 keeps its complete setup sequence");
    Reset(); LecRegisterTransfer(&Dev, NULL, NULL, 0x804, UserMode, &token); memcpy(sys, buffered, 15); Info = 0; PrepareResult = STATUS_INSUFFICIENT_RESOURCES;
    s = LecIoctlAcquireBufferedOneChannel(&Dev, sys, 15, 4, &Info);
    Check(s == STATUS_INSUFFICIENT_RESOURCES && Info == 0 && MutexDepth == 0 && strcmp(Log, "prepare ") == 0, "CFDC2138 prepare failure leaves the hardware untouched");
    Reset(); LecRegisterTransfer(&Dev, NULL, NULL, 0x804, UserMode, &token); memcpy(sys, buffered, 15); Info = 0; WaitResult = STATUS_TIMEOUT;
    s = LecIoctlAcquireBufferedOneChannel(&Dev, sys, 15, 4, &Info);
    Check(s == STATUS_IO_TIMEOUT && Info == 4 && *(ULONG*)sys == 0x800 && MutexDepth == 0, "CFDC2138 timeout keeps its legacy size report");

    Check(PinDepth == 0 && Pinned == 1 && PinErrors == 0, "CFDC2138 unpins the pages after a timeout");
    Reset(); LecRegisterTransfer(&Dev, NULL, NULL, 0x804, UserMode, &token); memcpy(sys, buffered, 15); Info = 0; PinResult = STATUS_ACCESS_VIOLATION;
    s = LecIoctlAcquireBufferedOneChannel(&Dev, sys, 15, 4, &Info);
    Check(s == STATUS_ACCESS_VIOLATION && Info == 0 && MutexDepth == 0 && PinDepth == 0 && Log[0] == 0, "CFDC2138 with a buffer that is gone leaves the hardware untouched");
    Reset(); PinResult = STATUS_ACCESS_VIOLATION;
    Check(Neither(OneUnit, 11, Out, 196) == STATUS_ACCESS_VIOLATION && Info == 0 && Log[0] == 0 && Balanced(), "CFDD219F with a buffer that is gone leaves the hardware untouched");

    /* MTT shares the launch rules. Its register sequence is only checked here, not on the scope. */
    Reset(); LecRegisterTransfer(&Dev, NULL, NULL, 0x804, UserMode, &token);
    Check(LecExecuteLegacyMttTransferLocked(&Dev, &Fake, 3) == 0 && Dev.CurrentTransfer == NULL &&
        strcmp(Log, "prepare w0040=11110000 w0044=200 stale0080,0048 select inten=1B go0048,1084=3 wait inten=1A deselect finish") == 0, "MTT launch sequence");
    Reset(); LecRegisterTransfer(&Dev, NULL, NULL, 0x804, UserMode, &token); StaleResult = STATUS_DEVICE_BUSY;
    Check(LecExecuteLegacyMttTransferLocked(&Dev, &Fake, 3) == STATUS_DEVICE_BUSY && Dev.CurrentTransfer == NULL &&
        strcmp(Log, "prepare w0040=11110000 w0044=200 stale0080,0048 finish") == 0, "MTT: latched completion bit stops the request before INTEN and GO");

    Rejects(0, 1, 2, 192, 1, 196, STATUS_INVALID_PARAMETER, "zero channels");
    Rejects(2, 1, 2, 192, 1, 388, STATUS_INVALID_PARAMETER, "two channels in an 11-byte request");
    Rejects(1, 0, 2, 192, 1, 196, STATUS_INVALID_PARAMETER, "unknown pair marker");
    Rejects(1, 1, 0x40, 192, 1, 196, STATUS_INVALID_PARAMETER, "channel above six bits");
    Rejects(1, 1, 2, 0, 1, 196, STATUS_INVALID_PARAMETER, "zero unit size");
    Rejects(1, 1, 2, 192, 0, 196, STATUS_INVALID_PARAMETER, "zero launch units");
    Rejects(1, 1, 2, 0x10000, 0x10000, 196, STATUS_INVALID_PARAMETER, "product that wraps to zero in 32 bits");
    Rejects(1, 1, 2, 0x40000030, 4, 196, STATUS_INVALID_PARAMETER, "product that wraps to the expected size in 32 bits");
    Rejects(1, 1, 2, 4, 0x401, 0x1008, STATUS_INVALID_PARAMETER, "more than 0x400 units need a 0x400 multiple");
    Rejects(1, 1, 2, 192, 1, 200, STATUS_INVALID_BUFFER_SIZE, "output larger than the samples plus size word");
    Rejects(1, 1, 2, 192, 1, 192, STATUS_INVALID_BUFFER_SIZE, "output without room for the size word");
    Rejects(1, 1, 2, 191, 1, 195, STATUS_DATATYPE_MISALIGNMENT, "sample size that is not a DWORD multiple");

    in[0] = 1; in[1] = 1; in[2] = 2; memcpy(in + 3, &unit, 4); memcpy(in + 7, &launches, 4);
    Reset(); s = Neither(in, 11, Out, 0x1404);
    Check(s == 0 && Info == 0x1404 && strstr(Log, "go0048,1064=500 ") != NULL && Balanced(), "more than 0x400 units with a 0x400 multiple");
    Reset(); Check(Neither(OneUnit, 10, Out, 196) == STATUS_INVALID_BUFFER_SIZE && Log[0] == 0 && Balanced(), "short input");
    Reset(); Check(Neither(OneUnit, 12, Out, 196) == STATUS_INVALID_BUFFER_SIZE && Log[0] == 0 && Balanced(), "long input");
    Reset(); Check(Neither(NULL, 11, Out, 196) == STATUS_INVALID_BUFFER_SIZE && Log[0] == 0, "missing input pointer");
    Reset(); Check(Neither(OneUnit, 11, NULL, 196) == STATUS_INVALID_BUFFER_SIZE && Log[0] == 0, "missing output pointer");
    Reset(); Check(Neither(OneUnit, 11, Out, 4) == STATUS_INVALID_BUFFER_SIZE && Log[0] == 0, "output of only four bytes");

    unit = 0x01000000; launches = 1; memcpy(in + 3, &unit, 4); memcpy(in + 7, &launches, 4);
    page = VirtualAlloc(NULL, 0x01000004, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    Reset(); Check(Neither(in, 11, page, 0x01000004) == STATUS_INVALID_PARAMETER && Info == 0 && Log[0] == 0 && Balanced(), "16 MiB is above the original limit");
    page = VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_NOACCESS);
    Reset(); Check(Neither(page, 11, Out, 196) == STATUS_ACCESS_VIOLATION && Info == 0 && Log[0] == 0 && Balanced(), "unreadable input is reported, not fatal");
    Reset(); Check(Neither(OneUnit, 11, page, 196) == STATUS_ACCESS_VIOLATION && Info == 0 && Log[0] == 0 && Balanced(), "unwritable output is reported before any register access");
    VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
    Reset(); ProtectOutput = 1;
    Check(Neither(OneUnit, 11, page, 196) == STATUS_ACCESS_VIOLATION && Info == 0 && Balanced(), "output that disappears during the transfer is reported");

    Reset(); StealToken = 1;
    Check(Neither(OneUnit, 11, Out, 196) == STATUS_INVALID_PARAMETER && Info == 0 && Log[0] == 0 && MutexDepth == 0, "token released by another thread");
    Reset(); Dev.CurrentTransfer = (PLECS65_TRANSFER)1; s = Neither(OneUnit, 11, Out, 196); Dev.CurrentTransfer = NULL;
    Check(s == STATUS_DEVICE_BUSY && Info == 0 && Log[0] == 0 && Balanced(), "another transfer is active");
    Reset(); PrepareResult = STATUS_DEVICE_NOT_READY;
    Check(Neither(OneUnit, 11, Out, 196) == STATUS_DEVICE_NOT_READY && Info == 0 && *(ULONG*)(Out + 192) == 0 && strcmp(Log, "prepare ") == 0 && Balanced(), "prepare failure leaves the hardware untouched");
    Reset(); StaleResult = STATUS_DEVICE_BUSY;
    Check(Neither(OneUnit, 11, Out, 196) == STATUS_DEVICE_BUSY && *(ULONG*)(Out + 192) == 0 && Balanced() &&
        strstr(Log, "select") == NULL && strstr(Log, "inten") == NULL && strstr(Log, "go0048") == NULL && strstr(Log, "finish") != NULL,
        "latched completion bit stops the request before INTEN and GO");
    Reset(); WaitResult = STATUS_TIMEOUT;
    Check(Neither(OneUnit, 11, Out, 196) == STATUS_IO_TIMEOUT && Info == 0 && *(ULONG*)(Out + 192) == 0 && Balanced(), "timeout reports no samples and releases everything");
    Reset(); Dev.Started = FALSE;
    Check(Neither(OneUnit, 11, Out, 196) == STATUS_DEVICE_NOT_READY && Info == 0 && Log[0] == 0 && Balanced(), "stopped device");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

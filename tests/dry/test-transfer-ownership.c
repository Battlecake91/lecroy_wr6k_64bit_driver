/*
 * Host test for transfer ownership and for the interrupt mask at disconnect.
 * It runs the real functions, extracted from driver/Acquisition.c.
 */
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef LONG NTSTATUS;
typedef char KPROCESSOR_MODE;
typedef struct _FILE_OBJECT { int Unused; } FILE_OBJECT, *PFILE_OBJECT;
#define KernelMode 0
#define UserMode 1
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define MDL_PAGES_LOCKED 2
#define LECS65_DMA_MAX_TRANSFER_BYTES 0x06000000
#define LECS65_DMA_MDL_CHUNK_BYTES 0x02000000
#define LECS65_BAR0_INTST 0x080
#define LECS65_BAR0_INTEN 0x084

typedef struct _MDL { struct _MDL* Next; int MdlFlags; UCHAR* Address; ULONG Bytes; } MDL, *PMDL;
typedef struct _LECS65_TRANSFER {
    LIST_ENTRY Link; ULONG Token; HANDLE OwnerProcessId; PFILE_OBJECT OwnerFile;
    PVOID UserBuffer; KPROCESSOR_MODE AccessMode; ULONG TotalBytes, DataBytes, TotalDwords;
    PMDL SourceMdlChain; int CompletionEvent;
} LECS65_TRANSFER, *PLECS65_TRANSFER;
typedef struct _LECS65_DEVICE_EXTENSION {
    UCHAR* Bar[2]; ULONG BarLength[2];
    int TransferMutex; LIST_ENTRY TransferList; ULONG NextTransferToken; PLECS65_TRANSFER CurrentTransfer;
    volatile LONG DmaHardwareUnavailable, LegacyErrorStatusLatch, LegacyErrmShadow;
    void* InterruptObject; BOOLEAN InterruptConnected;
    volatile ULONG InterruptEnableShadow, InterruptPendingShadow;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static LECS65_DEVICE_EXTENSION Dev;
static UCHAR Bar0[0x1000];
static char Log[512];
static HANDLE Pid;
static int MutexDepth, Checks, Failures, Pools, Mdls, Locked, Errors, PoolFails, InSync;
/* Runs once when the mutex is released: another thread that wins the race. */
static void (*Race)(void);

static void Note(const char* format, ...)
{
    size_t n = strlen(Log); va_list a;
    va_start(a, format); vsnprintf(Log + n, sizeof(Log) - n, format, a); va_end(a);
}
static void HostTrace(const char* format, ...) { (void)format; }
static void* HostAlloc(size_t n) { if (PoolFails) return NULL; Pools++; return malloc(n); }
static void HostFree(void* p) { memset(p, 0xDD, sizeof(LECS65_TRANSFER)); Pools--; free(p); }
static PMDL HostMdl(PVOID address, ULONG bytes)
{
    PMDL m = calloc(1, sizeof(*m)); m->Address = address; m->Bytes = bytes; Mdls++; return m;
}
static void HostFreeMdl(PMDL m) { if (m->MdlFlags & MDL_PAGES_LOCKED) Errors++; Mdls--; free(m); }
static void HostLock(PMDL m, KPROCESSOR_MODE mode)
{
    volatile UCHAR* p = m->Address;
    if (mode != UserMode) Errors++;
    p[0] = p[0]; p[m->Bytes - 1] = p[m->Bytes - 1];
    m->MdlFlags |= MDL_PAGES_LOCKED; Locked++;
}
static void HostUnlock(PMDL m) { m->MdlFlags &= ~MDL_PAGES_LOCKED; Locked--; }
static void HostWait(void) { if (MutexDepth++ != 0) Errors++; }
static void HostRelease(void)
{
    void (*race)(void) = Race;
    if (--MutexDepth != 0) Errors++;
    Race = NULL; if (race != NULL) race();
}
static ULONG HostRead(volatile ULONG* p) { Note("r%03lX%s ", (ULONG)((UCHAR*)p - Bar0), InSync ? "s" : ""); return *p; }
static void HostWrite(volatile ULONG* p, ULONG v) { Note("w%03lX=%lX%s ", (ULONG)((UCHAR*)p - Bar0), v, InSync ? "s" : ""); *p = v; }
static BOOLEAN HostSync(BOOLEAN (*routine)(PVOID), PVOID context)
{
    BOOLEAN r; InSync = 1; r = routine(context); InSync = 0; return r;
}
static void HostInsertTail(PLIST_ENTRY head, PLIST_ENTRY e)
{
    if (MutexDepth != 1) Errors++;
    e->Flink = head; e->Blink = head->Blink; head->Blink->Flink = e; head->Blink = e;
}
static void HostRemove(PLIST_ENTRY e)
{
    if (MutexDepth != 1) Errors++;
    e->Blink->Flink = e->Flink; e->Flink->Blink = e->Blink;
}
static PLIST_ENTRY HostRemoveHead(PLIST_ENTRY head) { PLIST_ENTRY e = head->Flink; HostRemove(e); return e; }

#define ExAllocatePool2(f, n, t) HostAlloc(n)
#define ExFreePoolWithTag(p, t) HostFree(p)
#define IoAllocateMdl(a, n, s, c, i) HostMdl((a), (n))
#define IoFreeMdl(m) HostFreeMdl(m)
#define MmProbeAndLockPages(m, mode, op) HostLock((m), (mode))
#define MmUnlockPages(m) HostUnlock(m)
#define KeInitializeEvent(e, t, s) (*(e) = 0)
#define KeWaitForSingleObject(o, a, b, c, d) HostWait()
#define KeReleaseMutex(o, w) HostRelease()
#define PsGetCurrentProcessId() (Pid)
#define InsertTailList(h, e) HostInsertTail((h), (e))
#define RemoveEntryList(e) HostRemove(e)
#define RemoveHeadList(h) HostRemoveHead(h)
#define IsListEmpty(h) ((h)->Flink == (h))
#define READ_REGISTER_ULONG(r) HostRead(r)
#define WRITE_REGISTER_ULONG(r, v) HostWrite((r), (v))
#define KeSynchronizeExecution(o, r, c) HostSync((r), (c))
#define IoDisconnectInterrupt(o) ((void)(o), Note("disconnect "))
#define LecTrace HostTrace

static PLECS65_TRANSFER LecFindTransferOwned(PLECS65_DEVICE_EXTENSION, ULONG, HANDLE);
#pragma warning(disable: 4127 4505)
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++; if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) printf("      pools %d mdls %d locked %d errors %d log %s\n", Pools, Mdls, Locked, Errors, Log);
}
static int Clean(int transfers) { return Pools == transfers && Mdls == 0 && Locked == 0 && Errors == 0 && MutexDepth == 0; }
static void Reset(void)
{
    memset(&Dev, 0, sizeof(Dev)); memset(Bar0, 0, sizeof(Bar0));
    Dev.TransferList.Flink = Dev.TransferList.Blink = &Dev.TransferList;
    Dev.Bar[0] = Bar0; Dev.BarLength[0] = sizeof(Bar0);
    Dev.InterruptObject = &Dev; Dev.InterruptConnected = TRUE;
    Dev.InterruptEnableShadow = 0x20; *(ULONG*)(Bar0 + 0x84) = 0x20;
    Pid = (HANDLE)8; Log[0] = 0; Errors = PoolFails = 0;
}
static void OtherThreadUnregisters(void) { (void)LecUnregisterTransfer(&Dev, Dev.NextTransferToken, Pid); }

int main(void)
{
    FILE_OBJECT f1, f2; UCHAR* buffer = malloc(0x2001004); UCHAR* page;
    ULONG a = 0, b = 0, c = 0; PLECS65_TRANSFER t; NTSTATUS s;

    Reset();
    s = LecRegisterTransfer(&Dev, &f1, buffer, 0x2001004, UserMode, &a);
    Check(s == 0 && a == 1 && Clean(1), "registration leaves no page locked");
    t = LecFindTransferOwned(&Dev, a, Pid);
    Check(t != NULL && t->DataBytes == 0x2001000 && t->TotalDwords == 0x800400 && t->OwnerFile == &f1 && t->AccessMode == UserMode, "registration records extent, handle and mode");
    s = LecPinTransfer(t);
    Check(s == 0 && Locked == 2 && Mdls == 2 && t->SourceMdlChain->Bytes == 0x2000000 && t->SourceMdlChain->Next->Bytes == 0x1000, "a request pins the complete extent");
    Check(LecPinTransfer(t) == STATUS_INVALID_DEVICE_STATE && Locked == 2, "pages are not pinned twice");
    LecUnpinTransfer(t); Check(t->SourceMdlChain == NULL && Clean(1), "the request releases every page");
    LecUnpinTransfer(t); Check(Clean(1), "releasing again does nothing");

    LecRegisterTransfer(&Dev, &f2, buffer, 0x1004, UserMode, &b);
    LecRegisterTransfer(&Dev, &f1, buffer, 0x1004, UserMode, &c);
    Check(a != b && b != c && Clean(3), "three transfers on two handles");
    LecReleaseTransfersForFile(&Dev, &f1);
    Check(LecFindTransferOwned(&Dev, a, Pid) == NULL && LecFindTransferOwned(&Dev, c, Pid) == NULL && LecFindTransferOwned(&Dev, b, Pid) != NULL && Clean(1), "closing one handle keeps the other handle's transfer");
    LecReleaseTransfersForFile(&Dev, NULL); Check(Clean(1), "a close without file object releases nothing");
    Pid = (HANDLE)12;
    Check(LecUnregisterTransfer(&Dev, b, Pid) == STATUS_NOT_FOUND && Clean(1), "another process cannot release the transfer");
    LecReleaseTransfersForFile(&Dev, &f2);
    Check(IsListEmpty(&Dev.TransferList) && Clean(0), "the last close releases it from any process");

    Pid = (HANDLE)8; Race = OtherThreadUnregisters;
    s = LecRegisterTransfer(&Dev, &f1, buffer, 0x1004, UserMode, &a);
    Check(s == 0 && a == Dev.NextTransferToken && LecUnregisterTransfer(&Dev, a, Pid) == STATUS_NOT_FOUND && Clean(0), "token released by another thread during registration");

    LecRegisterTransfer(&Dev, &f1, buffer, 0x1004, UserMode, &a); Dev.CurrentTransfer = LecFindTransferOwned(&Dev, a, Pid);
    Check(LecUnregisterTransfer(&Dev, a, Pid) == STATUS_DEVICE_BUSY && Clean(1), "a running transfer cannot be unregistered");
    LecReleaseTransfersForFile(&Dev, &f1); Check(Clean(1) && LecFindTransferOwned(&Dev, a, Pid) != NULL, "a running transfer survives the close");
    LecReleaseAllTransfers(&Dev); Check(Clean(0) && Dev.CurrentTransfer == NULL, "removal releases everything");

    page = VirtualAlloc(NULL, 0x2000, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(page, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    Check(LecRegisterTransfer(&Dev, &f1, page + 0x1000, 0x804, UserMode, &a) == STATUS_ACCESS_VIOLATION && Clean(0), "an unusable buffer is refused at registration");
    Check(LecRegisterTransfer(&Dev, &f1, page, 0x804, UserMode, &a) == 0 && Clean(1), "a usable buffer is accepted");
    VirtualFree(page, 0x1000, MEM_DECOMMIT);
    Check(LecPinTransfer(LecFindTransferOwned(&Dev, a, Pid)) == STATUS_ACCESS_VIOLATION && Clean(1), "a buffer freed later fails the request, nothing stays locked");
    LecReleaseAllTransfers(&Dev);
    PoolFails = 1; Check(LecRegisterTransfer(&Dev, &f1, buffer, 0x1004, UserMode, &a) == STATUS_INSUFFICIENT_RESOURCES && Clean(0), "no memory for the record");
    PoolFails = 0;
    Check(LecRegisterTransfer(&Dev, &f1, buffer, 0x1005, UserMode, &a) == STATUS_DATATYPE_MISALIGNMENT && LecRegisterTransfer(&Dev, &f1, buffer, 4, UserMode, &a) == STATUS_DATATYPE_MISALIGNMENT &&
        LecRegisterTransfer(&Dev, &f1, buffer, 0x06000008, UserMode, &a) == STATUS_INVALID_PARAMETER && Clean(0), "invalid sizes keep their errors");

    Reset(); LecDisconnectInterrupt(&Dev);
    Check(strcmp(Log, "w084=0s r080s disconnect ") == 0 && !Dev.InterruptConnected && Dev.InterruptEnableShadow == 0, "stop masks the board under the interrupt lock, then disconnects");
    Log[0] = 0; Dev.Bar[0] = NULL; LecDisconnectInterrupt(&Dev); Check(Log[0] == 0, "a second stop without registers does nothing");
    Reset(); Dev.InterruptConnected = FALSE; Dev.InterruptObject = NULL; LecDisconnectInterrupt(&Dev);
    Check(strcmp(Log, "w084=0 r080 ") == 0, "stop masks the board without a connected handler");
    Reset(); Dev.DmaHardwareUnavailable = 1; LecDisconnectInterrupt(&Dev);
    Check(strcmp(Log, "disconnect ") == 0 && Dev.InterruptEnableShadow == 0, "a removed or powered-down board is not touched");
    Reset(); Dev.BarLength[0] = 0x84; LecDisconnectInterrupt(&Dev); Check(strcmp(Log, "disconnect ") == 0, "a short register window is not touched");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

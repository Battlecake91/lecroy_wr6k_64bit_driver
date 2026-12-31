/*
 * Host test for the CFDC2110 roll-mode commands. It runs the real gate and the
 * real packet handler, extracted from driver/Ioctl.c by the .ps1 file.
 */
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma warning(disable: 4100 4127 4189 4505 4702)

typedef LONG NTSTATUS;
typedef UCHAR HOST_IRQL;
#define KIRQL HOST_IRQL
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define LECS65_BAR_COUNT 2
#define LECS65_TAG 'TseT'
#define POOL_FLAG_NON_PAGED 0

typedef struct _LECS65_TRANSFER { ULONG DataBytes; } *PLECS65_TRANSFER;
typedef struct _LECS65_DEVICE_EXTENSION {
    UCHAR* Bar[LECS65_BAR_COUNT];
    ULONG BarLength[LECS65_BAR_COUNT];
    BOOLEAN Started;
    BOOLEAN DmaUnknownActive;
    BOOLEAN DmaHardwareUnavailable;
    BOOLEAN LegacyTimerInitialized;
    BOOLEAN IoAdmissionOpen;
    ULONG InterruptEnableShadow;
    USHORT LegacyCommandEnableMask;
    USHORT LegacyCommandPendingMask;
    int LegacyEventLock;
    int LegacyTimer;
    int TransferMutex;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static UCHAR Bar0[0x1000], Bar1[0x1000];
static int Reads, Writes, Unexpected, Overruns, Failures, Checks, MutexDepth;
static ULONG LastReadOffset, LastWriteOffset, LastWriteValue;

static ULONG BarOffset(const volatile void* p)
{
    const UCHAR* b = (const UCHAR*)p;
    if (b >= Bar1 && b < Bar1 + sizeof(Bar1)) return 0x10000UL + (ULONG)(b - Bar1);
    return (ULONG)(b - Bar0);
}
static ULONG HostRead(volatile ULONG* p)
{
    Reads++; LastReadOffset = BarOffset(p); return *p;
}
static void HostWrite(volatile ULONG* p, ULONG v)
{
    Writes++; LastWriteOffset = BarOffset(p); LastWriteValue = v; *p = v;
}
static LONG Surprise(void) { Unexpected++; return STATUS_UNSUCCESSFUL; }

/* Every allocation carries a trailing canary that is checked on free. */
static void* HostAlloc(size_t n)
{
    UCHAR* p = (UCHAR*)malloc(n + 32);
    if (p == NULL) exit(3);
    *(size_t*)p = n;
    memset(p + 16, 0, n);
    memset(p + 16 + n, 0xA5, 16);
    return p + 16;
}
static void HostFree(void* q)
{
    UCHAR* p = (UCHAR*)q - 16;
    size_t n = *(size_t*)p, i;
    for (i = 0; i < 16; i++) if (p[16 + n + i] != 0xA5) { Overruns++; break; }
    free(p);
}

#define READ_REGISTER_ULONG(r) HostRead(r)
#define WRITE_REGISTER_ULONG(r, v) HostWrite((r), (v))
#define ExAllocatePool2(f, n, t) HostAlloc(n)
#define ExFreePool(p) HostFree(p)
#define KeWaitForSingleObject(o, a, b, c, d) (MutexDepth++)
#define KeReleaseMutex(o, w) (MutexDepth--)
#define KeAcquireSpinLock(l, i) (*(i) = 0)
#define KeReleaseSpinLock(l, i) ((void)(i))
#define PsGetCurrentProcessId() ((HANDLE)1)
#define LecTrace(...) ((void)0)
#define LecTransportSend(...) Surprise()
#define LecTransportReceive(...) Surprise()
#define LecCommitLegacyInterruptMask(...) Surprise()
#define LecResetLegacyInterruptState(...) Surprise()
#define LecLegacyTimerArmOrExtend(...) Surprise()
#define LecLegacyTimerWait(...) Surprise()
#define LecLegacySpiWrite(...) Surprise()
#define LecJtagWriteOnly(...) Surprise()
#define LecJtagExecute(...) Surprise()
#define LecPinTransfer(...) Surprise()
#define LecUnpinTransfer(...) ((void)0)
#define LecExecuteLegacyMttTransferLocked(...) Surprise()
#define LecApplyMamConfigRecord(...) Surprise()
#define LecFindTransferOwned(...) ((PLECS65_TRANSFER)(ULONG_PTR)(Surprise() == 0))

#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++;
    if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
}

static LECS65_DEVICE_EXTENSION Dev;
static void Reset(void)
{
    memset(&Dev, 0, sizeof(Dev)); memset(Bar0, 0, sizeof(Bar0)); memset(Bar1, 0, sizeof(Bar1));
    Dev.Bar[0] = Bar0; Dev.Bar[1] = Bar1;
    Dev.BarLength[0] = sizeof(Bar0); Dev.BarLength[1] = sizeof(Bar1);
    Dev.Started = TRUE; Dev.IoAdmissionOpen = TRUE;
    Reads = Writes = Unexpected = Overruns = MutexDepth = 0;
    LastReadOffset = LastWriteOffset = LastWriteValue = 0xFFFFFFFFUL;
}

/* Gate and handler as in the device-control dispatch. */
static NTSTATUS Send(const UCHAR* in, ULONG inLen, UCHAR* out, ULONG outLen, ULONG_PTR* info)
{
    UCHAR buffer[256];
    NTSTATUS s;
    *info = 0;
    memset(buffer, 0xCC, sizeof(buffer));
    memcpy(buffer, in, inLen);
    if (!LecIsStructurallySupportedCfDc2110(buffer, inLen)) return STATUS_INVALID_DEVICE_REQUEST;
    s = LecIoctlCfDc2110(&Dev, buffer, inLen, outLen, info);
    if (NT_SUCCESS(s)) memcpy(out, buffer, outLen);
    return s;
}

static int Quiet(void) { return Unexpected == 0 && Overruns == 0 && MutexDepth == 0; }

/* Packets as sent by XStream 8.5.1.1 at a roll timebase. */
static const UCHAR Divider[24] = {
    0x06,0x00,0x06,0x00,0x03,0x00,0xFB,0xA5,0x40,0x00,0x91,0x00,0x03,0x00,
    0x08,0x00,0x02,0x00,0x03,0x00,0xFB,0x85,0x40,0x00 };
static const UCHAR Counter[22] = {
    0x06,0x00,0x04,0x00,0x03,0x00,0xFB,0xA5,0x40,0x01,0xA0,0x00,
    0x0C,0x00,0x02,0x00,0x03,0x00,0xFB,0x85,0x40,0x00 };

static void TestDivider(UCHAR selector, USHORT value, ULONG expected, const char* name)
{
    static const UCHAR reply[14] = { 0,0,0,0,0,0, 0,0,0,0,2,0,0,0 };
    UCHAR in[24], out[14]; ULONG_PTR info;
    Reset(); memcpy(in, Divider, sizeof(in));
    in[11] = selector; memcpy(in + 12, &value, 2);
    Check(Send(in, 24, out, 14, &info) == STATUS_SUCCESS && info == 14 &&
          memcmp(out, reply, 14) == 0 && Writes == 1 && Reads == 0 &&
          LastWriteOffset == 0x10000UL + expected && LastWriteValue == value && Quiet(), name);
}

static void TestCounter(UCHAR selector, ULONG expected, const char* name)
{
    static const UCHAR reply[18] = { 0,0,0,0,0,0, 0,0,0,0,6,0,0,0, 0x78,0x56,0x34,0x12 };
    UCHAR in[22], out[18]; ULONG_PTR info;
    Reset(); memcpy(in, Counter, sizeof(in)); in[11] = selector;
    *(ULONG*)(Bar1 + expected) = 0x12345678UL;
    Check(Send(in, 22, out, 18, &info) == STATUS_SUCCESS && info == 18 &&
          memcmp(out, reply, 18) == 0 && Reads == 1 && Writes == 0 &&
          LastReadOffset == 0x10000UL + expected && Quiet(), name);
}

static void TestRejected(const UCHAR* base, ULONG baseLen, ULONG index, UCHAR value, ULONG len, const char* name)
{
    UCHAR in[32] = { 0 }, out[64]; ULONG_PTR info;
    Reset(); memcpy(in, base, baseLen); in[index] = value;
    Check(Send(in, len, out, 18, &info) == STATUS_INVALID_DEVICE_REQUEST &&
          Writes == 0 && Reads == 0 && Quiet(), name);
}

/* A single record that asks for only six output bytes. */
static void TestShortOutput(UCHAR opcode, const char* name)
{
    UCHAR in[12] = { 0x06,0x00,0x04,0x00,0x03,0x00,0xFB,0xA5,0x40,0x01,0x00,0x00 }, out[6];
    ULONG_PTR info;
    Reset(); in[10] = opcode;
    Check(Send(in, 12, out, 6, &info) == STATUS_SUCCESS && info == 6 && Reads == 1 && Quiet(), name);
}

/* gate <file>: one hex packet per line, prints 1 or 0. Used with private traces. */
static int GateFile(const char* path)
{
    static char line[8192]; static UCHAR bytes[4096]; FILE* f;
    if (fopen_s(&f, path, "r") != 0) return 2;
    while (fgets(line, sizeof(line), f)) {
        ULONG n = 0; unsigned v; const char* p = line;
        while (sscanf_s(p, "%2x", &v) == 1) { bytes[n++] = (UCHAR)v; p += 2; }
        printf("%d\n", LecIsStructurallySupportedCfDc2110(bytes, n) ? 1 : 0);
    }
    fclose(f);
    return 0;
}

int main(int argc, char** argv)
{
    static const UCHAR family2[] = {
        0x06,0x00,0x06,0x00,0x03,0x00,0xFB,0xA5,0x40,0x02,0x03,0x00,0x00,0x00,
        0x08,0x00,0x02,0x00,0x03,0x00,0xFB,0x85,0x40,0x00 };
    UCHAR request[3] = { 2, 1, 0 }, reply[16];

    if (argc == 3 && strcmp(argv[1], "gate") == 0) return GateFile(argv[2]);

    TestDivider(0, 3, 0x0E4, "0x91 selector 0 writes RMIDIV and answers status 0");
    TestDivider(1, 3, 0x0EC, "0x91 selector 1 writes ACQDIV");
    TestDivider(0, 0xFFFF, 0x0E4, "0x91 zero-extends the 16-bit value");
    TestCounter(0, 0x0E8, "0xA0 selector 0 returns RMICUM");
    TestCounter(1, 0x0F0, "0xA0 selector 1 returns ACQCUM");
    TestRejected(Divider, 24, 11, 2, 24, "0x91 selector 2 is rejected without register access");
    TestRejected(Counter, 22, 11, 2, 22, "0xA0 selector 2 is rejected without register access");
    TestRejected(Divider, 24, 2, 5, 24, "0x91 with a short payload is rejected");
    TestRejected(Divider, 24, 2, 0xFF, 24, "0x91 with an oversized payload length is rejected");
    TestRejected(Counter, 22, 2, 3, 22, "0xA0 without selector byte is rejected");
    TestRejected(Divider, 24, 0, 6, 13, "truncated 0x91 packet is rejected");
    TestRejected(family2, 24, 0, 6, 24, "family 2 opcode 0x03 is still rejected");

    Reset();
    Check(LecWriteRollDivider(&Dev, request, reply) == 0x10 && reply[6] == 0x10 && Writes == 0,
          "divider handler answers 0x10 for an unknown selector like the original");
    Reset();
    Check(LecReadRollCounter(&Dev, request, reply) == 4 && reply[6] == 4 && Reads == 0,
          "counter handler answers 4 for an unknown selector like the original");
    Reset(); Dev.Started = FALSE; request[0] = 0;
    Check(LecWriteRollDivider(&Dev, request, reply) == 8 && LecReadRollCounter(&Dev, request, reply) == 8 &&
          Writes == 0 && Reads == 0, "stopped device answers 8 without register access");

    {
        UCHAR out[18]; ULONG_PTR info;
        Reset(); Dev.IoAdmissionOpen = FALSE;
        Check(Send(Counter, 22, out, 18, &info) == STATUS_DEVICE_NOT_READY && info == 0 && Reads == 0 && Writes == 0 && Quiet(),
              "a closing device starts no further record");
    }

    TestShortOutput(0xA0, "0xA0 with a six-byte output does not overrun the response");
    TestShortOutput(0xA1, "0xA1 with a six-byte output does not overrun the response");
    TestShortOutput(0xA2, "0xA2 with a six-byte output does not overrun the response");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

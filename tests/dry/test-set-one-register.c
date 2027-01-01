/*
 * Host test for SetOneRegister. It runs the real functions and the real register
 * table, extracted from driver/Ioctl.c. Register writes are recorded, not made.
 */
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define LecTrace(...) ((void)0)

typedef struct _LECS65_DEVICE_EXTENSION {
    volatile LONG LegacyErrmShadow;
    ULONG LegacySpiControlShadow;
    BOOLEAN LegacySpiInitialized;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static ULONG Registers[3][0x500 / 4];
static int Writes, Checks, Failures;
static volatile ULONG* LastRegister;
static ULONG LastValue;
static NTSTATUS ResolveStatus;

static ULONG LecReadU32(const UCHAR* p)
{
    ULONG v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static NTSTATUS LecResolveRegister(
    PLECS65_DEVICE_EXTENSION DevExt, UCHAR Bar, ULONG Offset, volatile ULONG** Register)
{
    (void)DevExt;
    if (!NT_SUCCESS(ResolveStatus)) {
        return ResolveStatus;
    }
    *Register = &Registers[Bar][Offset / 4];
    return STATUS_SUCCESS;
}

static void HostWrite(volatile ULONG* Register, ULONG Value)
{
    Writes++;
    LastRegister = Register;
    LastValue = Value;
}
#undef WRITE_REGISTER_ULONG
#define WRITE_REGISTER_ULONG(r, v) HostWrite((r), (v))

#include "table.inc"
#include "extracted.inc"

static const char* const Protected[] = {
    "ERRS", "START", "SGTA", "IIMTC", "IIMCL", "INTST", "INTEN",
    "CLRERR", "CLRIRQ",
    "JTAGNUM", "JTAGDAT", "MAMDAT", "MAMPGO", "MAMSEQ", "MAMRGO",
    "MTTCTL", "MTTRGO", "GPIODIR", "GPIODAT", "ONEWIRE",
    /* read-only */
    "FVER", "IIMST", "SPIDIN", "JTAGDIN", "MTTNUM", "ACQFVER", "RMICUM", "ACQCUM"
};

static LECS65_DEVICE_EXTENSION Dev;
static UCHAR Request[LECS65_LEGACY_REGISTER_ENTRY_BYTES + 1];

static void Check(const char* name, int ok)
{
    Checks++;
    if (!ok) {
        Failures++;
    }
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
}

static NTSTATUS Set(ULONG index, ULONG value, ULONG inputLength, ULONG outputLength)
{
    memset(&Dev, 0, sizeof(Dev));
    memset(Request, 0, sizeof(Request));
    memcpy(Request + 0x101, &index, sizeof(index));
    memcpy(Request + 0x106, &value, sizeof(value));
    Writes = 0;
    LastRegister = NULL;
    LastValue = 0;
    return LecSetLegacyRegister(&Dev, Request, inputLength, outputLength);
}

static ULONG IndexOf(const char* name)
{
    ULONG i;
    for (i = 0; i < LECS65_LEGACY_REGISTER_COUNT; i++) {
        if (strcmp(g_LecLegacyRegisterList[i].Name, name) == 0) {
            return i;
        }
    }
    return MAXDWORD;
}

static int IsProtectedName(const char* name)
{
    size_t i;
    for (i = 0; i < ARRAYSIZE(Protected); i++) {
        if (strcmp(Protected[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

int main(void)
{
    const ULONG size = LECS65_LEGACY_REGISTER_ENTRY_BYTES;
    ULONG i;
    int found = 0, refused = 0, allowed = 0;

    Check("the recorded XStream request writes TxCount",
        Set(2, 2, size, 0) == STATUS_SUCCESS && Writes == 1 &&
        LastRegister == &Registers[1][0x408 / 4] && LastValue == 2);

    for (i = 0; i < ARRAYSIZE(Protected); i++) {
        found += IndexOf(Protected[i]) != MAXDWORD;
    }
    Check("every protected name exists in the register table", found == ARRAYSIZE(Protected));

    for (i = 0; i < LECS65_LEGACY_REGISTER_COUNT; i++) {
        const LECS65_LEGACY_REGISTER_LIST_ENTRY* entry = &g_LecLegacyRegisterList[i];
        NTSTATUS status = Set(i, 0xA5A50000UL + i, size, 0);

        if (IsProtectedName(entry->Name)) {
            if (status == STATUS_ACCESS_DENIED && Writes == 0) {
                refused++;
            }
            else {
                printf("  %s was not refused\n", entry->Name);
            }
        }
        else if (status == STATUS_SUCCESS && Writes == 1 &&
            LastRegister == &Registers[entry->Bar][entry->Offset / 4] &&
            LastValue == 0xA5A50000UL + i) {
            allowed++;
        }
        else {
            printf("  %s was not written\n", entry->Name);
        }
    }
    Check("DMA, interrupt, START, JTAG, FPGA, license and read-only registers are refused",
        refused == ARRAYSIZE(Protected));
    Check("the other 15 registers are written once at their own place",
        allowed == 15 && ARRAYSIZE(Protected) == LECS65_LEGACY_REGISTER_COUNT - 15);

    Check("ERRM keeps its shadow",
        Set(IndexOf("ERRM"), 0x1234, size, 0) == STATUS_SUCCESS && Dev.LegacyErrmShadow == 0x1234);
    Check("SPICTL keeps its shadow",
        Set(IndexOf("SPICTL"), 0x55, size, 0) == STATUS_SUCCESS &&
        Dev.LegacySpiControlShadow == 0x55 && Dev.LegacySpiInitialized);

    Check("a physical offset is not an index",
        Set(0x408, 2, size, 0) == STATUS_INVALID_PARAMETER && Writes == 0);
    Check("the first index behind the table is refused",
        Set(LECS65_LEGACY_REGISTER_COUNT, 2, size, 0) == STATUS_INVALID_PARAMETER && Writes == 0);
    Check("a short request is refused",
        Set(2, 2, size - 1, 0) == STATUS_INVALID_BUFFER_SIZE && Writes == 0);
    Check("a long request is refused",
        Set(2, 2, size + 1, 0) == STATUS_INVALID_BUFFER_SIZE && Writes == 0);
    Check("an output buffer is refused",
        Set(2, 2, size, 4) == STATUS_INVALID_BUFFER_SIZE && Writes == 0);
    Writes = 0;
    Check("a missing request is refused",
        LecSetLegacyRegister(&Dev, NULL, size, 0) == STATUS_INVALID_BUFFER_SIZE && Writes == 0);

    ResolveStatus = STATUS_DEVICE_NOT_READY;
    Check("without registers nothing is written and no shadow changes",
        Set(IndexOf("ERRM"), 0x1234, size, 0) == STATUS_DEVICE_NOT_READY &&
        Writes == 0 && Dev.LegacyErrmShadow == 0);

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures != 0;
}

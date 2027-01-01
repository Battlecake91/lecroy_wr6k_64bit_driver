/* Runs the real DmaRuntime.c, DmaPool.c, DmaAdapterStage.c, DmaLayout.c and
 * DmaCompletion.c against a small board model. Included as source so that the
 * image-wide quarantine latch can be reset like a driver reload. */
#include <stdio.h>
#include "../../driver/DmaRuntime.c"

#pragma warning(disable: 4152) /* stub functions for unused DDI slots */
#define USER_OFFSET 0x124U        /* caller buffers are not page aligned */
#define USER_BYTES  (3334144U)    /* XStream request that failed with 8 GiB */
#define TRAILER     0xFEEDC0DEU

static unsigned passed, failed;
static long poolOutstanding, commonOutstanding, badFree, puts_;
static int mapFails, blockDuringSync;
static struct { char* Virtual; uint64_t Logical; ULONG Length; } common[600];
static unsigned commonCount;
static uint64_t nextLogical = 0x20000000U;
static DMA_ADAPTER adapter;
static DMA_OPERATIONS ops;
static FAKE_DEVICE pdo;
static LECS65_DEVICE_EXTENSION ext;
static LECS65_TRANSFER transfer;
static MDL mdls[2];
static char* user;
static volatile ULONG control, go, intst;
static unsigned controlWrites, goWrites, intstReads, intstWrites;
static ULONG controlLast, intstLast;
static int intstStuck;

void* FakeExAllocatePool2(ULONG flags, size_t size, ULONG tag) { (void)flags; (void)tag; ++poolOutstanding; return malloc(size); }
VOID FakeExFreePoolWithTag(void* p, ULONG tag) { (void)tag; if (p) { --poolOutstanding; free(p); } }
VOID LecTrace(PCSTR format, ...) { (void)format; }
LONG KeReleaseMutex(KMUTEX* m, BOOLEAN w) { (void)w; m->Signaled = 1; return 0; }
PVOID MmGetSystemAddressForMdlSafe(PMDL m, ULONG p) { (void)p; return mapFails ? NULL : m->Va; }

static PVOID allocCommon(PDMA_ADAPTER a, ULONG length, LARGE_INTEGER* logical, BOOLEAN cache)
{
    (void)a; (void)cache;
    if (commonCount == RTL_NUMBER_OF(common)) return NULL;
    common[commonCount].Virtual = _aligned_malloc(length, PAGE_SIZE);
    memset(common[commonCount].Virtual, 0x5A, length);
    common[commonCount].Logical = nextLogical;
    common[commonCount].Length = length;
    logical->QuadPart = (LONGLONG)nextLogical;
    nextLogical += length + 0x3000U;
    ++commonOutstanding;
    return common[commonCount++].Virtual;
}
static VOID freeCommon(PDMA_ADAPTER a, ULONG length, LARGE_INTEGER logical, PVOID p, BOOLEAN cache)
{
    unsigned i;
    (void)a; (void)cache;
    for (i = 0; i < commonCount; ++i)
        if (common[i].Virtual == p && common[i].Length == length && common[i].Logical == (uint64_t)logical.QuadPart) {
            _aligned_free(p); common[i].Virtual = NULL; --commonOutstanding; return;
        }
    ++badFree;
}
static VOID put(PDMA_ADAPTER a) { (void)a; ++puts_; }
static NTSTATUS stub(void) { return STATUS_NOT_SUPPORTED; }
PDMA_ADAPTER FakeIoGetDmaAdapter(PDEVICE_OBJECT d, PDEVICE_DESCRIPTION x, PULONG n) { (void)d; (void)x; *n = 512; return &adapter; }

static void* deviceView(uint32_t address, uint32_t bytes)
{
    unsigned i;
    for (i = 0; i < commonCount; ++i)
        if (common[i].Virtual && address >= common[i].Logical && (uint64_t)address + bytes <= common[i].Logical + common[i].Length)
            return common[i].Virtual + (address - common[i].Logical);
    return NULL;
}

/* Board model: follows SGTA through device-visible memory only. */
static uint32_t boardRun(uint32_t sgta, uint32_t seed)
{
    uint32_t written = 0, i, *target;
    for (;;) {
        LECS65_DMA_LAYOUT_ENTRY* e = deviceView(sgta, sizeof(*e));
        if (e == NULL) return 0xFFFFFFFFU;
        if (e->CountDwords == 0 && e->DeviceAddress == 0) return written;
        if (e->CountDwords == 0) { sgta = e->DeviceAddress; continue; }
        target = deviceView(e->DeviceAddress, e->CountDwords * 4U);
        if (target == NULL) return 0xFFFFFFFFU;
        for (i = 0; i < e->CountDwords; ++i) target[i] = seed ^ written++;
        sgta += sizeof(*e);
    }
}

VOID WRITE_REGISTER_ULONG(volatile ULONG* r, ULONG v)
{
    if (r == &intst) { /* write one to clear */
        ++intstWrites; intstLast = v;
        if (!intstStuck) intst &= ~v;
        return;
    }
    *r = v;
    if (r == &control) { ++controlWrites; controlLast = v; }
    if (r == &go) ++goWrites;
}
ULONG READ_REGISTER_ULONG(volatile ULONG* r) { if (r == &intst) ++intstReads; return *r; }
BOOLEAN KeSynchronizeExecution(PKINTERRUPT i, PKSYNCHRONIZE_ROUTINE routine, PVOID context)
{
    (void)i;
    if (blockDuringSync && routine == LecDmaCommitGo) ext.DmaHardwareUnavailable = 1; /* removal wins the race */
    return routine(context);
}

static void check(const char* label, int ok)
{
    printf("[%s] %s\n", ok ? "PASS" : "FAIL", label);
    if (ok) ++passed; else ++failed;
}

static void prepareUser(ULONG bytes, uint32_t seed)
{
    ULONG i, first = bytes > 0x100000U ? 0x100000U + 0xA00U : bytes;
    uint32_t* words = (uint32_t*)(user + USER_OFFSET);
    for (i = 0; i < bytes / 4U; ++i) words[i] = seed ^ i;
    words[bytes / 4U] = TRAILER;
    mdls[0].Va = words; mdls[0].Size = first; mdls[0].MdlFlags = MDL_PAGES_LOCKED;
    mdls[0].Next = first < bytes ? &mdls[1] : NULL;
    mdls[1].Va = (char*)words + first; mdls[1].Size = bytes - first; mdls[1].MdlFlags = MDL_PAGES_LOCKED; mdls[1].Next = NULL;
    memset(&transfer, 0, sizeof(transfer));
    transfer.Token = 7; transfer.DataBytes = bytes; transfer.SourceMdlChain = mdls;
}
static int userIs(ULONG bytes, uint32_t seed)
{
    ULONG i;
    const uint32_t* words = (const uint32_t*)(user + USER_OFFSET);
    for (i = 0; i < bytes / 4U; ++i) if (words[i] != (seed ^ i)) return 0;
    return words[bytes / 4U] == TRAILER;
}

/* The real ISR and DPC are covered by test-interrupt-service.c. */
static void physicalIrq(void)
{
    (void)LecDmaCompletionObservePhysicalIrq(&ext.DmaCompletion, (ULONGLONG)ext.DmaActiveGeneration);
}
static int dpc(void)
{
    return ext.CurrentTransfer != NULL &&
        LecDmaCompletionConsumeSignal(&ext.DmaCompletion, (ULONGLONG)ext.DmaActiveGeneration);
}

static NTSTATUS start(void)
{
    memset(&ext, 0, sizeof(ext));
    ext.PhysicalDeviceObject = &pdo;
    ext.TransferMutex.Signaled = 1;
    KeInitializeSpinLock(&ext.DmaCompletionLock);
    ext.InterruptConnected = TRUE;
    ext.InterruptObject = (PKINTERRUPT)&ext;
    mapFails = blockDuringSync = intstStuck = 0;
    controlWrites = goWrites = intstReads = intstWrites = 0;
    intst = 0x20U; /* idle value of the real board */
    commonCount = 0;
    return LecDmaRuntimeStart(&ext);
}

/* One complete request the way the MAM and MTT handlers issue it. */
static NTSTATUS run(ULONG bytes, uint32_t seed)
{
    NTSTATUS status = LecDmaPrepareTransfer(&ext, &transfer);
    if (!NT_SUCCESS(status)) return status;
    status = LecDmaClearStaleCompletion(&ext, &intst, &control);
    if (NT_SUCCESS(status)) status = LecDmaSelectTransfer(&ext, &transfer);
    if (NT_SUCCESS(status)) status = LecDmaLaunchTransfer(&ext, &control, &go, 3256);
    if (NT_SUCCESS(status)) {
        if (boardRun(transfer.DescriptorTablePhysical, seed) != bytes / 4U) return STATUS_INTERNAL_ERROR;
        physicalIrq();
        status = dpc() ? STATUS_SUCCESS : STATUS_IO_TIMEOUT;
    }
    LecDmaDeselectTransfer(&ext, &transfer);
    return LecDmaFinishTransfer(&ext, &transfer, status);
}

static int retained(long before)
{
    NTSTATUS prepare;
    LecDmaRuntimeStop(&ext);
    prepare = LecDmaPrepareTransfer(&ext, &transfer);
    return prepare == STATUS_DEVICE_NOT_READY && commonOutstanding == before &&
        ext.DmaRuntime != NULL && ext.DmaRuntime->Transfer == NULL && puts_ == 0;
}
/* Driver image reload: the latch is new, old memory stays allocated. */
static void reload(void) { g_DmaQuarantined = 0; }

int main(void)
{
    LECS65_DEVICE_EXTENSION old;
    ULONG i, bytes;
    uint32_t late;
    long blocks;
    int ok;

    ops.Size = sizeof(ops);
    ops.PutDmaAdapter = put;
    ops.AllocateCommonBuffer = allocCommon;
    ops.FreeCommonBuffer = freeCommon;
    ops.GetDmaTransferInfo = (void*)stub; ops.AllocateAdapterChannelEx = (void*)stub;
    ops.MapTransferEx = (void*)stub; ops.FlushAdapterBuffersEx = (void*)stub;
    ops.InitializeDmaTransferContext = (void*)stub; ops.FreeAdapterObject = (void*)stub;
    adapter.DmaOperations = &ops;
    user = _aligned_malloc(0x1100000U, PAGE_SIZE);
    if (user == NULL) return 2;

    check("START allocates table and pool", start() == STATUS_SUCCESS && commonOutstanding == 257);
    prepareUser(USER_BYTES, 0x11000000U);
    check("3,334,144-byte request completes with 512 map registers",
        run(USER_BYTES, 0xAB000000U) == STATUS_SUCCESS && userIs(USER_BYTES, 0xAB000000U));
    check("exactly one completion-control and one GO write", controlWrites == 1 && goWrites == 1 && go == 3256);
    check("no stale completion: one status read, no acknowledge", intstReads == 1 && intstWrites == 0 && intst == 0x20U);
    check("runtime idle again", ext.DmaRuntime->Token == 0 && ext.DmaRuntime->Transfer == NULL && transfer.DescriptorTablePhysical == 0);

    for (ok = 1, i = 1; i <= 400; ++i) {
        bytes = i % 40 == 0 ? 0x00FFFC00U : (i * 7919U % 0x60000U & ~3U) + 4U;
        prepareUser(bytes, i << 24);
        ok &= run(bytes, 0x5C000000U + (i << 20)) == STATUS_SUCCESS && userIs(bytes, 0x5C000000U + (i << 20));
    }
    check("400 consecutive requests from 4 bytes to 16 MiB", ok);

    prepareUser(0x01000004U, 1);
    check("request above the pool is refused without GO", LecDmaPrepareTransfer(&ext, &transfer) == STATUS_INSUFFICIENT_RESOURCES && userIs(0x01000004U, 1));
    prepareUser(0x5400U, 2); mapFails = 1; goWrites = 0;
    check("missing system mapping is refused without GO", run(0x5400U, 9) == STATUS_INSUFFICIENT_RESOURCES && goWrites == 0);
    mapFails = 0;
    (void)LecDmaPrepareTransfer(&ext, &transfer);
    (void)LecDmaSelectTransfer(&ext, &transfer);
    LecDmaDeselectTransfer(&ext, &transfer);
    check("failure after selection but before GO is cancelled",
        LecDmaFinishTransfer(&ext, &transfer, STATUS_IO_DEVICE_ERROR) == STATUS_IO_DEVICE_ERROR && userIs(0x5400U, 2));
    check("next request works after all refusals", run(0x5400U, 0x77000000U) == STATUS_SUCCESS && userIs(0x5400U, 0x77000000U));

    prepareUser(0x5400U, 6); intst = 0x21U; controlWrites = goWrites = intstWrites = 0;
    check("stale completion is acknowledged before the transfer starts",
        run(0x5400U, 0x78000000U) == STATUS_SUCCESS && userIs(0x5400U, 0x78000000U) && goWrites == 1);
    check("stale completion: only bit 0 is acknowledged", intstWrites == 1 && intstLast == 1U && intst == 0x20U && controlWrites == 2 && controlLast == 1U);
    prepareUser(0x5400U, 7); intst = 0x21U; intstStuck = 1; controlWrites = goWrites = 0;
    check("completion bit that stays set fails the request before GO",
        run(0x5400U, 9) == STATUS_DEVICE_BUSY && goWrites == 0 && controlWrites == 1 && controlLast == 0U && userIs(0x5400U, 7));
    check("the same without quarantine", !ext.DmaUnknownActive && ext.DmaRuntime->Transfer == NULL && ext.DmaRuntime->Token == 0);
    intst = 0xFFFFFFFFU; goWrites = 0;
    check("missing board (all ones) fails before GO", run(0x5400U, 9) == STATUS_DEVICE_BUSY && goWrites == 0 && !ext.DmaUnknownActive);
    intstStuck = 0; intst = 0x20U;
    check("next request works afterwards", run(0x5400U, 0x79000000U) == STATUS_SUCCESS && userIs(0x5400U, 0x79000000U));
    ext.CurrentTransfer = &transfer; intstReads = intstWrites = 0;
    check("an active transfer is never acknowledged from here", LecDmaClearStaleCompletion(&ext, &intst, &control) == STATUS_DEVICE_NOT_READY && intstReads == 0 && intstWrites == 0);
    ext.CurrentTransfer = NULL;
    LecDmaRuntimeStop(&ext);
    check("STOP frees everything", commonOutstanding == 0 && poolOutstanding == 0 && badFree == 0 && puts_ == 1 && pdo.References == 0 && ext.DmaRuntime == NULL);
    puts_ = 0;

    (void)start(); blocks = commonOutstanding;
    prepareUser(USER_BYTES, 0x22000000U);
    (void)LecDmaPrepareTransfer(&ext, &transfer);
    late = transfer.DescriptorTablePhysical;
    (void)LecDmaSelectTransfer(&ext, &transfer);
    (void)LecDmaLaunchTransfer(&ext, &control, &go, 1);
    LecDmaDeselectTransfer(&ext, &transfer);
    check("timeout after GO is reported", LecDmaFinishTransfer(&ext, &transfer, STATUS_IO_TIMEOUT) == STATUS_IO_TIMEOUT);
    check("timeout: pool retained, admission closed, caller transfer free", retained(blocks));
    check("timeout: late board write hits only the pool", boardRun(late, 0xEE000000U) == USER_BYTES / 4U && userIs(USER_BYTES, 0x22000000U));
    old = ext;
    check("timeout: restart in the same image is refused", start() == STATUS_DEVICE_NOT_READY && old.DmaRuntime != NULL);
    reload();

    (void)start(); blocks = commonOutstanding;
    prepareUser(0x5400U, 3);
    (void)LecDmaPrepareTransfer(&ext, &transfer);
    (void)LecDmaSelectTransfer(&ext, &transfer);
    (void)LecDmaLaunchTransfer(&ext, &control, &go, 1);
    /* The ISR does this when the board reads as all ones. */
    (void)LecDmaCompletionFinishWait(&ext.DmaCompletion, (ULONGLONG)ext.DmaActiveGeneration, FALSE);
    LecDmaDeselectTransfer(&ext, &transfer);
    check("a board that stops answering is not a success",
        LecDmaFinishTransfer(&ext, &transfer, STATUS_SUCCESS) == STATUS_IO_DEVICE_ERROR && userIs(0x5400U, 3) && retained(blocks));
    reload();

    (void)start(); blocks = commonOutstanding;
    prepareUser(0x5400U, 4);
    (void)LecDmaPrepareTransfer(&ext, &transfer);
    (void)LecDmaSelectTransfer(&ext, &transfer);
    (void)LecDmaLaunchTransfer(&ext, &control, &go, 1);
    LecDmaRuntimeSurprise(&ext);
    LecDmaDeselectTransfer(&ext, &transfer);
    check("surprise removal during DMA retains the pool",
        LecDmaFinishTransfer(&ext, &transfer, STATUS_DEVICE_NOT_READY) == STATUS_DEVICE_NOT_READY && userIs(0x5400U, 4) && retained(blocks));
    reload();

    (void)start(); blocks = commonOutstanding;
    prepareUser(0x5400U, 5); blockDuringSync = 1; goWrites = 0;
    check("removal just before GO writes no GO and retains",
        run(0x5400U, 9) == STATUS_IO_DEVICE_ERROR && goWrites == 0 && userIs(0x5400U, 5) && retained(blocks));
    reload();

    printf("DMA runtime: %u passed, %u failed\n", passed, failed);
    return failed ? 1 : 0;
}

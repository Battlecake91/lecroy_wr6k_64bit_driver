/* Actual inactive synchronous DMA v3 bridge under fake WDM DDIs. */
#include <stdio.h>
#include "../../driver/DmaSyncStage.h"
#include "../../driver/DmaLayout.h"

#ifndef STATUS_IO_TIMEOUT
#define STATUS_IO_TIMEOUT ((NTSTATUS)0xC00000B5L)
#endif

enum {
    MODE_NORMAL,
    MODE_GET_RESOURCE_FAILURE,
    MODE_INIT_FAILURE,
    MODE_SUCCESS_WITH_NULL_LIST,
    MODE_BLOCK_GET,
    MODE_BLOCK_FREE,
    MODE_BLOCK_COMMON_FAILURE,
    MODE_PARTIAL_MAPPING,
    MODE_ZERO_MAPPED_LENGTH,
    MODE_OVERREPORTED_LENGTH,
    MODE_NULL_REGISTER_BASE,
    MODE_FLUSH_FAILURE
};

static unsigned passed, failed;
static volatile LONG initCalls, getCalls, freeCalls, flushCalls;
static volatile LONG mainFreeCalls, otherFreeCalls;
static volatile LONG poolOutstanding, failNextPoolAllocation;
static volatile LONG badDdiArguments;
static volatile LONG putCalls, commonAllocateCalls, commonFreeCalls;
static volatile LONG mode;
static PDMA_ADAPTER ioAdapterResult;
static ULONG ioMapRegisters;
static ULONG requiredMapRegisters = 1;
static ULONG lastFlushLength;
static DEVICE_DESCRIPTION lastDescription;
static BOOLEAN commonAvailable;
static BOOLEAN commonMisaligned;
static PHYSICAL_ADDRESS commonLogical;
static __declspec(align(4096)) char commonBuffer[4096];
static __declspec(align(4096)) char mainDescriptorTable[40U * 4096U];
static __declspec(align(4096)) char otherDescriptorTable[8192];
static __declspec(align(4096)) char drainDescriptorTable[4096];
static __declspec(align(4096)) char repeatDescriptorTable[4096];
static __declspec(align(4096)) char capacityDescriptorTable[4096];
static __declspec(align(4096)) char sameDeviceDescriptorTable[4096];
static __declspec(align(4096)) char initRaceDescriptorTable[4096];
static __declspec(align(4096)) char initBlockDescriptorTable[4096];
static HANDLE getEntered, allowGet, freeEntered, allowFree;
static HANDLE commonEntered, allowCommon;
static DMA_ADAPTER adapter, otherAdapter;
static DMA_OPERATIONS ops, otherOps;
static FAKE_DEVICE device, otherDevice;
static LECS65_DMA_ADAPTER_CONTEXT adapterContext, otherAdapterContext;
static LECS65_SG_SYNC_OWNER owner, otherOwner;
static MDL mdls[2];
static SCATTER_GATHER_LIST sg;
static char bytes[128];
void* FakeExAllocatePool2(ULONG flags, size_t size, ULONG tag)
{
    void* allocation;
    UNREFERENCED_PARAMETER(flags);
    UNREFERENCED_PARAMETER(tag);
    if (InterlockedExchange(&failNextPoolAllocation, 0) != 0) {
        return NULL;
    }
    allocation = malloc(size);
    if (allocation != NULL) {
        InterlockedIncrement(&poolOutstanding);
    }
    return allocation;
}

VOID FakeExFreePoolWithTag(void* allocation, ULONG tag)
{
    UNREFERENCED_PARAMETER(tag);
    if (allocation != NULL) {
        InterlockedDecrement(&poolOutstanding);
        free(allocation);
    }
}

PDMA_ADAPTER
FakeIoGetDmaAdapter(
    PDEVICE_OBJECT deviceObject,
    PDEVICE_DESCRIPTION description,
    PULONG numberOfMapRegisters)
{
    UNREFERENCED_PARAMETER(deviceObject);
    lastDescription = *description;
    *numberOfMapRegisters = ioMapRegisters;
    return ioAdapterResult;
}

static void check(const char* label, int ok)
{
    printf("[%s] %s\n", ok ? "PASS" : "FAIL", label);
    if (ok) {
        ++passed;
    }
    else {
        ++failed;
    }
}

static NTSTATUS fakeInit(PDMA_ADAPTER dmaAdapter, void* context)
{
    UNREFERENCED_PARAMETER(dmaAdapter);
    InterlockedIncrement(&initCalls);
    if (mode == MODE_INIT_FAILURE) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    memset(context, 0, DMA_TRANSFER_CONTEXT_SIZE_V1);
    return STATUS_SUCCESS;
}

static NTSTATUS fakeTransferInfo(PDMA_ADAPTER dmaAdapter, PMDL mdl,
    ULONGLONG offset, ULONG length, BOOLEAN write, PDMA_TRANSFER_INFO info)
{
    UNREFERENCED_PARAMETER(dmaAdapter);
    UNREFERENCED_PARAMETER(mdl);
    if (offset != 0 || length == 0 || write ||
        info->Version != DMA_TRANSFER_INFO_VERSION1) {
        InterlockedIncrement(&badDdiArguments);
    }
    info->V1.MapRegisterCount = requiredMapRegisters;
    info->V1.ScatterGatherElementCount = 3;
    info->V1.ScatterGatherListSize = sizeof(sg);
    return STATUS_SUCCESS;
}

static NTSTATUS fakeAllocateChannel(PDMA_ADAPTER dmaAdapter,
    PDEVICE_OBJECT deviceObject, PVOID transferContext, ULONG registers,
    ULONG flags, PVOID callback, PVOID callbackContext, PVOID* base)
{
    UNREFERENCED_PARAMETER(deviceObject);
    UNREFERENCED_PARAMETER(transferContext);
    InterlockedIncrement(&getCalls);
    if (registers != requiredMapRegisters || flags != DMA_SYNCHRONOUS_CALLBACK ||
        callback || callbackContext || !base) {
        InterlockedIncrement(&badDdiArguments);
    }
    if (mode == MODE_BLOCK_GET) {
        SetEvent(getEntered);
        WaitForSingleObject(allowGet, INFINITE);
    }
    if (mode == MODE_GET_RESOURCE_FAILURE) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    *base = mode == MODE_NULL_REGISTER_BASE ? NULL : dmaAdapter; /* opaque handle */
    return STATUS_SUCCESS;
}

static NTSTATUS fakeMap(PDMA_ADAPTER dmaAdapter, PMDL mdl, PVOID base,
    ULONGLONG offset, ULONG deviceOffset, PULONG size, BOOLEAN write,
    PSCATTER_GATHER_LIST list, ULONG listBytes, PVOID completion,
    PVOID completionContext)
{
    UNREFERENCED_PARAMETER(mdl);
    if (base != dmaAdapter || offset || deviceOffset || !size ||
        !*size || write || !list || listBytes != sizeof(sg) ||
        completion || completionContext) {
        InterlockedIncrement(&badDdiArguments);
        return STATUS_INVALID_PARAMETER;
    }
    if (mode == MODE_ZERO_MAPPED_LENGTH || mode == MODE_OVERREPORTED_LENGTH) {
        *size = mode == MODE_ZERO_MAPPED_LENGTH ? 0 : *size + 4;
        list->NumberOfElements = 1;
        list->Elements[0] = sg.Elements[0];
        list->Elements[0].Length = *size;
    } else if (mode == MODE_PARTIAL_MAPPING) {
        *size /= 2;
        list->NumberOfElements = 1;
        list->Elements[0] = sg.Elements[0];
        list->Elements[0].Length = *size;
    } else if (mode == MODE_SUCCESS_WITH_NULL_LIST) {
        list->NumberOfElements = 0;
    } else {
        memcpy(list, &sg, sizeof(sg));
    }
    return STATUS_SUCCESS;
}

static NTSTATUS fakeFlush(PDMA_ADAPTER dmaAdapter, PMDL mdl, PVOID base,
    ULONGLONG offset, ULONG size, BOOLEAN write)
{
    InterlockedIncrement(&flushCalls);
    lastFlushLength = size;
    if (base != dmaAdapter || !mdl || offset || !size || write) {
        InterlockedIncrement(&badDdiArguments);
        return STATUS_INVALID_PARAMETER;
    }
    return mode == MODE_FLUSH_FAILURE ? STATUS_INTERNAL_ERROR : STATUS_SUCCESS;
}

static VOID fakeFree(PDMA_ADAPTER dmaAdapter, int action)
{
    if (action != DeallocateObject) {
        InterlockedIncrement(&badDdiArguments);
    }
    InterlockedIncrement(&freeCalls);
    if (dmaAdapter == &adapter) {
        InterlockedIncrement(&mainFreeCalls);
    }
    else if (dmaAdapter == &otherAdapter) {
        InterlockedIncrement(&otherFreeCalls);
    }
    if (mode == MODE_BLOCK_FREE) {
        SetEvent(freeEntered);
        WaitForSingleObject(allowFree, INFINITE);
    }
}

static VOID fakePut(PDMA_ADAPTER dmaAdapter)
{
    UNREFERENCED_PARAMETER(dmaAdapter);
    InterlockedIncrement(&putCalls);
}

static PVOID
fakeAllocateCommon(
    PDMA_ADAPTER dmaAdapter,
    ULONG length,
    LARGE_INTEGER* logical,
    BOOLEAN cacheEnabled)
{
    UNREFERENCED_PARAMETER(dmaAdapter);
    UNREFERENCED_PARAMETER(length);
    UNREFERENCED_PARAMETER(cacheEnabled);
    InterlockedIncrement(&commonAllocateCalls);
    if (mode == MODE_BLOCK_COMMON_FAILURE) {
        SetEvent(commonEntered);
        WaitForSingleObject(allowCommon, INFINITE);
        return NULL;
    }
    if (!commonAvailable) {
        return NULL;
    }
    *logical = commonLogical;
    return commonBuffer + (commonMisaligned ? 8 : 0);
}

static VOID
fakeFreeCommon(
    PDMA_ADAPTER dmaAdapter,
    ULONG length,
    LARGE_INTEGER logical,
    PVOID buffer,
    BOOLEAN cacheEnabled)
{
    UNREFERENCED_PARAMETER(dmaAdapter);
    UNREFERENCED_PARAMETER(length);
    UNREFERENCED_PARAMETER(logical);
    UNREFERENCED_PARAMETER(buffer);
    UNREFERENCED_PARAMETER(cacheEnabled);
    InterlockedIncrement(&commonFreeCalls);
}

static void initOperations(PDMA_OPERATIONS operations)
{
    memset(operations, 0, sizeof(*operations));
    operations->Size = sizeof(*operations);
    operations->PutDmaAdapter = fakePut;
    operations->AllocateCommonBuffer = fakeAllocateCommon;
    operations->FreeCommonBuffer = fakeFreeCommon;
    operations->InitializeDmaTransferContext = fakeInit;
    operations->GetDmaTransferInfo = fakeTransferInfo;
    operations->AllocateAdapterChannelEx = fakeAllocateChannel;
    operations->MapTransferEx = fakeMap;
    operations->FlushAdapterBuffersEx = fakeFlush;
    operations->FreeAdapterObject = fakeFree;
}

static void initAdapterContext(
    PLECS65_DMA_ADAPTER_CONTEXT context,
    PDMA_ADAPTER dmaAdapter,
    PDEVICE_OBJECT deviceObject,
    PVOID table,
    ULONG tableLength,
    ULONGLONG tableLogical)
{
    memset(context, 0, sizeof(*context));
    context->Adapter = dmaAdapter;
    context->PhysicalDeviceObject = deviceObject;
    context->NumberOfMapRegisters = 20000;
    context->TableVirtual = table;
    context->TableLength = tableLength;
    context->TableLogical.QuadPart = tableLogical;
    KeInitializeSpinLock(&context->Lock);
}

static void setup(void)
{
    memset(&adapter, 0, sizeof(adapter));
    memset(&otherAdapter, 0, sizeof(otherAdapter));
    memset(&device, 0, sizeof(device));
    memset(&otherDevice, 0, sizeof(otherDevice));
    memset(mdls, 0, sizeof(mdls));
    memset(&sg, 0, sizeof(sg));
    initOperations(&ops);
    initOperations(&otherOps);
    adapter.DmaOperations = &ops;
    otherAdapter.DmaOperations = &otherOps;
    initAdapterContext(&adapterContext, &adapter, &device,
        mainDescriptorTable, sizeof(mainDescriptorTable), 0x30000);
    initAdapterContext(&otherAdapterContext, &otherAdapter, &otherDevice,
        otherDescriptorTable, sizeof(otherDescriptorTable), 0x40000);
    mdls[0].Va = bytes;
    mdls[0].Size = 128;
    mdls[0].MdlFlags = MDL_PAGES_LOCKED;
    sg.NumberOfElements = 2;
    sg.Elements[0].Address.QuadPart = 0x10000;
    sg.Elements[0].Length = 64;
    sg.Elements[1].Address.QuadPart = 0x20000;
    sg.Elements[1].Length = 64;
    getEntered = CreateEvent(NULL, TRUE, FALSE, NULL);
    allowGet = CreateEvent(NULL, TRUE, FALSE, NULL);
    freeEntered = CreateEvent(NULL, TRUE, FALSE, NULL);
    allowFree = CreateEvent(NULL, TRUE, FALSE, NULL);
    commonEntered = CreateEvent(NULL, TRUE, FALSE, NULL);
    allowCommon = CreateEvent(NULL, TRUE, FALSE, NULL);
    passed = failed = 0;
    initCalls = getCalls = freeCalls = flushCalls = 0;
    mainFreeCalls = otherFreeCalls = 0;
    poolOutstanding = failNextPoolAllocation = 0;
    badDdiArguments = 0;
    putCalls = commonAllocateCalls = commonFreeCalls = 0;
    ioAdapterResult = NULL;
    ioMapRegisters = 0;
    memset(&lastDescription, 0, sizeof(lastDescription));
    commonAvailable = FALSE;
    commonMisaligned = FALSE;
    commonLogical.QuadPart = 0;
    mode = MODE_NORMAL;
}

typedef struct _COPY_RACE {
    PLECS65_SG_SYNC_OWNER Owner;
    ULONGLONG Token;
    volatile LONG Errors;
} COPY_RACE;

static DWORD WINAPI concurrentCopy(void* argument)
{
    COPY_RACE* race = (COPY_RACE*)argument;
    SCATTER_GATHER_ELEMENT elements[3];
    ULONG copied;
    unsigned i;

    for (i = 0; i < 3000; ++i) {
        NTSTATUS status = LecSgSyncCopySegments(
            race->Owner, race->Token, elements, 3, &copied);
        if (!(status == STATUS_INVALID_PARAMETER ||
            (status == STATUS_SUCCESS && copied == 2 &&
             elements[0].Address.QuadPart == 0x10000))) {
            InterlockedIncrement(&race->Errors);
        }
    }
    return 0;
}

typedef struct _RELEASE_THREAD {
    PLECS65_SG_SYNC_OWNER Owner;
    ULONGLONG Token;
    NTSTATUS Status;
} RELEASE_THREAD;

static DWORD WINAPI concurrentRelease(void* argument)
{
    RELEASE_THREAD* release = (RELEASE_THREAD*)argument;
    release->Status = LecSgSyncReleaseNoLaunch(
        release->Owner, release->Token);
    return 0;
}

typedef struct _MAP_THREAD {
    PLECS65_SG_SYNC_OWNER Owner;
    PMDL Mdl;
    ULONG Length;
    ULONGLONG Token;
    NTSTATUS Status;
} MAP_THREAD;

typedef struct _INIT_THREAD {
    PLECS65_SG_SYNC_OWNER Owner;
    PLECS65_DMA_ADAPTER_CONTEXT Context;
    NTSTATUS Status;
} INIT_THREAD;

typedef struct _OWNER_THREAD {
    PLECS65_SG_SYNC_OWNER Owner;
    NTSTATUS Status;
} OWNER_THREAD;

static DWORD WINAPI concurrentMap(void* argument)
{
    MAP_THREAD* map = (MAP_THREAD*)argument;
    map->Status = LecSgSyncMapNoLaunch(
        map->Owner, map->Mdl, map->Length, &map->Token);
    return 0;
}

static DWORD WINAPI concurrentInit(void* argument)
{
    INIT_THREAD* init = (INIT_THREAD*)argument;
    init->Status = LecSgSyncOwnerInit(init->Owner, init->Context);
    return 0;
}

static DWORD WINAPI concurrentDestroy(void* argument)
{
    OWNER_THREAD* destroy = (OWNER_THREAD*)argument;
    destroy->Status = LecSgSyncOwnerDestroy(destroy->Owner);
    return 0;
}

static int waitForOwnerState(
    PLECS65_SG_SYNC_OWNER target,
    LECS65_SG_SYNC_OWNER_STATE expected)
{
    unsigned attempt;
    for (attempt = 0; attempt < 5000; ++attempt) {
        KIRQL irql;
        LECS65_SG_SYNC_OWNER_STATE current;
        KeAcquireSpinLock(&target->Lock, &irql);
        current = target->State;
        KeReleaseSpinLock(&target->Lock, irql);
        if (current == expected) {
            return 1;
        }
        Sleep(1);
    }
    return 0;
}

int main(void)
{
    ULONGLONG id = 0, second = 0, otherId = 0;
    SCATTER_GATHER_ELEMENT elements[3];
    ULONG count = 0;
    NTSTATUS status;
    COPY_RACE copyRace;
    RELEASE_THREAD releaseA, releaseB;
    MAP_THREAD mapRace;
    HANDLE worker, worker2;
    LONG freesBefore;
    LECS65_SG_SYNC_OWNER rejectedOwner;
    LECS65_SG_SYNC_OWNER drainOwner;
    LECS65_SG_SYNC_OWNER invalidOwner;
    LECS65_SG_SYNC_OWNER repeatOwner;
    LECS65_SG_SYNC_OWNER capacityOwner;
    LECS65_SG_SYNC_OWNER sameDeviceOwner;
    LECS65_SG_SYNC_OWNER initRaceOwner;
    LECS65_SG_SYNC_OWNER initBlockOwner;
    LECS65_DMA_ADAPTER_CONTEXT drainContext;
    LECS65_DMA_ADAPTER_CONTEXT invalidContext;
    LECS65_DMA_ADAPTER_CONTEXT repeatContext;
    LECS65_DMA_ADAPTER_CONTEXT capacityContext;
    LECS65_DMA_ADAPTER_CONTEXT sameDeviceContext;
    LECS65_DMA_ADAPTER_CONTEXT initRaceContext;
    LECS65_DMA_ADAPTER_CONTEXT initBlockContext;
    DMA_ADAPTER drainAdapter;
    DMA_OPERATIONS drainOps;
    FAKE_DEVICE drainDevice;
    LECS65_DMA_ADAPTER_CONTEXT* createdContext = NULL;
    LECS65_DMA_ADAPTER_CONTEXT quarantineContext;
    FAKE_DEVICE createDevice;
    ULONG fullOperationsSize;
    LONG putsBefore;
    LONG commonFreesBefore;
    ULONG ignoredCapacity = 0;
    ULONG savedOutstanding;
    ULONGLONG savedToken;
    PLECS65_SG_SYNC_STAGE savedMappings;
    INIT_THREAD initA, initB;
    INIT_THREAD blockedInit;
    OWNER_THREAD blockedDestroy;
    KIRQL heldIrql;
    setup();
    LecSgSyncOwnerConstruct(&owner);
    LecSgSyncOwnerConstruct(&otherOwner);
    LecSgSyncOwnerConstruct(&rejectedOwner);
    LecSgSyncOwnerConstruct(&drainOwner);
    LecSgSyncOwnerConstruct(&invalidOwner);
    LecSgSyncOwnerConstruct(&repeatOwner);
    LecSgSyncOwnerConstruct(&capacityOwner);
    LecSgSyncOwnerConstruct(&sameDeviceOwner);
    LecSgSyncOwnerConstruct(&initRaceOwner);
    LecSgSyncOwnerConstruct(&initBlockOwner);
    memset(&createDevice, 0, sizeof(createDevice));
    check("adapter creation rejects unavailable v3 adapter",
        LecDmaCreateAdapterContext(&createDevice, 0x100000,
            &createdContext) == STATUS_NOT_SUPPORTED &&
        createdContext == NULL && poolOutstanding == 0);

    ioAdapterResult = &adapter;
    ioMapRegisters = 16;
    fullOperationsSize = ops.Size;
    ops.Size = (ULONG)offsetof(DMA_OPERATIONS, FreeAdapterObject);
    putsBefore = putCalls;
    check("short DMA_OPERATIONS table is rejected and put",
        LecDmaCreateAdapterContext(&createDevice, 0x100000,
            &createdContext) == STATUS_NOT_SUPPORTED &&
        createdContext == NULL && putCalls == putsBefore + 1 &&
        poolOutstanding == 0);
    ops.Size = fullOperationsSize;

    ioMapRegisters = 0;
    putsBefore = putCalls;
    check("zero map-register adapter capacity is rejected",
        LecDmaCreateAdapterContext(&createDevice, 0x100000,
            &createdContext) == STATUS_NOT_SUPPORTED &&
        putCalls == putsBefore + 1 && poolOutstanding == 0);

    ioMapRegisters = 16;
    check("valid adapter context owns adapter and PDO",
        LecDmaCreateAdapterContext(&createDevice, 0x100000,
            &createdContext) == STATUS_SUCCESS &&
        createdContext != NULL && createDevice.References == 1 &&
        createdContext->NumberOfMapRegisters == 16 &&
        lastDescription.Version == DEVICE_DESCRIPTION_VERSION3 &&
        lastDescription.Master && lastDescription.ScatterGather &&
        lastDescription.DmaAddressWidth == 32);
    check("common-buffer shortage leaves context reusable",
        LecDmaAllocateCommonTable(createdContext, 4096) ==
            STATUS_INSUFFICIENT_RESOURCES &&
        createdContext->TableVirtual == NULL);
    commonAvailable = TRUE;
    commonLogical.QuadPart = 0x100000000ULL;
    commonFreesBefore = commonFreeCalls;
    check("out-of-range common buffer is returned immediately",
        LecDmaAllocateCommonTable(createdContext, 4096) ==
            STATUS_NOT_SUPPORTED &&
        commonFreeCalls == commonFreesBefore + 1 &&
        createdContext->TableVirtual == NULL);
    commonLogical.QuadPart = 0x30000;
    commonMisaligned = TRUE;
    commonFreesBefore = commonFreeCalls;
    check("misaligned common buffer is returned immediately",
        LecDmaAllocateCommonTable(createdContext, 4096) ==
            STATUS_NOT_SUPPORTED &&
        commonFreeCalls == commonFreesBefore + 1 &&
        createdContext->TableVirtual == NULL);
    commonMisaligned = FALSE;
    check("valid common buffer is retained by adapter context",
        LecDmaAllocateCommonTable(createdContext, 4096) ==
            STATUS_SUCCESS &&
        createdContext->TableVirtual == commonBuffer &&
        createdContext->TableLength == 4096);
    putsBefore = putCalls;
    commonFreesBefore = commonFreeCalls;
    check("proven-idle adapter teardown frees table adapter and PDO",
        LecDmaReleaseAdapterContext(createdContext, TRUE) ==
            STATUS_SUCCESS &&
        commonFreeCalls == commonFreesBefore + 1 &&
        putCalls == putsBefore + 1 && createDevice.References == 0 &&
        poolOutstanding == 0);
    createdContext = NULL;

    initAdapterContext(&quarantineContext, &adapter, &createDevice,
        mainDescriptorTable, sizeof(mainDescriptorTable), 0x30000);
    check("unproven adapter teardown quarantines permanently",
        LecDmaReleaseAdapterContext(&quarantineContext, FALSE) ==
            STATUS_DEVICE_BUSY && quarantineContext.Quarantined &&
        LecDmaClaimSynchronousOwner(
            &quarantineContext, &owner, &ignoredCapacity) ==
            STATUS_DEVICE_BUSY);

    initAdapterContext(&invalidContext, &adapter, &device,
        NULL, 0, 0);
    check("owner rejects a missing descriptor table",
        LecSgSyncOwnerInit(&invalidOwner, &invalidContext) ==
            STATUS_INVALID_DEVICE_STATE &&
        invalidOwner.State == LecSgSyncOwnerConstructed &&
        invalidContext.SynchronousOwner == NULL);
    invalidContext.TableVirtual = mainDescriptorTable;
    invalidContext.TableLength = 8;
    invalidContext.TableLogical.QuadPart = 0x30000;
    check("owner rejects an undersized descriptor table",
        LecSgSyncOwnerInit(&invalidOwner, &invalidContext) ==
            STATUS_INVALID_BUFFER_SIZE &&
        invalidOwner.State == LecSgSyncOwnerConstructed);
    invalidContext.TableLength = 4097;
    check("owner rejects a non-page descriptor length",
        LecSgSyncOwnerInit(&invalidOwner, &invalidContext) ==
            STATUS_INVALID_BUFFER_SIZE);
    invalidContext.TableLength = 0xFFFFF000U;
    check("owner rejects capacity inconsistent with 32-bit backing",
        LecSgSyncOwnerInit(&invalidOwner, &invalidContext) ==
            STATUS_INVALID_BUFFER_SIZE);
    invalidContext.TableLength = 4096;
    invalidContext.TableVirtual = mainDescriptorTable + 8;
    check("owner rejects a misaligned descriptor virtual base",
        LecSgSyncOwnerInit(&invalidOwner, &invalidContext) ==
            STATUS_INVALID_BUFFER_SIZE);
    invalidContext.TableVirtual = mainDescriptorTable;
    invalidContext.TableLogical.QuadPart = 0x30008;
    check("owner rejects a misaligned descriptor logical base",
        LecSgSyncOwnerInit(&invalidOwner, &invalidContext) ==
            STATUS_INVALID_BUFFER_SIZE);

    check("owner claims central adapter context",
        LecSgSyncOwnerInit(&owner, &adapterContext) ==
            STATUS_SUCCESS &&
        adapterContext.SynchronousOwner == &owner &&
        owner.DescriptorSlotCapacity ==
            sizeof(mainDescriptorTable) / sizeof(LECS65_DMA_LAYOUT_ENTRY));
    check("second owner cannot claim same adapter context",
        LecSgSyncOwnerInit(&rejectedOwner, &adapterContext) ==
            STATUS_DEVICE_BUSY);
    check("adapter teardown blocked while owner is claimed",
        LecDmaReleaseAdapterContext(&adapterContext, TRUE) ==
            STATUS_DEVICE_BUSY);

    status = LecSgSyncMapNoLaunch(&owner, &mdls[0], 128, &id);
    check("explicit synchronous allocation and map use DMA v3",
        NT_SUCCESS(status) && id != 0 && initCalls == 1 &&
        getCalls == 1 && badDdiArguments == 0);
    check("mapped stage holds PDO", device.References == 1);
    check("copied SG values match",
        LecSgSyncCopySegments(&owner, id, elements, 3, &count) ==
            STATUS_SUCCESS && count == 2 && elements[0].Length == 64);
    check("bounded copy checks caller capacity",
        LecSgSyncCopySegments(&owner, id, elements, 1, &count) ==
            STATUS_BUFFER_TOO_SMALL && count == 0);
    check("adapter refuses overlapping channel allocation",
        LecSgSyncMapNoLaunch(&owner, &mdls[0], 128, &second) ==
            STATUS_DEVICE_BUSY && second == 0);

    initAdapterContext(&repeatContext, &otherAdapter, &otherDevice,
        repeatDescriptorTable, sizeof(repeatDescriptorTable), 0x50000);
    check("repeat-init owner starts with table-derived capacity",
        LecSgSyncOwnerInit(&repeatOwner, &repeatContext) == STATUS_SUCCESS &&
        repeatOwner.DescriptorSlotCapacity == 512);
    status = LecSgSyncMapNoLaunch(&repeatOwner, &mdls[0], 128, &savedToken);
    savedOutstanding = repeatOwner.Outstanding;
    savedMappings = repeatOwner.Mappings;
    check("repeated init with mapping fails without mutation",
        NT_SUCCESS(status) && savedToken != 0 &&
        LecSgSyncOwnerInit(&repeatOwner, &repeatContext) ==
            STATUS_DEVICE_BUSY &&
        repeatOwner.Outstanding == savedOutstanding &&
        repeatOwner.Mappings == savedMappings &&
        repeatOwner.Mappings->Token == savedToken &&
        repeatOwner.AdapterContext == &repeatContext &&
        repeatContext.SynchronousOwner == &repeatOwner);
    check("copy survives rejected repeated init",
        LecSgSyncCopySegments(
            &repeatOwner, savedToken, elements, 3, &count) ==
            STATUS_SUCCESS && count == 2);
    check("STOP survives rejected repeated init",
        LecSgSyncOwnerStop(&repeatOwner) == STATUS_DEVICE_BUSY);
    check("release drain and destroy survive rejected repeated init",
        LecSgSyncReleaseNoLaunch(&repeatOwner, savedToken) == STATUS_SUCCESS &&
        LecSgSyncOwnerDrainNoLaunch(&repeatOwner) == STATUS_SUCCESS &&
        LecSgSyncOwnerDestroy(&repeatOwner) == STATUS_SUCCESS &&
        repeatContext.SynchronousOwner == NULL);

    copyRace.Owner = &owner;
    copyRace.Token = id;
    copyRace.Errors = 0;
    worker = CreateThread(NULL, 0, concurrentCopy, &copyRace, 0, NULL);
    freesBefore = freeCalls;
    {
        LONG flushesBefore = flushCalls;
        check("first release flushes and unmaps exactly once",
            LecSgSyncReleaseNoLaunch(&owner, id) == STATUS_SUCCESS &&
            flushCalls == flushesBefore + 1 && freeCalls == freesBefore + 1);
    }
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    check("copy versus release cannot see freed mapping",
        copyRace.Errors == 0);
    check("sequential double release rejects stale token",
        LecSgSyncReleaseNoLaunch(&owner, id) == STATUS_INVALID_PARAMETER &&
        freeCalls == freesBefore + 1);
    check("arbitrary invalid token is rejected",
        LecSgSyncReleaseNoLaunch(&owner, 0xFEDCBA9876543210ULL) ==
            STATUS_INVALID_PARAMETER);

    status = LecSgSyncMapNoLaunch(&owner, &mdls[0], 128, &id);
    freesBefore = freeCalls;
    releaseA.Owner = releaseB.Owner = &owner;
    releaseA.Token = releaseB.Token = id;
    releaseA.Status = releaseB.Status = STATUS_INTERNAL_ERROR;
    worker = CreateThread(NULL, 0, concurrentRelease, &releaseA, 0, NULL);
    worker2 = CreateThread(NULL, 0, concurrentRelease, &releaseB, 0, NULL);
    WaitForSingleObject(worker, INFINITE);
    WaitForSingleObject(worker2, INFINITE);
    CloseHandle(worker);
    CloseHandle(worker2);
    check("concurrent double release has one winner",
        NT_SUCCESS(status) &&
        ((releaseA.Status == STATUS_SUCCESS &&
          releaseB.Status == STATUS_INVALID_PARAMETER) ||
         (releaseB.Status == STATUS_SUCCESS &&
          releaseA.Status == STATUS_INVALID_PARAMETER)) &&
        freeCalls == freesBefore + 1);

    failNextPoolAllocation = 1;
    status = LecSgSyncMapNoLaunch(&owner, &mdls[0], 128, &id);
    check("stage allocation failure drains reservation",
        status == STATUS_INSUFFICIENT_RESOURCES && id == 0 &&
        owner.Outstanding == 0 && device.References == 0);
    mode = MODE_INIT_FAILURE;
    status = LecSgSyncMapNoLaunch(&owner, &mdls[0], 128, &id);
    check("transfer-context failure drains references",
        status == STATUS_INSUFFICIENT_RESOURCES && id == 0 &&
        owner.Outstanding == 0 && device.References == 0);
    mode = MODE_GET_RESOURCE_FAILURE;
    status = LecSgSyncMapNoLaunch(&owner, &mdls[0], 128, &id);
    check("resource shortage never publishes a mapping",
        status == STATUS_INSUFFICIENT_RESOURCES && id == 0 &&
        owner.Outstanding == 0 && device.References == 0);
    mode = MODE_SUCCESS_WITH_NULL_LIST;
    freesBefore = freeCalls;
    status = LecSgSyncMapNoLaunch(&owner, &mdls[0], 128, &id);
    check("successful map with empty list is flushed and freed",
        status == STATUS_INVALID_BUFFER_SIZE && id == 0 &&
        freeCalls == freesBefore + 1 && owner.Outstanding == 0 &&
        device.References == 0);
    mode = MODE_NORMAL;

    mode = MODE_NULL_REGISTER_BASE;
    freesBefore = freeCalls;
    {
        LONG flushesBefore = flushCalls;
        status = LecSgSyncMapNoLaunch(&owner, mdls, 128, &id);
        check("successful channel with NULL handle freed without mapping or flush",
            status == STATUS_INVALID_DEVICE_STATE && id == 0 &&
            freeCalls == freesBefore + 1 && flushCalls == flushesBefore &&
            owner.Outstanding == 0 && device.References == 0);
    }
    mode = MODE_PARTIAL_MAPPING;
    freesBefore = freeCalls;
    {
        LONG flushesBefore = flushCalls;
        status = LecSgSyncMapNoLaunch(&owner, mdls, 128, &id);
        check("partial mapping is flushed only for returned extent and rejected",
            status == STATUS_INVALID_BUFFER_SIZE && id == 0 &&
            flushCalls == flushesBefore + 1 && lastFlushLength == 64 &&
            freeCalls == freesBefore + 1 && owner.Outstanding == 0);
    }
    mode = MODE_NORMAL;

    mdls[0].Size = 0x02000000U;
    mdls[0].Next = &mdls[1];
    mdls[1].Va = bytes;
    mdls[1].MdlFlags = MDL_PAGES_LOCKED;
    mdls[1].Size = 0x01000000U;
    sg.Elements[0].Length = 0x02000000U;
    sg.Elements[1].Length = 0x01000000U;
    status = LecSgSyncMapNoLaunch(&owner, mdls, 0x03000000U, &id);
    check("48-MiB two-MDL mapping", NT_SUCCESS(status) && id != 0);
    check("SG byte coverage across MDLs",
        LecSgSyncCopySegments(&owner, id, elements, 3, &count) ==
            STATUS_SUCCESS);
    (void)LecSgSyncReleaseNoLaunch(&owner, id);

    adapterContext.NumberOfMapRegisters = 1;
    requiredMapRegisters = 2;
    status = LecSgSyncMapNoLaunch(&owner, mdls, 0x03000000U, &id);
    check("map-register capacity rejects oversized MDL chain",
        status == STATUS_INSUFFICIENT_RESOURCES && id == 0 &&
        owner.Outstanding == 0);
    requiredMapRegisters = 1;
    adapterContext.NumberOfMapRegisters = 20000;

    mdls[1].Next = &mdls[0];
    status = LecSgSyncMapNoLaunch(&owner, mdls, 0x03000000U, &id);
    check("cyclic MDL chain rejected before DMA DDI",
        status == STATUS_INVALID_PARAMETER && id == 0);
    mdls[1].Next = NULL;

    sg.Elements[1].Length = 0x01000004U;
    freesBefore = freeCalls;
    status = LecSgSyncMapNoLaunch(&owner, mdls, 0x03000000U, &id);
    check("invalid SG byte coverage is freed before publication",
        status == STATUS_INVALID_BUFFER_SIZE && id == 0 &&
        freeCalls == freesBefore + 1 && owner.Outstanding == 0);
    sg.Elements[1].Length = 0x01000000U;
    sg.Elements[1].Address.QuadPart = 0x100000000ULL;
    freesBefore = freeCalls;
    status = LecSgSyncMapNoLaunch(&owner, mdls, 0x03000000U, &id);
    check("64-bit device address is freed before publication",
        status == STATUS_INVALID_BUFFER_SIZE && id == 0 &&
        freeCalls == freesBefore + 1);
    sg.Elements[1].Address.QuadPart = 0x20000;

    initAdapterContext(&capacityContext, &adapter, &device,
        capacityDescriptorTable, sizeof(capacityDescriptorTable), 0x60000);
    check("one-page owner derives exactly 512 descriptor slots",
        LecSgSyncOwnerInit(&capacityOwner, &capacityContext) ==
            STATUS_SUCCESS &&
        capacityOwner.DescriptorSlotCapacity == 512);
    mdls[0].Size = 511U * PAGE_SIZE;
    mdls[0].Next = NULL;
    sg.NumberOfElements = 1;
    sg.Elements[0].Address.QuadPart = 0x10000;
    sg.Elements[0].Length = 511U * PAGE_SIZE;
    status = LecSgSyncMapNoLaunch(
        &capacityOwner, mdls, 511U * PAGE_SIZE, &id);
    check("September terminal zero fits slot 511",
        NT_SUCCESS(status) && id != 0 &&
        LecSgSyncReleaseNoLaunch(&capacityOwner, id) == STATUS_SUCCESS);
    mdls[0].Size = 512U * PAGE_SIZE;
    sg.Elements[0].Length = 512U * PAGE_SIZE;
    status = LecSgSyncMapNoLaunch(&capacityOwner, mdls, 512U * PAGE_SIZE, &id);
    check("one-page table rejects data requiring a chain",
        status == STATUS_BUFFER_TOO_SMALL && id == 0);
    mdls[0].Size = 511U * PAGE_SIZE;
    sg.Elements[0].Length = 511U * PAGE_SIZE;
    (void)LecSgSyncOwnerStop(&capacityOwner);
    check("capacity failure leaves one-page owner destroyable",
        LecSgSyncOwnerDrainNoLaunch(&capacityOwner) == STATUS_SUCCESS &&
        LecSgSyncOwnerDestroy(&capacityOwner) == STATUS_SUCCESS);

    status = LecSgSyncMapNoLaunch(
        &owner, mdls, 511U * PAGE_SIZE, &id);
    check("larger backing accepts September terminal slot",
        NT_SUCCESS(status) && id != 0 &&
        LecSgSyncReleaseNoLaunch(&owner, id) == STATUS_SUCCESS);

    mdls[0].Size = 128;
    sg.NumberOfElements = 2;
    sg.Elements[0].Length = 64;
    sg.Elements[1].Address.QuadPart = 0x20000;
    sg.Elements[1].Length = 64;
    status = LecSgSyncMapNoLaunch(&owner, mdls, 128, &id);
    check("mapping prepared for release/submission race",
        NT_SUCCESS(status) && id != 0);
    mode = MODE_BLOCK_FREE;
    ResetEvent(freeEntered);
    ResetEvent(allowFree);
    releaseA.Owner = &owner;
    releaseA.Token = id;
    releaseA.Status = STATUS_INTERNAL_ERROR;
    worker = CreateThread(NULL, 0, concurrentRelease, &releaseA, 0, NULL);
    WaitForSingleObject(freeEntered, INFINITE);
    check("mapping submission stays blocked until release completes",
        LecSgSyncMapNoLaunch(&owner, mdls, 128, &second) ==
            STATUS_DEVICE_BUSY && second == 0);
    SetEvent(allowFree);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    mode = MODE_NORMAL;
    check("release/submission race drains exactly once",
        releaseA.Status == STATUS_SUCCESS && owner.Outstanding == 0);

    check("second adapter context has independent ownership",
        LecSgSyncOwnerInit(&otherOwner, &otherAdapterContext) ==
            STATUS_SUCCESS);
    status = LecSgSyncMapNoLaunch(&owner, mdls, 128, &id);
    check("first adapter can hold its own mapping",
        NT_SUCCESS(status) && id != 0);
    status = LecSgSyncMapNoLaunch(&otherOwner, mdls, 128, &otherId);
    check("distinct adapter can map concurrently",
        NT_SUCCESS(status) && otherId != 0 &&
        owner.Outstanding == 1 && otherOwner.Outstanding == 1);
    (void)LecSgSyncReleaseNoLaunch(&owner, id);
    (void)LecSgSyncReleaseNoLaunch(&otherOwner, otherId);
    check("each adapter mapping frees through its own adapter",
        mainFreeCalls > 0 && otherFreeCalls > 0 &&
        device.References == 0 && otherDevice.References == 0);
    (void)LecSgSyncOwnerStop(&otherOwner);
    check("independent owner destroys after STOP and drain",
        LecSgSyncOwnerDrainNoLaunch(&otherOwner) == STATUS_SUCCESS &&
        LecSgSyncOwnerDestroy(&otherOwner) == STATUS_SUCCESS &&
        otherAdapterContext.SynchronousOwner == NULL);

    initAdapterContext(&sameDeviceContext, &adapter, &device,
        sameDeviceDescriptorTable, sizeof(sameDeviceDescriptorTable),
        0x80000);
    check("separate context claim is only context-local",
        LecSgSyncOwnerInit(&sameDeviceOwner, &sameDeviceContext) ==
            STATUS_SUCCESS &&
        adapterContext.SynchronousOwner == &owner &&
        sameDeviceContext.SynchronousOwner == &sameDeviceOwner);
    status = LecSgSyncMapNoLaunch(&owner, mdls, 128, &id);
    status = NT_SUCCESS(status) ?
        LecSgSyncMapNoLaunch(&sameDeviceOwner, mdls, 128, &otherId) : status;
    check("same physical adapter contexts are not device-wide serialized",
        NT_SUCCESS(status) && id != 0 && otherId != 0 &&
        owner.Outstanding == 1 && sameDeviceOwner.Outstanding == 1);
    (void)LecSgSyncReleaseNoLaunch(&owner, id);
    (void)LecSgSyncReleaseNoLaunch(&sameDeviceOwner, otherId);
    (void)LecSgSyncOwnerStop(&sameDeviceOwner);
    check("context-local scope remains explicitly drainable",
        LecSgSyncOwnerDrainNoLaunch(&sameDeviceOwner) == STATUS_SUCCESS &&
        LecSgSyncOwnerDestroy(&sameDeviceOwner) == STATUS_SUCCESS);

    initAdapterContext(&initRaceContext, &otherAdapter, &otherDevice,
        initRaceDescriptorTable, sizeof(initRaceDescriptorTable), 0x90000);
    initA.Owner = initB.Owner = &initRaceOwner;
    initA.Context = initB.Context = &initRaceContext;
    initA.Status = initB.Status = STATUS_INTERNAL_ERROR;
    worker = CreateThread(NULL, 0, concurrentInit, &initA, 0, NULL);
    worker2 = CreateThread(NULL, 0, concurrentInit, &initB, 0, NULL);
    WaitForSingleObject(worker, INFINITE);
    WaitForSingleObject(worker2, INFINITE);
    CloseHandle(worker);
    CloseHandle(worker2);
    check("concurrent owner initialization has exactly one winner",
        ((initA.Status == STATUS_SUCCESS &&
          initB.Status == STATUS_DEVICE_BUSY) ||
         (initB.Status == STATUS_SUCCESS &&
          initA.Status == STATUS_DEVICE_BUSY)) &&
        initRaceOwner.State == LecSgSyncOwnerActive &&
        initRaceContext.SynchronousOwner == &initRaceOwner);
    (void)LecSgSyncOwnerStop(&initRaceOwner);
    check("concurrently initialized owner remains destroyable",
        LecSgSyncOwnerDrainNoLaunch(&initRaceOwner) == STATUS_SUCCESS &&
        LecSgSyncOwnerDestroy(&initRaceOwner) == STATUS_SUCCESS);

    initAdapterContext(&initBlockContext, &otherAdapter, &otherDevice,
        initBlockDescriptorTable, sizeof(initBlockDescriptorTable), 0xA0000);
    blockedInit.Owner = &initBlockOwner;
    blockedInit.Context = &initBlockContext;
    blockedInit.Status = STATUS_INTERNAL_ERROR;
    KeAcquireSpinLock(&initBlockContext.Lock, &heldIrql);
    worker = CreateThread(NULL, 0, concurrentInit, &blockedInit, 0, NULL);
    check("owner exposes a stable initializing state",
        waitForOwnerState(
            &initBlockOwner, LecSgSyncOwnerInitializing));
    check("STOP map and destroy safely reject concurrent initialization",
        LecSgSyncOwnerStop(&initBlockOwner) == STATUS_DEVICE_BUSY &&
        LecSgSyncMapNoLaunch(
            &initBlockOwner, mdls, 128, &second) == STATUS_DEVICE_BUSY &&
        second == 0 &&
        LecSgSyncOwnerDestroy(&initBlockOwner) == STATUS_DEVICE_BUSY);
    KeReleaseSpinLock(&initBlockContext.Lock, heldIrql);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    check("blocked initialization completes without lost ownership",
        blockedInit.Status == STATUS_SUCCESS &&
        initBlockOwner.State == LecSgSyncOwnerActive &&
        initBlockContext.SynchronousOwner == &initBlockOwner);

    check("blocked-destroy owner enters STOP cleanly",
        LecSgSyncOwnerStop(&initBlockOwner) == STATUS_SUCCESS);
    blockedDestroy.Owner = &initBlockOwner;
    blockedDestroy.Status = STATUS_INTERNAL_ERROR;
    KeAcquireSpinLock(&initBlockContext.Lock, &heldIrql);
    worker = CreateThread(
        NULL, 0, concurrentDestroy, &blockedDestroy, 0, NULL);
    check("owner exposes a stable destroying state",
        waitForOwnerState(&initBlockOwner, LecSgSyncOwnerDestroying));
    check("APIs safely reject concurrent owner destruction",
        LecSgSyncOwnerStop(&initBlockOwner) == STATUS_DEVICE_BUSY &&
        LecSgSyncMapNoLaunch(
            &initBlockOwner, mdls, 128, &second) == STATUS_DEVICE_BUSY &&
        LecSgSyncCopySegments(
            &initBlockOwner, 1, elements, 3, &count) ==
                STATUS_INVALID_PARAMETER &&
        LecSgSyncReleaseNoLaunch(&initBlockOwner, 1) ==
            STATUS_INVALID_PARAMETER);
    KeReleaseSpinLock(&initBlockContext.Lock, heldIrql);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    check("blocked destruction relinquishes the claim once",
        blockedDestroy.Status == STATUS_SUCCESS &&
        initBlockOwner.State == LecSgSyncOwnerDestroyed &&
        initBlockContext.SynchronousOwner == NULL);

    memset(&drainAdapter, 0, sizeof(drainAdapter));
    memset(&drainDevice, 0, sizeof(drainDevice));
    initOperations(&drainOps);
    drainAdapter.DmaOperations = &drainOps;
    initAdapterContext(&drainContext, &drainAdapter, &drainDevice,
        drainDescriptorTable, sizeof(drainDescriptorTable), 0x70000);
    check("teardown owner initializes",
        LecSgSyncOwnerInit(&drainOwner, &drainContext) ==
            STATUS_SUCCESS);
    status = LecSgSyncMapNoLaunch(&drainOwner, mdls, 128, &id);
    check("destroy refuses a live mapping",
        NT_SUCCESS(status) &&
        LecSgSyncOwnerDestroy(&drainOwner) == STATUS_DEVICE_BUSY);
    check("STOP reports outstanding no-launch resource",
        LecSgSyncOwnerStop(&drainOwner) == STATUS_DEVICE_BUSY);
    check("PnP drain releases published no-launch mapping",
        LecSgSyncOwnerDrainNoLaunch(&drainOwner) == STATUS_SUCCESS &&
        LecSgSyncOwnerCanTeardown(&drainOwner) &&
        drainDevice.References == 0);
    drainContext.SynchronousOwner = &rejectedOwner;
    check("failed central release restores stopping owner state",
        LecSgSyncOwnerDestroy(&drainOwner) == STATUS_INVALID_PARAMETER &&
        drainOwner.State == LecSgSyncOwnerStopping &&
        drainOwner.AdapterContext == &drainContext);
    drainContext.SynchronousOwner = &drainOwner;
    check("destroy relinquishes central adapter claim",
        LecSgSyncOwnerDestroy(&drainOwner) == STATUS_SUCCESS &&
        drainContext.SynchronousOwner == NULL);

    mode = MODE_BLOCK_GET;
    ResetEvent(getEntered);
    ResetEvent(allowGet);
    mapRace.Owner = &owner;
    mapRace.Mdl = mdls;
    mapRace.Length = 128;
    mapRace.Token = 0;
    mapRace.Status = STATUS_INTERNAL_ERROR;
    worker = CreateThread(NULL, 0, concurrentMap, &mapRace, 0, NULL);
    WaitForSingleObject(getEntered, INFINITE);
    check("concurrent STOP observes in-flight GetEx allocation",
        LecSgSyncOwnerStop(&owner) == STATUS_DEVICE_BUSY &&
        !LecSgSyncOwnerCanTeardown(&owner));
    SetEvent(allowGet);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    mode = MODE_NORMAL;
    check("STOP race auto-releases never-launched mapping",
        mapRace.Status == STATUS_DELETE_PENDING && mapRace.Token == 0 &&
        owner.Outstanding == 0 && device.References == 0 &&
        LecSgSyncOwnerCanTeardown(&owner));
    check("STOP permanently closes new submissions",
        LecSgSyncMapNoLaunch(&owner, mdls, 128, &second) ==
            STATUS_DEVICE_BUSY && second == 0);
    check("drain is idempotent after STOP",
        LecSgSyncOwnerDrainNoLaunch(&owner) == STATUS_SUCCESS);
    check("owner destroy relinquishes adapter exactly once",
        LecSgSyncOwnerDestroy(&owner) == STATUS_SUCCESS &&
        adapterContext.SynchronousOwner == NULL &&
        LecSgSyncOwnerDestroy(&owner) == STATUS_INVALID_PARAMETER);
    check("all stage allocations and PDO references are balanced",
        poolOutstanding == 0 && device.References == 0 &&
        otherDevice.References == 0 && drainDevice.References == 0);
    check("all DDI calls used the required synchronous contract",
        badDdiArguments == 0);

    /* Explicit retirement permission is separate from completion observation.
     * These fake DDIs do not assert any real WR6k hardware-idle property.
     */
    {
        LECS65_SG_SYNC_OWNER qualifiedOwner;
        LECS65_DMA_ADAPTER_CONTEXT qualifiedContext;
        LONG oldFrees, oldFlushes;
        LecSgSyncOwnerConstruct(&qualifiedOwner);
        initAdapterContext(&qualifiedContext, &adapter, &device,
            drainDescriptorTable, sizeof(drainDescriptorTable), 0x70000);
        check("retirement-test owner initializes",
            LecSgSyncOwnerInit(&qualifiedOwner, &qualifiedContext) == STATUS_SUCCESS);
        status = LecSgSyncMapNoLaunch(&qualifiedOwner, mdls, 128, &id);
        oldFrees = freeCalls;
        oldFlushes = flushCalls;
        check("possible launch prevents no-launch release",
            NT_SUCCESS(status) && LecSgSyncMarkPossibleGo(&qualifiedOwner, id) == STATUS_SUCCESS &&
            LecSgSyncReleaseNoLaunch(&qualifiedOwner, id) == STATUS_INVALID_DEVICE_STATE &&
            freeCalls == oldFrees && flushCalls == oldFlushes);
        check("completion observation alone does not permit release",
            LecSgSyncObserveCompletion(&qualifiedOwner, id) == STATUS_SUCCESS &&
            LecSgSyncReleaseCompleted(&qualifiedOwner, id, FALSE) == STATUS_INVALID_DEVICE_STATE &&
            freeCalls == oldFrees && flushCalls == oldFlushes);
        check("qualified fake completion flushes before release",
            LecSgSyncReleaseCompleted(&qualifiedOwner, id, TRUE) == STATUS_SUCCESS &&
            freeCalls == oldFrees + 1 && flushCalls == oldFlushes + 1 &&
            lastFlushLength == 128 && qualifiedOwner.Outstanding == 0);
        check("mapping can be acquired again after qualified retirement",
            LecSgSyncMapNoLaunch(&qualifiedOwner, mdls, 128, &id) == STATUS_SUCCESS);
        mode = MODE_FLUSH_FAILURE;
        oldFrees = freeCalls;
        oldFlushes = flushCalls;
        check("failed flush retains mapping and prevents new admission",
            LecSgSyncReleaseNoLaunch(&qualifiedOwner, id) == STATUS_INTERNAL_ERROR &&
            freeCalls == oldFrees && flushCalls == oldFlushes + 1 &&
            qualifiedOwner.State == LecSgSyncOwnerQuarantined &&
            qualifiedOwner.Outstanding == 1 && qualifiedContext.Quarantined &&
            LecSgSyncMapNoLaunch(&qualifiedOwner, mdls, 128, &second) == STATUS_DEVICE_BUSY);
        mode = MODE_NORMAL;
    }

    {
        /* Invalid HAL-returned lengths do not authorize a bogus flush. */
        static LECS65_SG_SYNC_OWNER invalidOwners[2];
        static LECS65_DMA_ADAPTER_CONTEXT invalidContexts[2];
        static DMA_ADAPTER invalidAdapters[2];
        static DMA_OPERATIONS invalidOps[2];
        static FAKE_DEVICE invalidDevices[2];
        unsigned bad;
        for (bad = 0; bad < 2; ++bad) {
            LONG oldFrees = freeCalls;
            LONG oldFlushes = flushCalls;
            initOperations(&invalidOps[bad]);
            invalidAdapters[bad].DmaOperations = &invalidOps[bad];
            initAdapterContext(&invalidContexts[bad], &invalidAdapters[bad],
                &invalidDevices[bad], drainDescriptorTable, sizeof(drainDescriptorTable), 0x70000);
            LecSgSyncOwnerConstruct(&invalidOwners[bad]);
            check("malformed-length owner initializes",
                LecSgSyncOwnerInit(&invalidOwners[bad], &invalidContexts[bad]) == STATUS_SUCCESS);
            mode = bad == 0 ? MODE_ZERO_MAPPED_LENGTH : MODE_OVERREPORTED_LENGTH;
            status = LecSgSyncMapNoLaunch(&invalidOwners[bad], mdls, 128, &id);
            check(bad == 0 ? "zero successful extent retained without flush" :
                "overreported successful extent retained without flush",
                status == STATUS_DEVICE_BUSY && id == 0 &&
                invalidOwners[bad].State == LecSgSyncOwnerQuarantined &&
                invalidOwners[bad].Outstanding == 1 && invalidContexts[bad].Quarantined &&
                invalidDevices[bad].References == 1 &&
                freeCalls == oldFrees && flushCalls == oldFlushes);
        }
        mode = MODE_NORMAL;
    }
    CloseHandle(getEntered);
    CloseHandle(allowGet);
    CloseHandle(freeEntered);
    CloseHandle(allowFree);
    CloseHandle(commonEntered);
    CloseHandle(allowCommon);
    printf("SG SYNC V3: %u/%u passed; %u failed.\n", passed, passed + failed, failed);
    return failed ? 1 : 0;
}

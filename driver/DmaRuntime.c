#if defined(LECS65_SG_HOST_TEST)
#include "../tests/dry/dma-runtime-mock.h"
#else
#include "LecS65Drv.h"
#endif
#include "DmaAdapterStage.h"
#include "DmaLayout.h"
#include "DmaPool.h"

/*
 * One device-owned adapter, descriptor table and common-buffer pool.
 * The board only ever receives addresses of driver-owned memory. Caller pages
 * are copied before GO and after qualified completion.
 * The existing TransferMutex serializes prepare/launch/finish. START/STOP
 * publish or withdraw the runtime only after synchronous IOCTL rundown.
 * No acquisition register sequence is implemented in this module.
 */
typedef struct _LECS65_DMA_RUNTIME {
    PLECS65_DMA_ADAPTER_CONTEXT Adapter;
    PLECS65_DMA_POOL Pool;
    PLECS65_TRANSFER Transfer;
    ULONGLONG Token;
    ULONGLONG NextToken;
    BOOLEAN PossibleGo;
    LECS65_DMA_MAPPED_SEGMENT Segments[LECS65_DMA_POOL_MAX_BLOCKS];
} LECS65_DMA_RUNTIME, *PLECS65_DMA_RUNTIME;

/* Retention is intentionally terminal within this loaded image. Rebinding
 * after uncertain activity is not a recovery protocol. */
static volatile LONG g_DmaQuarantined;
static const BOOLEAN g_NormalRetirementEnabled =
    (BOOLEAN)(LECS65_ENABLE_OEM100_NORMAL_RETIREMENT != 0);

/*
 * The board may still write. Keep pool, table and adapter forever and admit
 * no further DMA. The transfer and its caller pages were never visible to the
 * board, so their owner may release them normally.
 */
static VOID
LecDmaRetainRuntime(PLECS65_DEVICE_EXTENSION DevExt,
                    PLECS65_DMA_RUNTIME Runtime)
{
    InterlockedExchange(&g_DmaQuarantined, 1);
    InterlockedExchange(&DevExt->DmaUnknownActive, 1);
    LecDmaQuarantineAdapterContext(Runtime->Adapter);
    Runtime->Transfer = NULL;
    LecTrace("DMA32: uncertain DMA, pool retained; admission closed\n");
}

NTSTATUS
LecDmaRuntimeStart(PLECS65_DEVICE_EXTENSION DevExt)
{
    PLECS65_DMA_RUNTIME runtime;
    NTSTATUS status;

    if (DevExt->DmaRuntime != NULL || DevExt->DmaUnknownActive ||
        InterlockedCompareExchange(&g_DmaQuarantined, 0, 0) != 0) {
        return STATUS_DEVICE_NOT_READY;
    }
    runtime = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*runtime), LECS65_TAG);
    if (runtime == NULL) return STATUS_INSUFFICIENT_RESOURCES;
    RtlZeroMemory(runtime, sizeof(*runtime));
    status = LecDmaCreateAdapterContext(DevExt->PhysicalDeviceObject,
        LECS65_DMA_MAX_TRANSFER_BYTES, &runtime->Adapter);
    if (!NT_SUCCESS(status)) goto Fail;
    status = LecDmaAllocateCommonTable(runtime->Adapter, LECS65_DMA_TABLE_BYTES);
    if (!NT_SUCCESS(status)) goto Fail;
    status = LecDmaPoolCreate(runtime->Adapter, LECS65_DMA_POOL_MAX_BLOCKS,
        &runtime->Pool);
    if (!NT_SUCCESS(status)) goto Fail;
    LecDmaCompletionInitialize(&DevExt->DmaCompletion);
    DevExt->DmaRuntime = runtime;
    LecTrace("DMA32: v3 adapter capacity=%lu table bytes=%lu\n",
        runtime->Adapter->NumberOfMapRegisters, runtime->Adapter->TableLength);
    LecTrace("DMA-POOL ready blocks=%lu of %lu bytes=%lu\n",
        runtime->Pool->BlockCount, LECS65_DMA_POOL_MAX_BLOCKS,
        runtime->Pool->Bytes);
    return STATUS_SUCCESS;
Fail:
    LecTrace("DMA32: runtime start failed 0x%08X\n", status);
    /* Unpublished, never launched, no concurrent owner initialization. */
    LecDmaPoolFree(runtime->Pool);
    (void)LecDmaReleaseAdapterContext(runtime->Adapter, TRUE);
    ExFreePoolWithTag(runtime, LECS65_TAG);
    return status;
}

VOID
LecDmaRuntimeStop(PLECS65_DEVICE_EXTENSION DevExt)
{
    PLECS65_DMA_RUNTIME runtime;
    KeWaitForSingleObject(&DevExt->TransferMutex, Executive, KernelMode, FALSE, NULL);
    runtime = DevExt->DmaRuntime;
    if (runtime == NULL) goto Exit;
    if (DevExt->DmaUnknownActive || runtime->Transfer != NULL ||
        runtime->Token != 0 || runtime->PossibleGo) {
        LecDmaRetainRuntime(DevExt, runtime);
        goto Exit;
    }
    /* All admitted transfers were retired under the selected normal
     * compatibility contract, or the board never received an address. */
    LecDmaPoolFree(runtime->Pool);
    runtime->Pool = NULL;
    if (!NT_SUCCESS(LecDmaReleaseAdapterContext(runtime->Adapter, TRUE))) {
        LecDmaRetainRuntime(DevExt, runtime);
        goto Exit;
    }
    ExFreePoolWithTag(runtime, LECS65_TAG);
    DevExt->DmaRuntime = NULL;
Exit:
    KeReleaseMutex(&DevExt->TransferMutex, FALSE);
}

/* PnP surprise notification is serialized with START/STOP publication.
 * Request quarantine before draining IOCTLs. Do not touch Transfer here: its
 * owner still holds TransferMutex. */
VOID
LecDmaRuntimeSurprise(PLECS65_DEVICE_EXTENSION DevExt)
{
    PLECS65_DMA_RUNTIME runtime = DevExt->DmaRuntime;
    InterlockedExchange(&DevExt->DmaHardwareUnavailable, 1);
    if (runtime != NULL) {
        InterlockedExchange(&g_DmaQuarantined, 1);
        InterlockedExchange(&DevExt->DmaUnknownActive, 1);
        LecDmaQuarantineAdapterContext(runtime->Adapter);
        LecTrace("DMA32: surprise quarantine\n");
    }
}

/* Copies the complete data extent between the pinned caller MDLs and the
 * pool. The system mapping made here lives until the pages are unlocked, so
 * the copy after completion cannot fail for lack of address space. */
static NTSTATUS
LecDmaCopyTransfer(PLECS65_DMA_RUNTIME Runtime, PLECS65_TRANSFER Transfer,
    BOOLEAN ToPool)
{
    PMDL mdl;
    ULONG offset = 0;
    NTSTATUS status;

    for (mdl = Transfer->SourceMdlChain;
         mdl != NULL && offset < Transfer->DataBytes; mdl = mdl->Next) {
        ULONG length = MmGetMdlByteCount(mdl);
        PVOID address;
        if (length > Transfer->DataBytes - offset) {
            length = Transfer->DataBytes - offset;
        }
        address = MmGetSystemAddressForMdlSafe(mdl,
            NormalPagePriority | MdlMappingNoExecute);
        if (address == NULL) return STATUS_INSUFFICIENT_RESOURCES;
        status = LecDmaPoolCopy(Runtime->Pool, offset, address, length, ToPool);
        if (!NT_SUCCESS(status)) return status;
        offset += length;
    }
    return offset == Transfer->DataBytes ?
        STATUS_SUCCESS : STATUS_INVALID_BUFFER_SIZE;
}

NTSTATUS
LecDmaPrepareTransfer(PLECS65_DEVICE_EXTENSION DevExt, PLECS65_TRANSFER Transfer)
{
    PLECS65_DMA_RUNTIME runtime = DevExt->DmaRuntime;
    NTSTATUS status;
    ULONG count = 0;
    uint32_t used = 0;
    LECS65_DMA_LAYOUT_RESULT result = LecDmaLayoutInvalid;

    /* The owner must explicitly accept the device-specific normal retirement
     * premise before a functional candidate is built. No PFN fallback. */
    if (!g_NormalRetirementEnabled) return STATUS_NOT_SUPPORTED;
    if (runtime == NULL || runtime->Transfer != NULL || runtime->Token != 0 ||
        DevExt->DmaUnknownActive || DevExt->DmaHardwareUnavailable ||
        !DevExt->InterruptConnected) {
        return STATUS_DEVICE_NOT_READY;
    }

    status = LecDmaPoolDescribe(runtime->Pool, Transfer->DataBytes,
        runtime->Segments, LECS65_DMA_POOL_MAX_BLOCKS, &count);
    if (NT_SUCCESS(status)) {
        RtlZeroMemory(runtime->Adapter->TableVirtual, runtime->Adapter->TableLength);
        result = LecDmaEncodeMappedSegments(
            (LECS65_DMA_LAYOUT_ENTRY*)runtime->Adapter->TableVirtual,
            runtime->Adapter->TableLength,
            (uint64_t)runtime->Adapter->TableLogical.QuadPart,
            runtime->Segments, count, Transfer->DataBytes, &used);
        if (result != LecDmaLayoutOk) {
            status = result == LecDmaLayoutCapacity ?
                STATUS_BUFFER_TOO_SMALL : STATUS_INVALID_BUFFER_SIZE;
        }
    }
    /* Words the board does not write keep the caller's own content, exactly as
     * with DMA into the caller pages. No data of an earlier transfer leaks. */
    if (NT_SUCCESS(status)) status = LecDmaCopyTransfer(runtime, Transfer, TRUE);
    if (!NT_SUCCESS(status) || Transfer->DataBytes >= 0x00300000UL) {
        LecTrace("DMA-POOL prepare handle=%lu bytes=%lu pool=%lu blocks=%lu slots=%lu status=0x%08X\n",
            Transfer->Token, Transfer->DataBytes, runtime->Pool->Bytes, count,
            (ULONG)used, status);
    }
    if (!NT_SUCCESS(status)) return status;

    runtime->Token = ++runtime->NextToken; /* 64 bit, never reused */
    runtime->Transfer = Transfer;
    /* Historical internal name; the value is now a device-logical address. */
    Transfer->DescriptorTablePhysical = (ULONG)runtime->Adapter->TableLogical.QuadPart;
    KeMemoryBarrier();
    return STATUS_SUCCESS;
}

NTSTATUS
LecDmaSelectTransfer(PLECS65_DEVICE_EXTENSION DevExt, PLECS65_TRANSFER Transfer)
{
    PLECS65_DMA_RUNTIME runtime = DevExt->DmaRuntime;
    KIRQL irql;
    NTSTATUS status = STATUS_DEVICE_NOT_READY;
    if (runtime == NULL || runtime->Transfer != Transfer || runtime->Token == 0) {
        return STATUS_INVALID_DEVICE_STATE;
    }
    KeAcquireSpinLock(&DevExt->DmaCompletionLock, &irql);
    if (DevExt->CurrentTransfer == NULL && !DevExt->DmaHardwareUnavailable &&
        LecDmaCompletionPrepare(&DevExt->DmaCompletion, runtime->Token) &&
        LecDmaCompletionArm(&DevExt->DmaCompletion, runtime->Token)) {
        DevExt->CurrentTransfer = Transfer;
        DevExt->DmaActiveGeneration = (LONG64)runtime->Token;
        status = STATUS_SUCCESS;
    }
    KeReleaseSpinLock(&DevExt->DmaCompletionLock, irql);
    return status;
}

VOID
LecDmaDeselectTransfer(PLECS65_DEVICE_EXTENSION DevExt, PLECS65_TRANSFER Transfer)
{
    KIRQL irql;
    KeAcquireSpinLock(&DevExt->DmaCompletionLock, &irql);
    if (DevExt->CurrentTransfer == Transfer) {
        DevExt->CurrentTransfer = NULL;
        DevExt->DmaActiveGeneration = 0;
    }
    KeReleaseSpinLock(&DevExt->DmaCompletionLock, irql);
}

typedef struct _LECS65_DMA_STALE_CONTEXT {
    volatile ULONG* InterruptStatus;
    volatile ULONG* CompletionControl;
    ULONG Before;
    ULONG After;
} LECS65_DMA_STALE_CONTEXT;

static BOOLEAN
LecDmaAcknowledgeStale(PVOID Context)
{
    LECS65_DMA_STALE_CONTEXT* stale = Context;
    stale->Before = stale->After = READ_REGISTER_ULONG(stale->InterruptStatus);
    if ((stale->Before & 1UL) != 0) {
        /* The two writes of the ISR for this source, limited to bit 0. */
        WRITE_REGISTER_ULONG(stale->CompletionControl, 0UL);
        WRITE_REGISTER_ULONG(stale->InterruptStatus, 1UL);
        stale->After = READ_REGISTER_ULONG(stale->InterruptStatus);
    }
    return (stale->After & 1UL) == 0;
}

/* Call after preparation, before selection and before INTEN bit 0 is enabled.
 * No transfer is outstanding then: an unfinished one keeps the device in
 * quarantine. A completion bit that is already latched belongs to nobody. If it
 * stayed, enabling the source would raise an interrupt before GO and quarantine
 * a transfer that never started. A bit that cannot be cleared fails the request
 * before GO, without quarantine. */
NTSTATUS
LecDmaClearStaleCompletion(PLECS65_DEVICE_EXTENSION DevExt,
    volatile ULONG* InterruptStatus, volatile ULONG* CompletionControl)
{
    LECS65_DMA_STALE_CONTEXT stale;
    BOOLEAN clear;
    if (DevExt->InterruptObject == NULL || DevExt->CurrentTransfer != NULL ||
        DevExt->DmaHardwareUnavailable || DevExt->DmaUnknownActive) {
        return STATUS_DEVICE_NOT_READY;
    }
    stale.InterruptStatus = InterruptStatus;
    stale.CompletionControl = CompletionControl;
    stale.Before = stale.After = 0;
    clear = KeSynchronizeExecution(DevExt->InterruptObject,
        LecDmaAcknowledgeStale, &stale);
    if ((stale.Before & 1UL) != 0) {
        LecTrace("DMA-POOL stale completion before GO INTST=0x%08X after=0x%08X cleared=%u\n",
            stale.Before, stale.After, (ULONG)clear);
    }
    return clear ? STATUS_SUCCESS : STATUS_DEVICE_BUSY;
}

typedef struct _LECS65_DMA_GO_CONTEXT {
    PLECS65_DEVICE_EXTENSION DevExt;
    ULONGLONG Generation;
    volatile ULONG* CompletionControl;
    volatile ULONG* GoRegister;
    ULONG GoValue;
} LECS65_DMA_GO_CONTEXT;

static BOOLEAN
LecDmaCommitGo(PVOID Context)
{
    LECS65_DMA_GO_CONTEXT* go = Context;
    if (go->DevExt->DmaHardwareUnavailable || go->DevExt->DmaUnknownActive ||
        !LecDmaCompletionIsArmed(&go->DevExt->DmaCompletion, go->Generation)) {
        return FALSE;
    }
    /* Exactly the two September writes, serialized with the physical ISR. */
    WRITE_REGISTER_ULONG(go->CompletionControl, 1UL);
    WRITE_REGISTER_ULONG(go->GoRegister, go->GoValue);
    return LecDmaCompletionPublishDeviceActive(
        &go->DevExt->DmaCompletion, go->Generation);
}

NTSTATUS
LecDmaLaunchTransfer(PLECS65_DEVICE_EXTENSION DevExt,
    volatile ULONG* CompletionControl, volatile ULONG* GoRegister, ULONG GoValue)
{
    PLECS65_DMA_RUNTIME runtime = DevExt->DmaRuntime;
    LECS65_DMA_GO_CONTEXT go;
    if (runtime == NULL || runtime->Token == 0 || runtime->PossibleGo ||
        DevExt->InterruptObject == NULL ||
        DevExt->DmaHardwareUnavailable || DevExt->DmaUnknownActive) {
        return STATUS_DEVICE_NOT_READY;
    }
    runtime->PossibleGo = TRUE;
    go.DevExt = DevExt;
    go.Generation = runtime->Token;
    go.CompletionControl = CompletionControl;
    go.GoRegister = GoRegister;
    go.GoValue = GoValue;
    /* Failed commit after marking possible GO is conservatively retained. */
    return KeSynchronizeExecution(DevExt->InterruptObject, LecDmaCommitGo, &go) ?
        STATUS_SUCCESS : STATUS_IO_DEVICE_ERROR;
}

NTSTATUS
LecDmaFinishTransfer(PLECS65_DEVICE_EXTENSION DevExt,
    PLECS65_TRANSFER Transfer, NTSTATUS OperationStatus)
{
    PLECS65_DMA_RUNTIME runtime = DevExt->DmaRuntime;
    LECS65_DMA_COMPLETION_PHASE phase;
    if (runtime == NULL || runtime->Transfer != Transfer || runtime->Token == 0) {
        return OperationStatus;
    }
    phase = LecDmaCompletionReadPhase(&DevExt->DmaCompletion);
    if (OperationStatus != STATUS_SUCCESS || Transfer->DataBytes >= 0x00300000UL) {
        LecTrace("DMA-POOL finish handle=%lu generation=%I64u bytes=%lu phase=%u possibleGo=%u operation=0x%08X\n",
            Transfer->Token, runtime->Token, Transfer->DataBytes, (ULONG)phase,
            (ULONG)runtime->PossibleGo, OperationStatus);
    }
    Transfer->DescriptorTablePhysical = 0;
    if (DevExt->DmaHardwareUnavailable || DevExt->DmaUnknownActive ||
        phase == LecDmaCompletionUnknownActive ||
        phase == LecDmaCompletionQuarantined) {
        LecDmaRetainRuntime(DevExt, runtime);
        return NT_SUCCESS(OperationStatus) ? STATUS_IO_DEVICE_ERROR : OperationStatus;
    }
    if (runtime->PossibleGo) {
        /* A matching physical ISR/DPC, exact successful wait and cleanup
         * qualify only the historical NORMAL completion premise. This is not
         * an independent board-idle or abort proof. */
        if (!g_NormalRetirementEnabled ||
            LecDmaCompletionFinishCleanup(&DevExt->DmaCompletion, runtime->Token,
                OperationStatus == STATUS_SUCCESS, OperationStatus == STATUS_SUCCESS)) {
            LecDmaRetainRuntime(DevExt, runtime);
            return NT_SUCCESS(OperationStatus) ? STATUS_IO_DEVICE_ERROR : OperationStatus;
        }
        KeMemoryBarrier();
        OperationStatus = LecDmaCopyTransfer(runtime, Transfer, FALSE);
    } else if (phase == LecDmaCompletionArming &&
        !LecDmaCompletionCancelArm(&DevExt->DmaCompletion, runtime->Token)) {
        LecDmaRetainRuntime(DevExt, runtime);
        return STATUS_IO_DEVICE_ERROR;
    }
    runtime->Token = 0;
    runtime->Transfer = NULL;
    runtime->PossibleGo = FALSE;
    return OperationStatus;
}

#include "LecS65Drv.h"
#include "DmaAdapterStage.h"
#include "DmaSyncStage.h"
#include "DmaPool.h"

/*
 * One device-owned adapter, common table and synchronous mapping owner.
 * The existing TransferMutex serializes prepare/launch/finish. START/STOP
 * publish or withdraw the runtime only after synchronous IOCTL rundown.
 * No acquisition register sequence is implemented in this module.
 */
typedef struct _LECS65_DMA_RUNTIME {
    PLECS65_DMA_ADAPTER_CONTEXT Adapter;
    LECS65_SG_SYNC_OWNER Owner;
    PSCATTER_GATHER_ELEMENT Elements;
    LECS65_DMA_MAPPED_SEGMENT* Segments;
    ULONG Capacity;
    PLECS65_TRANSFER Transfer;
    ULONGLONG Token;
    BOOLEAN PossibleGo;
} LECS65_DMA_RUNTIME, *PLECS65_DMA_RUNTIME;

/* Retention is intentionally terminal within this loaded image. Rebinding
 * after uncertain activity is not a recovery protocol. */
static volatile LONG g_DmaQuarantined;
static const BOOLEAN g_NormalRetirementEnabled =
    (BOOLEAN)(LECS65_ENABLE_OEM100_NORMAL_RETIREMENT != 0);

static VOID
LecDmaRetainRuntime(PLECS65_DEVICE_EXTENSION DevExt,
                    PLECS65_DMA_RUNTIME Runtime)
{
    if (Runtime->Transfer != NULL) {
        Runtime->Transfer->DmaUnsafeToFree = TRUE;
    }
    InterlockedExchange(&g_DmaQuarantined, 1);
    InterlockedExchange(&DevExt->DmaUnknownActive, 1);
    (void)LecSgSyncOwnerQuarantine(&Runtime->Owner, NULL);
    LecDmaQuarantineAdapterContext(Runtime->Adapter);
    LecTrace("DMA32: uncertain mapping retained; admission closed\n");
}

/* Measurement only: how much common-buffer memory does the HAL grant at START
 * while the descriptor table exists? Nothing is handed to the board. */
static VOID
LecDmaMeasurePool(PLECS65_DMA_ADAPTER_CONTEXT Adapter)
{
    PLECS65_DMA_POOL pool;
    LARGE_INTEGER begin, end, frequency;
    ULONGLONG lowest = (ULONGLONG)-1, highest = 0;
    NTSTATUS status;
    ULONG i;

    begin = KeQueryPerformanceCounter(&frequency);
    status = LecDmaPoolCreate(Adapter, LECS65_DMA_POOL_MAX_BLOCKS, &pool);
    end = KeQueryPerformanceCounter(NULL);
    if (!NT_SUCCESS(status)) {
        LecTrace("DMA-POOL measure status=0x%08X\n", status);
        return;
    }
    for (i = 0; i < pool->BlockCount; ++i) {
        ULONGLONG address = (ULONGLONG)pool->Blocks[i].Logical.QuadPart;
        if (address < lowest) lowest = address;
        if (address > highest) highest = address;
    }
    LecTrace("DMA-POOL measure blocks=%lu of %lu bytes=%lu lowest=0x%I64X highest=0x%I64X us=%I64u\n",
        pool->BlockCount, LECS65_DMA_POOL_MAX_BLOCKS, pool->Bytes, lowest, highest,
        (ULONGLONG)((end.QuadPart - begin.QuadPart) * 1000000LL / frequency.QuadPart));
    LecDmaPoolFree(pool);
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
    runtime->Capacity = LECS65_DMA_TABLE_BYTES / sizeof(LECS65_DMA_LAYOUT_ENTRY);
    runtime->Elements = ExAllocatePool2(POOL_FLAG_NON_PAGED,
        (SIZE_T)runtime->Capacity * sizeof(*runtime->Elements), LECS65_TAG);
    runtime->Segments = ExAllocatePool2(POOL_FLAG_NON_PAGED,
        (SIZE_T)runtime->Capacity * sizeof(*runtime->Segments), LECS65_TAG);
    if (runtime->Elements == NULL || runtime->Segments == NULL) {
        status = STATUS_INSUFFICIENT_RESOURCES;
        goto Fail;
    }
    LecSgSyncOwnerConstruct(&runtime->Owner);
    status = LecSgSyncOwnerInit(&runtime->Owner, runtime->Adapter);
    if (!NT_SUCCESS(status)) goto Fail;
    LecDmaCompletionInitialize(&DevExt->DmaCompletion);
    DevExt->DmaRuntime = runtime;
    LecTrace("DMA32: v3 adapter capacity=%lu table bytes=%lu\n",
        runtime->Adapter->NumberOfMapRegisters, runtime->Adapter->TableLength);
    LecDmaMeasurePool(runtime->Adapter);
    return STATUS_SUCCESS;
Fail:
    if (runtime->Elements != NULL) ExFreePoolWithTag(runtime->Elements, LECS65_TAG);
    if (runtime->Segments != NULL) ExFreePoolWithTag(runtime->Segments, LECS65_TAG);
    /* Unpublished, never launched, no concurrent owner initialization. */
    (void)LecDmaReleaseAdapterContext(runtime->Adapter, TRUE);
    ExFreePoolWithTag(runtime, LECS65_TAG);
    return status;
}

VOID
LecDmaRuntimeStop(PLECS65_DEVICE_EXTENSION DevExt)
{
    PLECS65_DMA_RUNTIME runtime;
    NTSTATUS status;
    KeWaitForSingleObject(&DevExt->TransferMutex, Executive, KernelMode, FALSE, NULL);
    runtime = DevExt->DmaRuntime;
    if (runtime == NULL) goto Exit;
    if (DevExt->DmaUnknownActive || runtime->Transfer != NULL ||
        runtime->Token != 0 || runtime->PossibleGo) {
        LecDmaRetainRuntime(DevExt, runtime);
        goto Exit;
    }
    status = LecSgSyncOwnerStop(&runtime->Owner);
    if (NT_SUCCESS(status)) status = LecSgSyncOwnerDrainNoLaunch(&runtime->Owner);
    if (NT_SUCCESS(status)) status = LecSgSyncOwnerDestroy(&runtime->Owner);
    if (NT_SUCCESS(status)) {
        /* All admitted transfers were retired under the selected normal
         * compatibility contract, or the adapter was never used for GO. */
        status = LecDmaReleaseAdapterContext(runtime->Adapter, TRUE);
    }
    if (!NT_SUCCESS(status)) {
        LecDmaRetainRuntime(DevExt, runtime);
        goto Exit;
    }
    ExFreePoolWithTag(runtime->Elements, LECS65_TAG);
    ExFreePoolWithTag(runtime->Segments, LECS65_TAG);
    ExFreePoolWithTag(runtime, LECS65_TAG);
    DevExt->DmaRuntime = NULL;
Exit:
    KeReleaseMutex(&DevExt->TransferMutex, FALSE);
}

/* PnP surprise notification is serialized with START/STOP publication.
 * Request quarantine before draining IOCTLs. Do not dereference Transfer
 * here: its owner still holds TransferMutex. */
VOID
LecDmaRuntimeSurprise(PLECS65_DEVICE_EXTENSION DevExt)
{
    PLECS65_DMA_RUNTIME runtime = DevExt->DmaRuntime;
    BOOLEAN late = FALSE;
    InterlockedExchange(&DevExt->DmaHardwareUnavailable, 1);
    if (runtime != NULL) {
        InterlockedExchange(&g_DmaQuarantined, 1);
        InterlockedExchange(&DevExt->DmaUnknownActive, 1);
        (void)LecSgSyncOwnerQuarantine(&runtime->Owner, &late);
        LecDmaQuarantineAdapterContext(runtime->Adapter);
        LecTrace("DMA32: surprise quarantine, release already committed=%u\n", late);
    }
}

NTSTATUS
LecDmaPrepareTransfer(PLECS65_DEVICE_EXTENSION DevExt, PLECS65_TRANSFER Transfer)
{
    PLECS65_DMA_RUNTIME runtime = DevExt->DmaRuntime;
    NTSTATUS status;
    ULONG copied = 0, i;
    uint32_t used = 0;
    LECS65_DMA_LAYOUT_RESULT result;

    /* The owner must explicitly accept the device-specific normal retirement
     * premise before a functional candidate is built. No PFN fallback. */
    if (!g_NormalRetirementEnabled) return STATUS_NOT_SUPPORTED;
    if (runtime == NULL || runtime->Transfer != NULL || runtime->Token != 0 ||
        DevExt->DmaUnknownActive || DevExt->DmaHardwareUnavailable ||
        !DevExt->InterruptConnected || Transfer->DmaUnsafeToFree) {
        return STATUS_DEVICE_NOT_READY;
    }
    runtime->Transfer = Transfer;
    status = LecSgSyncMapNoLaunch(&runtime->Owner, Transfer->SourceMdlChain,
        Transfer->DataBytes, &runtime->Token);
    if (!NT_SUCCESS(status) || Transfer->DataBytes >= 0x00300000UL) LecTrace("DMA-DIAG prepare handle=%lu registered=%lu data=%lu generation=%I64u status=0x%08X\n", Transfer->Token, Transfer->TotalBytes, Transfer->DataBytes, runtime->Token, status); /* DMA_DIAG */
    if (!NT_SUCCESS(status)) {
        if (runtime->Owner.State == LecSgSyncOwnerQuarantined ||
            runtime->Owner.Outstanding != 0) {
            LecDmaRetainRuntime(DevExt, runtime);
        } else {
            runtime->Transfer = NULL;
        }
        return status;
    }

    status = LecSgSyncCopySegments(&runtime->Owner, runtime->Token,
        runtime->Elements, runtime->Capacity, &copied);
    if (!NT_SUCCESS(status)) goto Fail;
    for (i = 0; i < copied; ++i) {
        runtime->Segments[i].DeviceAddress =
            (uint64_t)runtime->Elements[i].Address.QuadPart;
        runtime->Segments[i].LengthBytes = runtime->Elements[i].Length;
    }
    RtlZeroMemory(runtime->Adapter->TableVirtual, runtime->Adapter->TableLength);
    result = LecDmaEncodeMappedSegments(
        (LECS65_DMA_LAYOUT_ENTRY*)runtime->Adapter->TableVirtual,
        runtime->Adapter->TableLength, (uint64_t)runtime->Adapter->TableLogical.QuadPart,
        runtime->Segments, copied, Transfer->DataBytes, &used);
    if (result != LecDmaLayoutOk || Transfer->DataBytes >= 0x00300000UL) LecTrace("DMA-DIAG encode generation=%I64u elements=%lu slots=%lu result=%u\n", runtime->Token, copied, (ULONG)used, (ULONG)result); /* DMA_DIAG */
    if (result != LecDmaLayoutOk) {
        status = result == LecDmaLayoutCapacity ?
            STATUS_BUFFER_TOO_SMALL : STATUS_INVALID_BUFFER_SIZE;
        goto Fail;
    }
    /* Historical internal name; the value is now a device-logical address. */
    Transfer->DescriptorTablePhysical = (ULONG)runtime->Adapter->TableLogical.QuadPart;
    KeMemoryBarrier();
    return STATUS_SUCCESS;
Fail:
    return LecDmaFinishTransfer(DevExt, Transfer, status);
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
    NTSTATUS status;
    if (runtime == NULL || runtime->Token == 0 || DevExt->InterruptObject == NULL ||
        DevExt->DmaHardwareUnavailable || DevExt->DmaUnknownActive) {
        return STATUS_DEVICE_NOT_READY;
    }
    status = LecSgSyncMarkPossibleGo(&runtime->Owner, runtime->Token);
    if (!NT_SUCCESS(status)) return status;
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
    NTSTATUS status;
    LECS65_DMA_COMPLETION_PHASE phase;
    if (runtime == NULL || runtime->Transfer != Transfer || runtime->Token == 0) {
        return OperationStatus;
    }
    phase = LecDmaCompletionReadPhase(&DevExt->DmaCompletion);
    if (OperationStatus != STATUS_SUCCESS || Transfer->DataBytes >= 0x00300000UL) LecTrace("DMA-DIAG finish handle=%lu generation=%I64u bytes=%lu phase=%u possibleGo=%u operation=0x%08X\n", Transfer->Token, runtime->Token, Transfer->DataBytes, (ULONG)phase, (ULONG)runtime->PossibleGo, OperationStatus); /* DMA_DIAG */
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
        status = LecSgSyncObserveCompletion(&runtime->Owner, runtime->Token);
        if (NT_SUCCESS(status)) {
            status = LecSgSyncReleaseCompleted(&runtime->Owner, runtime->Token, TRUE);
        }
    } else {
        if (phase == LecDmaCompletionArming &&
            !LecDmaCompletionCancelArm(&DevExt->DmaCompletion, runtime->Token)) {
            LecDmaRetainRuntime(DevExt, runtime);
            return STATUS_IO_DEVICE_ERROR;
        }
        status = LecSgSyncReleaseNoLaunch(&runtime->Owner, runtime->Token);
    }
    if (!NT_SUCCESS(status) || Transfer->DataBytes >= 0x00300000UL) LecTrace("DMA-DIAG release generation=%I64u status=0x%08X\n", runtime->Token, status); /* DMA_DIAG */
    if (!NT_SUCCESS(status)) {
        LecDmaRetainRuntime(DevExt, runtime);
        return status;
    }
    runtime->Token = 0;
    runtime->Transfer = NULL;
    runtime->PossibleGo = FALSE;
    Transfer->DescriptorTablePhysical = 0;
    return OperationStatus;
}

#include "DmaSyncStage.h"
#include "DmaLayout.h"
#if defined(LECS65_SG_HOST_TEST) /* DMA_DIAG */
static inline void LecDmaDiag(const char* format, ...) { (void)format; } /* DMA_DIAG */
#else /* DMA_DIAG */
#define LecDmaDiag LecTrace /* DMA_DIAG */
#endif /* DMA_DIAG */

#define LECS65_DMA_DESCRIPTOR_SLOTS_PER_PAGE \
    LECS65_DMA_LAYOUT_SLOTS_PER_PAGE

static NTSTATUS
LecSgSyncValidateMdlRange(
    _In_ PMDL MdlChain,
    _In_ ULONG Length)
{
    PMDL slow = MdlChain;
    PMDL fast = MdlChain;
    PMDL mdl;
    ULONG remaining = Length;

    /* Reject a corrupt/cyclic chain before its byte counts can be reused. */
    while (fast != NULL && fast->Next != NULL) {
        slow = slow->Next;
        fast = fast->Next->Next;
        if (slow == fast) {
            return STATUS_INVALID_PARAMETER;
        }
    }

    for (mdl = MdlChain; mdl != NULL && remaining != 0; mdl = mdl->Next) {
        ULONG bytes;
        ULONG used;
        PVOID virtualAddress;

        if (!(mdl->MdlFlags & MDL_PAGES_LOCKED)) {
            return STATUS_INVALID_PARAMETER;
        }
        bytes = MmGetMdlByteCount(mdl);
        virtualAddress = MmGetMdlVirtualAddress(mdl);
        if (bytes == 0 || virtualAddress == NULL) {
            return STATUS_INVALID_PARAMETER;
        }
        used = bytes < remaining ? bytes : remaining;
        remaining -= used;
    }

    return remaining == 0 ? STATUS_SUCCESS : STATUS_INVALID_BUFFER_SIZE;
}

static NTSTATUS
LecSgSyncValidateMappedList(
    _In_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ PLECS65_SG_SYNC_STAGE Stage)
{
    ULONG i;
    ULONG slot = 0;
    ULONGLONG total = 0;

    if (Stage->List == NULL || Stage->List->NumberOfElements == 0 ||
        Stage->ListBytes < (ULONG)FIELD_OFFSET(SCATTER_GATHER_LIST, Elements) ||
        Stage->List->NumberOfElements >
            (Stage->ListBytes - (ULONG)FIELD_OFFSET(SCATTER_GATHER_LIST, Elements)) /
                sizeof(SCATTER_GATHER_ELEMENT)) {
        return STATUS_INVALID_BUFFER_SIZE;
    }
    if (Stage->List->NumberOfElements >= Owner->DescriptorSlotCapacity) {
        return STATUS_BUFFER_TOO_SMALL;
    }

    for (i = 0; i < Stage->List->NumberOfElements; ++i) {
        const SCATTER_GATHER_ELEMENT* element = &Stage->List->Elements[i];
        ULONGLONG address = (ULONGLONG)element->Address.QuadPart;
        ULONG remaining = element->Length;

        if (remaining == 0 || (remaining & 3U) != 0 ||
            (address & 3U) != 0 || address > MAXULONG ||
            (ULONGLONG)remaining - 1U > MAXULONG - address) {
            return STATUS_INVALID_BUFFER_SIZE;
        }
        total += remaining;
        if (total > Stage->RequestedLength) {
            return STATUS_INVALID_BUFFER_SIZE;
        }

        while (remaining != 0) {
            ULONG pageRemaining = PAGE_SIZE -
                (ULONG)(address & (PAGE_SIZE - 1U));
            ULONG fragment = remaining < pageRemaining ?
                remaining : pageRemaining;

            if ((slot % LECS65_DMA_DESCRIPTOR_SLOTS_PER_PAGE) ==
                LECS65_DMA_DESCRIPTOR_SLOTS_PER_PAGE - 1U) {
                if (slot >= Owner->DescriptorSlotCapacity ||
                    slot + 1U >= Owner->DescriptorSlotCapacity) {
                    return STATUS_BUFFER_TOO_SMALL;
                }
                ++slot; /* Page-chain descriptor. */
            }
            if (slot >= Owner->DescriptorSlotCapacity) {
                return STATUS_BUFFER_TOO_SMALL;
            }
            ++slot;
            address += fragment;
            remaining -= fragment;
        }
    }

    if (total != Stage->RequestedLength) {
        return STATUS_INVALID_BUFFER_SIZE;
    }

    /* September permits the final zero descriptor in slot 511. */
    return slot < Owner->DescriptorSlotCapacity ?
        STATUS_SUCCESS : STATUS_BUFFER_TOO_SMALL;
}

static VOID
LecSgSyncFreeStage(_Inout_ PLECS65_SG_SYNC_STAGE Stage)
{
    PLECS65_DMA_ADAPTER_CONTEXT context = Stage->Parent->AdapterContext;

    context->Adapter->DmaOperations->FreeAdapterObject(
        context->Adapter, DeallocateObject);
    ObDereferenceObject(context->PhysicalDeviceObject);
    ExFreePoolWithTag(Stage, LECS65_TAG);
}

static BOOLEAN
LecSgSyncQuarantineRequested(_In_ PLECS65_SG_SYNC_OWNER Owner)
{
    return (BOOLEAN)(InterlockedCompareExchange(
        &Owner->QuarantineRequested, 0, 0) != 0);
}

/* Caller holds Owner->Lock. A TRUE result is an irreversible free commit. */
static BOOLEAN
LecSgSyncCommitReleaseLocked(_Inout_ PLECS65_SG_SYNC_OWNER Owner)
{
    if (LecSgSyncQuarantineRequested(Owner)) {
        Owner->State = LecSgSyncOwnerQuarantined;
        return FALSE;
    }
    ++Owner->ReleasesInFlight;
    return TRUE;
}

static VOID
LecSgSyncCompleteRelease(_Inout_ PLECS65_SG_SYNC_OWNER Owner)
{
    KIRQL irql;

    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (Owner->ReleasesInFlight != 0) {
        --Owner->ReleasesInFlight;
    }
    if (Owner->Outstanding != 0) {
        --Owner->Outstanding;
    }
    if (LecSgSyncQuarantineRequested(Owner)) {
        Owner->LateQuarantine = TRUE;
        Owner->State = LecSgSyncOwnerQuarantined;
    }
    KeReleaseSpinLock(&Owner->Lock, irql);
}

/* A successful MapTransferEx must be paired with a flush before freeing.
 * Called outside Owner->Lock after the token has been detached and release
 * committed. On failure retain the allocation, MDL and PDO permanently.
 */
static NTSTATUS
LecSgSyncFinishRelease(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _Inout_ PLECS65_SG_SYNC_STAGE Stage)
{
    NTSTATUS status = STATUS_SUCCESS;
    KIRQL irql;

    if (Stage->MappingOwned) {
        status = Owner->AdapterContext->Adapter->DmaOperations->FlushAdapterBuffersEx(
            Owner->AdapterContext->Adapter, Stage->MdlChain,
            Stage->MapRegisterBase, 0, Stage->MappedLength, FALSE);
        if (!NT_SUCCESS(status) || Stage->RequestedLength >= 0x00300000UL) LecDmaDiag("DMA-DIAG flush id=%I64u bytes=%lu possibleGo=%u status=0x%08X\n", Stage->Token, Stage->MappedLength, (ULONG)Stage->PossibleGo, status); /* DMA_DIAG */
        if (!NT_SUCCESS(status)) {
            InterlockedExchange(&Owner->QuarantineRequested, 1);
            KeAcquireSpinLock(&Owner->Lock, &irql);
            Stage->Next = Owner->Mappings;
            Owner->Mappings = Stage;
            --Owner->ReleasesInFlight;
            Owner->State = LecSgSyncOwnerQuarantined;
            KeReleaseSpinLock(&Owner->Lock, irql);
            LecDmaQuarantineAdapterContext(Owner->AdapterContext);
            return status;
        }
        Stage->MappingOwned = FALSE;
    }
    LecSgSyncFreeStage(Stage);
    LecSgSyncCompleteRelease(Owner);
    return STATUS_SUCCESS;
}

/* The parent controls launch; this owner only maps and retires buffers. */
VOID
LecSgSyncOwnerConstruct(_Out_ PLECS65_SG_SYNC_OWNER Owner)
{
    if (Owner == NULL) {
        return;
    }

    /* One-time construction never reads possibly uninitialized storage. */
    RtlZeroMemory(Owner, sizeof(*Owner));
    KeInitializeSpinLock(&Owner->Lock);
    Owner->State = LecSgSyncOwnerConstructed;
}

NTSTATUS
LecSgSyncOwnerInit(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _Inout_ PLECS65_DMA_ADAPTER_CONTEXT AdapterContext)
{
    LECS65_SG_SYNC_OWNER_STATE priorState;
    ULONG descriptorSlotCapacity;
    KIRQL irql;
    NTSTATUS status;

    if (Owner == NULL || AdapterContext == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    KeAcquireSpinLock(&Owner->Lock, &irql);
    priorState = Owner->State;
    if ((priorState != LecSgSyncOwnerConstructed &&
         priorState != LecSgSyncOwnerDestroyed) ||
        Owner->AdapterContext != NULL || Owner->Outstanding != 0 ||
        Owner->Mappings != NULL || LecSgSyncQuarantineRequested(Owner)) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    Owner->State = LecSgSyncOwnerInitializing;
    KeReleaseSpinLock(&Owner->Lock, irql);

    status = LecDmaClaimSynchronousOwner(
        AdapterContext, Owner, &descriptorSlotCapacity);

    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (!NT_SUCCESS(status)) {
        Owner->State = priorState;
    }
    else if (LecSgSyncQuarantineRequested(Owner)) {
        /* The successfully claimed adapter ownership is now retained. */
        Owner->AdapterContext = AdapterContext;
        Owner->DescriptorSlotCapacity = descriptorSlotCapacity;
        Owner->State = LecSgSyncOwnerQuarantined;
        status = STATUS_DEVICE_BUSY;
    }
    else {
        Owner->AdapterContext = AdapterContext;
        Owner->DescriptorSlotCapacity = descriptorSlotCapacity;
        Owner->State = LecSgSyncOwnerActive;
    }
    KeReleaseSpinLock(&Owner->Lock, irql);
    return status;
}

NTSTATUS
LecSgSyncOwnerStop(_Inout_ PLECS65_SG_SYNC_OWNER Owner)
{
    KIRQL irql;
    ULONG pending;
    if (!Owner) return STATUS_INVALID_PARAMETER;
    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (LecSgSyncQuarantineRequested(Owner) ||
        Owner->State == LecSgSyncOwnerQuarantined ||
        Owner->State == LecSgSyncOwnerInitializing ||
        Owner->State == LecSgSyncOwnerDestroying) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    if (Owner->State != LecSgSyncOwnerActive &&
        Owner->State != LecSgSyncOwnerStopping) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_PARAMETER;
    }
    Owner->State = LecSgSyncOwnerStopping;
    pending = Owner->Outstanding;
    KeReleaseSpinLock(&Owner->Lock, irql);
    return pending ? STATUS_DEVICE_BUSY : STATUS_SUCCESS;
}

NTSTATUS
LecSgSyncOwnerQuarantine(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _Out_opt_ PBOOLEAN ReleaseAlreadyCommitted)
{
    KIRQL irql;
    BOOLEAN late;

    if (ReleaseAlreadyCommitted != NULL) {
        *ReleaseAlreadyCommitted = FALSE;
    }
    if (Owner == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    /* Latch before taking the lock so waiters cannot pass a later commit. */
    InterlockedExchange(&Owner->QuarantineRequested, 1);
    KeAcquireSpinLock(&Owner->Lock, &irql);
    late = (BOOLEAN)(Owner->ReleasesInFlight != 0);
    if (late) {
        Owner->LateQuarantine = TRUE;
    }
    Owner->State = LecSgSyncOwnerQuarantined;
    KeReleaseSpinLock(&Owner->Lock, irql);

    if (ReleaseAlreadyCommitted != NULL) {
        *ReleaseAlreadyCommitted = late;
    }
    return STATUS_SUCCESS;
}

BOOLEAN
LecSgSyncOwnerCanTeardown(_Inout_ PLECS65_SG_SYNC_OWNER Owner)
{
    KIRQL irql;
    BOOLEAN ready;
    if (!Owner) return FALSE;
    KeAcquireSpinLock(&Owner->Lock, &irql);
    ready = (BOOLEAN)(!LecSgSyncQuarantineRequested(Owner) &&
                       Owner->State == LecSgSyncOwnerStopping &&
                       Owner->Outstanding == 0 &&
                       Owner->ReleasesInFlight == 0 &&
                       Owner->Mappings == NULL);
    KeReleaseSpinLock(&Owner->Lock, irql);
    return ready;
}

static VOID
LecSgSyncOwnerDone(_Inout_ PLECS65_SG_SYNC_OWNER Owner)
{
    KIRQL irql;
    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (Owner->Outstanding != 0) {
        --Owner->Outstanding;
    }
    KeReleaseSpinLock(&Owner->Lock, irql);
}

NTSTATUS
LecSgSyncMapNoLaunch(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ PMDL LockedMdlChain,
    _In_ ULONG Length,
    _Out_ ULONGLONG* Token)
{
    PLECS65_SG_SYNC_STAGE stage;
    ULONGLONG id;
    NTSTATUS status;
    PDMA_ADAPTER adapter;
    PDEVICE_OBJECT device;
    DMA_TRANSFER_INFO info;
    SIZE_T allocationBytes;
    KIRQL irql;

    if (!Token) return STATUS_INVALID_PARAMETER;
    *Token = 0;
    if (!Owner || !LockedMdlChain ||
        !Length || (Length & 3U))
        return STATUS_INVALID_PARAMETER;

    /*
     * Reserve BEFORE inspecting MDLs. Once STOP is requested it must
     * not observe a quiescent parent while an in-flight request is
     * starting to access the adapter or pinned buffers.
     */
    KeAcquireSpinLock(&Owner->Lock, &irql);
    /*
     * A v3 channel is freed by adapter pointer, not a stage token.
     * Until channel-sharing semantics are proven, allow at most ONE
     * outstanding allocation for this DMA adapter.
     */
    if (LecSgSyncQuarantineRequested(Owner) ||
        Owner->State != LecSgSyncOwnerActive ||
        Owner->AdapterContext == NULL || Owner->Outstanding != 0 ||
        Owner->NextToken == (ULONGLONG)-1) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    adapter = Owner->AdapterContext->Adapter;
    device = Owner->AdapterContext->PhysicalDeviceObject;
    if (!adapter || !adapter->DmaOperations ||
        !adapter->DmaOperations->InitializeDmaTransferContext ||
        !adapter->DmaOperations->GetDmaTransferInfo ||
        !adapter->DmaOperations->AllocateAdapterChannelEx ||
        !adapter->DmaOperations->MapTransferEx ||
        !adapter->DmaOperations->FlushAdapterBuffersEx ||
        !adapter->DmaOperations->FreeAdapterObject || !device) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_NOT_SUPPORTED;
    }
    ++Owner->Outstanding;
    id = ++Owner->NextToken; /* Never reused, including failed requests. */
    KeReleaseSpinLock(&Owner->Lock, irql);

    status = LecSgSyncValidateMdlRange(LockedMdlChain, Length);
    if (!NT_SUCCESS(status)) LecDmaDiag("DMA-DIAG mdl id=%I64u bytes=%lu status=0x%08X\n", id, Length, status); /* DMA_DIAG */
    if (!NT_SUCCESS(status)) {
        goto FailReservation;
    }

    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (LecSgSyncQuarantineRequested(Owner) ||
        Owner->State != LecSgSyncOwnerActive) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        status = STATUS_DELETE_PENDING;
        goto FailReservation;
    }
    KeReleaseSpinLock(&Owner->Lock, irql);

    RtlZeroMemory(&info, sizeof(info));
    info.Version = DMA_TRANSFER_INFO_VERSION1;
    status = adapter->DmaOperations->GetDmaTransferInfo(
        adapter, LockedMdlChain, 0, Length, FALSE, &info);
    if (!NT_SUCCESS(status) || Length >= 0x00300000UL || info.V1.MapRegisterCount > Owner->AdapterContext->NumberOfMapRegisters || info.V1.MapRegisterCount == 0) LecDmaDiag("DMA-DIAG info id=%I64u bytes=%lu required=%lu available=%lu elements=%lu listBytes=%lu status=0x%08X\n", id, Length, info.V1.MapRegisterCount, Owner->AdapterContext->NumberOfMapRegisters, info.V1.ScatterGatherElementCount, info.V1.ScatterGatherListSize, status); /* DMA_DIAG */
    if (!NT_SUCCESS(status)) goto FailReservation;
    /* Use the HAL's allocation requirement, not a CPU page-count proxy. */
    if (info.V1.MapRegisterCount > Owner->AdapterContext->NumberOfMapRegisters) {
        status = STATUS_INSUFFICIENT_RESOURCES;
        goto FailReservation;
    }
    if (info.V1.MapRegisterCount == 0 ||
        info.V1.ScatterGatherElementCount == 0 ||
        info.V1.ScatterGatherListSize <
            FIELD_OFFSET(SCATTER_GATHER_LIST, Elements) +
                sizeof(SCATTER_GATHER_ELEMENT)) {
        status = STATUS_INVALID_BUFFER_SIZE;
        goto FailReservation;
    }
    allocationBytes = sizeof(*stage) + (SIZE_T)info.V1.ScatterGatherListSize;
    if (allocationBytes < info.V1.ScatterGatherListSize) {
        status = STATUS_INVALID_BUFFER_SIZE;
        goto FailReservation;
    }
    stage = (PLECS65_SG_SYNC_STAGE)ExAllocatePool2(
        POOL_FLAG_NON_PAGED, allocationBytes, LECS65_TAG);
    if (!stage) {
        status = STATUS_INSUFFICIENT_RESOURCES;
        goto FailReservation;
    }
    RtlZeroMemory(stage, allocationBytes);
    stage->List = (PSCATTER_GATHER_LIST)(stage + 1);
    stage->ListBytes = info.V1.ScatterGatherListSize;
    stage->Parent = Owner;
    stage->MdlChain = LockedMdlChain;
    stage->RequestedLength = Length;
    stage->Token = id;

    /*
     * Version 3 guarantees no delayed callback in this mode.
     * No code in this stage is allowed to launch DMA on this device.
     */
    ObReferenceObject(device);
    status = adapter->DmaOperations->InitializeDmaTransferContext(
        adapter, stage->TransferContext);
    if (!NT_SUCCESS(status)) LecDmaDiag("DMA-DIAG init-context id=%I64u status=0x%08X\n", id, status); /* DMA_DIAG */
    if (NT_SUCCESS(status)) {
        KeRaiseIrql(DISPATCH_LEVEL, &irql);
        status = adapter->DmaOperations->AllocateAdapterChannelEx(
            adapter, device, stage->TransferContext, info.V1.MapRegisterCount,
            DMA_SYNCHRONOUS_CALLBACK, NULL, NULL, &stage->MapRegisterBase);
        KeLowerIrql(irql);
        if (!NT_SUCCESS(status) || stage->MapRegisterBase == NULL || Length >= 0x00300000UL) LecDmaDiag("DMA-DIAG allocate id=%I64u required=%lu basePresent=%u status=0x%08X\n", id, info.V1.MapRegisterCount, (ULONG)(stage->MapRegisterBase != NULL), status); /* DMA_DIAG */
    }
    if (!NT_SUCCESS(status)) {
        /* No queued callback or channel on synchronous allocation failure. */
        ObDereferenceObject(device);
        ExFreePoolWithTag(stage, LECS65_TAG);
        goto FailReservation;
    }

    /* A successful channel allocation is owned even if mapping fails. */
    if (stage->MapRegisterBase == NULL) {
        status = STATUS_INVALID_DEVICE_STATE;
    } else {
        stage->MappedLength = Length;
        status = adapter->DmaOperations->MapTransferEx(
            adapter, LockedMdlChain, stage->MapRegisterBase, 0, 0,
            &stage->MappedLength, FALSE, stage->List, stage->ListBytes,
            NULL, NULL);
        if (NT_SUCCESS(status)) {
            stage->MappingOwned = TRUE;
            if (stage->MappedLength != Length || Length >= 0x00300000UL) LecDmaDiag("DMA-DIAG map id=%I64u requested=%lu mapped=%lu elements=%lu status=0x%08X\n", id, Length, stage->MappedLength, stage->List->NumberOfElements, status); /* DMA_DIAG */
            if (stage->MappedLength == 0 || stage->MappedLength > Length) {
                /* No trustworthy extent for the matching flush. Retain the
                 * mapping, channel and MDL rather than flush an invalid range. */
                InterlockedExchange(&Owner->QuarantineRequested, 1);
                LecDmaQuarantineAdapterContext(Owner->AdapterContext);
                status = STATUS_INVALID_BUFFER_SIZE;
            } else if (stage->MappedLength != Length) {
                status = STATUS_INVALID_BUFFER_SIZE;
            } else {
                status = LecSgSyncValidateMappedList(Owner, stage);
                if (!NT_SUCCESS(status)) LecDmaDiag("DMA-DIAG validate-sg id=%I64u bytes=%lu elements=%lu status=0x%08X\n", id, Length, stage->List->NumberOfElements, status); /* DMA_DIAG */
            }
        }
    }
    if (!NT_SUCCESS(status)) LecDmaDiag("DMA-DIAG map-stage-failed id=%I64u requested=%lu mapped=%lu owned=%u status=0x%08X\n", id, Length, stage->MappedLength, (ULONG)stage->MappingOwned, status); /* DMA_DIAG */
    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (LecSgSyncQuarantineRequested(Owner)) {
        /* Channel allocated: retain even a malformed allocation fail-closed. */
        stage->Next = Owner->Mappings;
        Owner->Mappings = stage;
        Owner->State = LecSgSyncOwnerQuarantined;
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    if (!NT_SUCCESS(status) || Owner->State != LecSgSyncOwnerActive) {
        NTSTATUS releaseStatus = status;

        if (NT_SUCCESS(releaseStatus)) {
            releaseStatus = STATUS_DELETE_PENDING;
        }
        if (!LecSgSyncCommitReleaseLocked(Owner)) {
            stage->Next = Owner->Mappings;
            Owner->Mappings = stage;
            KeReleaseSpinLock(&Owner->Lock, irql);
            return STATUS_DEVICE_BUSY;
        }
        KeReleaseSpinLock(&Owner->Lock, irql);
        status = LecSgSyncFinishRelease(Owner, stage);
        return NT_SUCCESS(status) ? releaseStatus : status;
    }
    stage->Next = Owner->Mappings;
    Owner->Mappings = stage;
    KeReleaseSpinLock(&Owner->Lock, irql);
    *Token = id;
    return STATUS_SUCCESS;

FailReservation:
    LecDmaDiag("DMA-DIAG reservation-failed id=%I64u bytes=%lu status=0x%08X\n", id, Length, status); /* DMA_DIAG */
    LecSgSyncOwnerDone(Owner);
    return status;
}

NTSTATUS
LecSgSyncCopySegments(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ ULONGLONG Token,
    _Out_writes_to_(Capacity, *Copied) PSCATTER_GATHER_ELEMENT Elements,
    _In_ ULONG Capacity,
    _Out_ PULONG Copied)
{
    PLECS65_SG_SYNC_STAGE stage;
    KIRQL irql;
    ULONG count;
    NTSTATUS status = STATUS_INVALID_PARAMETER;

    if (!Owner || !Token || !Copied ||
        !Elements || !Capacity)
        return STATUS_INVALID_PARAMETER;
    *Copied = 0;
    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (LecSgSyncQuarantineRequested(Owner) ||
        (Owner->State != LecSgSyncOwnerActive &&
         Owner->State != LecSgSyncOwnerStopping)) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_PARAMETER;
    }
    for (stage = Owner->Mappings; stage != NULL; stage = stage->Next)
        if (stage->Token == Token) break;

    if (!stage || !stage->List) goto Done;
    count = stage->List->NumberOfElements;
    if (count > Capacity) {
        status = STATUS_BUFFER_TOO_SMALL;
        goto Done;
    }

    RtlCopyMemory(Elements, stage->List->Elements,
        (SIZE_T)count * sizeof(*Elements));
    *Copied = count;
    status = STATUS_SUCCESS;
Done:
    KeReleaseSpinLock(&Owner->Lock, irql);
    return status;
}

static NTSTATUS
LecSgSyncReleaseQualified(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ ULONGLONG Token,
    _In_ BOOLEAN RequireCompleted)
{
    PLECS65_SG_SYNC_STAGE stage, *link;
    KIRQL irql;
    if (!Owner || !Token)
        return STATUS_INVALID_PARAMETER;

    /*
     * Unlink under the SAME lock used by CopySegments. Concurrent
     * readers can never dereference a freed stage, and stale tokens
     * never resolve to a different mapping (tokens aren't reused).
     */
    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (LecSgSyncQuarantineRequested(Owner) ||
        (Owner->State != LecSgSyncOwnerActive &&
         Owner->State != LecSgSyncOwnerStopping)) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_PARAMETER;
    }
    for (link = &Owner->Mappings; *link; link = &(*link)->Next)
        if ((*link)->Token == Token) break;
    stage = *link;
    if (!stage) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_PARAMETER;
    }
    if ((RequireCompleted &&
         (!stage->PossibleGo || !stage->CompletionObserved)) ||
        (!RequireCompleted && stage->PossibleGo)) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_DEVICE_STATE;
    }
    if (!LecSgSyncCommitReleaseLocked(Owner)) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    *link = stage->Next;
    KeReleaseSpinLock(&Owner->Lock, irql);

    return LecSgSyncFinishRelease(Owner, stage);
}

NTSTATUS
LecSgSyncReleaseNoLaunch(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ ULONGLONG Token)
{
    return LecSgSyncReleaseQualified(Owner, Token, FALSE);
}

NTSTATUS
LecSgSyncMarkPossibleGo(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ ULONGLONG Token)
{
    PLECS65_SG_SYNC_STAGE stage;
    KIRQL irql;
    if (Owner == NULL || Token == 0) return STATUS_INVALID_PARAMETER;
    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (LecSgSyncQuarantineRequested(Owner) ||
        Owner->State != LecSgSyncOwnerActive) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    for (stage = Owner->Mappings; stage != NULL; stage = stage->Next) {
        if (stage->Token == Token) break;
    }
    if (stage == NULL || stage->PossibleGo) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_DEVICE_STATE;
    }
    stage->PossibleGo = TRUE;
    KeReleaseSpinLock(&Owner->Lock, irql);
    return STATUS_SUCCESS;
}

NTSTATUS
LecSgSyncObserveCompletion(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ ULONGLONG Token)
{
    PLECS65_SG_SYNC_STAGE stage;
    KIRQL irql;
    if (Owner == NULL || Token == 0) return STATUS_INVALID_PARAMETER;
    KeAcquireSpinLock(&Owner->Lock, &irql);
    for (stage = Owner->Mappings; stage != NULL; stage = stage->Next) {
        if (stage->Token == Token) break;
    }
    if (stage == NULL || !stage->PossibleGo || stage->CompletionObserved ||
        LecSgSyncQuarantineRequested(Owner)) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_DEVICE_STATE;
    }
    stage->CompletionObserved = TRUE;
    KeReleaseSpinLock(&Owner->Lock, irql);
    return STATUS_SUCCESS;
}

NTSTATUS
LecSgSyncReleaseCompleted(
    _Inout_ PLECS65_SG_SYNC_OWNER Owner,
    _In_ ULONGLONG Token,
    _In_ BOOLEAN RetirementQualified)
{
    if (!RetirementQualified) {
        return STATUS_INVALID_DEVICE_STATE;
    }
    return LecSgSyncReleaseQualified(Owner, Token, TRUE);
}

NTSTATUS
LecSgSyncOwnerDrainNoLaunch(_Inout_ PLECS65_SG_SYNC_OWNER Owner)
{
    KIRQL irql;
    ULONGLONG token;
    NTSTATUS status;

    if (Owner == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    for (;;) {
        KeAcquireSpinLock(&Owner->Lock, &irql);
        if (LecSgSyncQuarantineRequested(Owner) ||
            Owner->State != LecSgSyncOwnerStopping) {
            KeReleaseSpinLock(&Owner->Lock, irql);
            return STATUS_INVALID_DEVICE_STATE;
        }
        if (Owner->Mappings == NULL) {
            status = Owner->Outstanding == 0 ?
                STATUS_SUCCESS : STATUS_DEVICE_BUSY;
            KeReleaseSpinLock(&Owner->Lock, irql);
            return status;
        }
        token = Owner->Mappings->Token;
        KeReleaseSpinLock(&Owner->Lock, irql);

        status = LecSgSyncReleaseNoLaunch(Owner, token);
        if (!NT_SUCCESS(status) && status != STATUS_INVALID_PARAMETER) {
            return status;
        }
    }
}

NTSTATUS
LecSgSyncOwnerDestroy(_Inout_ PLECS65_SG_SYNC_OWNER Owner)
{
    PLECS65_DMA_ADAPTER_CONTEXT context;
    KIRQL irql;
    NTSTATUS status;

    if (Owner == NULL) {
        return STATUS_INVALID_PARAMETER;
    }

    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (LecSgSyncQuarantineRequested(Owner) ||
        Owner->State == LecSgSyncOwnerQuarantined) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    if (Owner->State == LecSgSyncOwnerDestroyed) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_INVALID_PARAMETER;
    }
    if (Owner->State != LecSgSyncOwnerStopping ||
        Owner->AdapterContext == NULL || Owner->Outstanding != 0 ||
        Owner->Mappings != NULL || Owner->ReleasesInFlight != 0) {
        KeReleaseSpinLock(&Owner->Lock, irql);
        return STATUS_DEVICE_BUSY;
    }
    Owner->State = LecSgSyncOwnerDestroying;
    context = Owner->AdapterContext;
    KeReleaseSpinLock(&Owner->Lock, irql);

    status = LecDmaReleaseSynchronousOwner(context, Owner);
    KeAcquireSpinLock(&Owner->Lock, &irql);
    if (NT_SUCCESS(status)) {
        Owner->AdapterContext = NULL;
        Owner->DescriptorSlotCapacity = 0;
        Owner->State = LecSgSyncOwnerDestroyed;
    }
    else {
        Owner->State = LecSgSyncOwnerStopping;
    }
    KeReleaseSpinLock(&Owner->Lock, irql);
    return status;
}

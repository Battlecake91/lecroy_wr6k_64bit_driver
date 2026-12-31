#include "LecS65Drv.h"

#define LECS65_BAR0_SGTA   0x040
#define LECS65_BAR0_IIMTC  0x044
#define LECS65_BAR0_IIMCL  0x048
#define LECS65_BAR0_ERRS   0x004
#define LECS65_BAR0_ERRM   0x008
#define LECS65_BAR0_INTST  0x080
#define LECS65_BAR0_INTEN  0x084
#define LECS65_BAR1_CLRERR  0x004
#define LECS65_BAR1_CLRIRQ  0x008
#define LECS65_BAR1_HWINT   0x410

static
VOID
LecFreeMdlChain(
    _In_opt_ PMDL Mdl
    )
{
    while (Mdl != NULL) {
        PMDL next = Mdl->Next;

        if ((Mdl->MdlFlags & MDL_PAGES_LOCKED) != 0) {
            MmUnlockPages(Mdl);
        }

        IoFreeMdl(Mdl);
        Mdl = next;
    }
}

static
VOID
LecFreeTransfer(
    _In_ PLECS65_TRANSFER Transfer
    )
{
    LecFreeMdlChain(Transfer->SourceMdlChain);
    Transfer->SourceMdlChain = NULL;

    ExFreePoolWithTag(Transfer, LECS65_TAG);
}

static
NTSTATUS
LecBuildSourceMdlChain(
    _In_ PVOID UserBuffer,
    _In_ ULONG Length,
    _In_ KPROCESSOR_MODE AccessMode,
    _Out_ PMDL* FirstMdl
    )
{
    PMDL first = NULL;
    PMDL tail = NULL;
    ULONG offset = 0;
    NTSTATUS status = STATUS_SUCCESS;

    *FirstMdl = NULL;

    while (offset < Length) {
        ULONG chunk = min(Length - offset, (ULONG)LECS65_DMA_MDL_CHUNK_BYTES);
        PMDL mdl = IoAllocateMdl(
            (PUCHAR)UserBuffer + offset,
            chunk,
            FALSE,
            FALSE,
            NULL);

        if (mdl == NULL) {
            status = STATUS_INSUFFICIENT_RESOURCES;
            break;
        }

        __try {
            MmProbeAndLockPages(mdl, AccessMode, IoWriteAccess);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            status = GetExceptionCode();
            IoFreeMdl(mdl);
            break;
        }

        mdl->Next = NULL;

        if (first == NULL) {
            first = mdl;
        }
        else {
            tail->Next = mdl;
        }
        tail = mdl;
        offset += chunk;
    }

    if (!NT_SUCCESS(status)) {
        LecFreeMdlChain(first);
        return status;
    }

    *FirstMdl = first;
    return STATUS_SUCCESS;
}

/*
 * Pin the caller pages for one request. Token lookup only finds transfers of the
 * calling process, so this runs in the address space of the buffer. No page stays
 * locked between requests. A handle that outlives its process, for example a
 * duplicate in another process, therefore cannot keep pages of that process.
 */
NTSTATUS
LecPinTransfer(
    _Inout_ PLECS65_TRANSFER Transfer
    )
{
    if (Transfer->SourceMdlChain != NULL) {
        return STATUS_INVALID_DEVICE_STATE;
    }

    return LecBuildSourceMdlChain(
        Transfer->UserBuffer,
        Transfer->DataBytes,
        Transfer->AccessMode,
        &Transfer->SourceMdlChain);
}

VOID
LecUnpinTransfer(
    _Inout_ PLECS65_TRANSFER Transfer
    )
{
    LecFreeMdlChain(Transfer->SourceMdlChain);
    Transfer->SourceMdlChain = NULL;
}

NTSTATUS
LecRegisterTransfer(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_opt_ PFILE_OBJECT OwnerFile,
    _In_ PVOID UserBuffer,
    _In_ ULONG TotalBytes,
    _In_ KPROCESSOR_MODE AccessMode,
    _Out_ PULONG Token
    )
{
    PLECS65_TRANSFER transfer;
    PMDL probe;
    NTSTATUS status;
    ULONG dataBytes;
    ULONG token;

    if (Token == NULL ||
        UserBuffer == NULL ||
        TotalBytes < sizeof(ULONG) ||
        TotalBytes > LECS65_DMA_MAX_TRANSFER_BYTES + sizeof(ULONG)) {
        return STATUS_INVALID_PARAMETER;
    }

    dataBytes = TotalBytes - sizeof(ULONG);
    if (dataBytes == 0 || (dataBytes & 3U) != 0) {
        return STATUS_DATATYPE_MISALIGNMENT;
    }

    /* An unusable buffer fails here, as in the original. The pages are locked
     * again only for the request that uses them. */
    status = LecBuildSourceMdlChain(
        UserBuffer,
        dataBytes,
        AccessMode,
        &probe);
    if (!NT_SUCCESS(status)) {
        return status;
    }
    LecFreeMdlChain(probe);

    transfer = (PLECS65_TRANSFER)ExAllocatePool2(
        POOL_FLAG_NON_PAGED,
        sizeof(*transfer),
        LECS65_TAG);
    if (transfer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(transfer, sizeof(*transfer));
    transfer->OwnerProcessId = PsGetCurrentProcessId();
    transfer->OwnerFile = OwnerFile;
    transfer->UserBuffer = UserBuffer;
    transfer->AccessMode = AccessMode;
    transfer->TotalBytes = TotalBytes;
    transfer->DataBytes = dataBytes;
    transfer->TotalDwords = dataBytes / sizeof(ULONG);
    KeInitializeEvent(
        &transfer->CompletionEvent,
        SynchronizationEvent,
        FALSE);

    KeWaitForSingleObject(
        &DevExt->TransferMutex,
        Executive,
        KernelMode,
        FALSE,
        NULL);

    do {
        ++DevExt->NextTransferToken;
        if (DevExt->NextTransferToken == 0) {
            ++DevExt->NextTransferToken;
        }
        transfer->Token = DevExt->NextTransferToken;
    } while (LecFindTransferOwned(
        DevExt,
        transfer->Token,
        transfer->OwnerProcessId) != NULL);

    /* The serialized MAM/MTT request copies the registered data extent,
     * excluding the trailer, through the DMA pool. The board never receives an
     * address of the caller pages. */
    token = transfer->Token;
    InsertTailList(&DevExt->TransferList, &transfer->Link);
    KeReleaseMutex(&DevExt->TransferMutex, FALSE);

    /* Another thread may release the transfer from here on. */
    *Token = token;

    LecTrace(
        "TRANSFER register: token=%lu pid=%p user=%p total=%lu data=%lu\n",
        token,
        PsGetCurrentProcessId(),
        UserBuffer,
        TotalBytes,
        dataBytes);

    return STATUS_SUCCESS;
}

PLECS65_TRANSFER
LecFindTransferOwned(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ ULONG Token,
    _In_ HANDLE OwnerProcessId
    )
{
    PLIST_ENTRY link;

    for (link = DevExt->TransferList.Flink;
         link != &DevExt->TransferList;
         link = link->Flink) {
        PLECS65_TRANSFER transfer =
            CONTAINING_RECORD(link, LECS65_TRANSFER, Link);

        if (transfer->Token == Token &&
            transfer->OwnerProcessId == OwnerProcessId) {
            return transfer;
        }
    }

    return NULL;
}

NTSTATUS
LecUnregisterTransfer(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ ULONG Token,
    _In_ HANDLE OwnerProcessId
    )
{
    PLECS65_TRANSFER transfer;

    KeWaitForSingleObject(
        &DevExt->TransferMutex,
        Executive,
        KernelMode,
        FALSE,
        NULL);

    transfer = LecFindTransferOwned(
        DevExt,
        Token,
        OwnerProcessId);

    if (transfer == NULL) {
        KeReleaseMutex(&DevExt->TransferMutex, FALSE);
        return STATUS_NOT_FOUND;
    }

    if (DevExt->CurrentTransfer == transfer) {
        KeReleaseMutex(&DevExt->TransferMutex, FALSE);
        return STATUS_DEVICE_BUSY;
    }

    RemoveEntryList(&transfer->Link);
    KeReleaseMutex(&DevExt->TransferMutex, FALSE);

    LecTrace(
        "TRANSFER unregister: token=%lu pid=%p\n",
        Token,
        OwnerProcessId);

    LecFreeTransfer(transfer);
    return STATUS_SUCCESS;
}

/*
 * Release what was registered through one handle. Other handles of the same
 * process keep their transfers. The original released all transfers of the
 * process on every close.
 */
VOID
LecReleaseTransfersForFile(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ PFILE_OBJECT OwnerFile
    )
{
    ULONG released = 0;

    if (OwnerFile == NULL) {
        return;
    }

    for (;;) {
        PLECS65_TRANSFER transfer = NULL;
        PLIST_ENTRY link;

        KeWaitForSingleObject(
            &DevExt->TransferMutex,
            Executive,
            KernelMode,
            FALSE,
            NULL);

        for (link = DevExt->TransferList.Flink;
             link != &DevExt->TransferList;
             link = link->Flink) {
            PLECS65_TRANSFER candidate =
                CONTAINING_RECORD(link, LECS65_TRANSFER, Link);

            if (candidate->OwnerFile == OwnerFile &&
                DevExt->CurrentTransfer != candidate) {
                RemoveEntryList(link);
                transfer = candidate;
                break;
            }
        }

        KeReleaseMutex(&DevExt->TransferMutex, FALSE);

        if (transfer == NULL) {
            break;
        }

        LecFreeTransfer(transfer);
        ++released;
    }

    if (released != 0) {
        LecTrace("TRANSFER release: handle closed, count=%lu\n", released);
    }
}

VOID
LecReleaseAllTransfers(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt
    )
{
    for (;;) {
        PLECS65_TRANSFER transfer = NULL;

        KeWaitForSingleObject(
            &DevExt->TransferMutex,
            Executive,
            KernelMode,
            FALSE,
            NULL);

        if (!IsListEmpty(&DevExt->TransferList)) {
            PLIST_ENTRY link = RemoveHeadList(&DevExt->TransferList);
            transfer = CONTAINING_RECORD(
                link,
                LECS65_TRANSFER,
                Link);
        }

        DevExt->CurrentTransfer = NULL;
        KeReleaseMutex(&DevExt->TransferMutex, FALSE);

        if (transfer == NULL) {
            break;
        }

        LecFreeTransfer(transfer);
    }
}

BOOLEAN
LecInterruptService(
    _In_ PKINTERRUPT Interrupt,
    _In_ PVOID Context
    )
{
    PLECS65_DEVICE_EXTENSION devExt =
        (PLECS65_DEVICE_EXTENSION)Context;
    volatile ULONG* intst;
    volatile ULONG* iimcl;
    volatile ULONG* clrirq;
    volatile ULONG* errs = NULL;
    ULONG status;
    ULONG errorState = 0;

    UNREFERENCED_PARAMETER(Interrupt);

    if (!devExt->Started || devExt->DmaHardwareUnavailable ||
        devExt->Bar[0] == NULL ||
        devExt->BarLength[0] < LECS65_BAR0_INTST + sizeof(ULONG) ||
        devExt->Bar[1] == NULL ||
        devExt->BarLength[1] < LECS65_BAR1_CLRIRQ + sizeof(ULONG) ||
        devExt->InterruptEnableShadow == 0) {
        return FALSE;
    }

    intst = (volatile ULONG*)(
        devExt->Bar[0] + LECS65_BAR0_INTST);
    status = READ_REGISTER_ULONG(intst);

    /* All ones: the board does not answer. The line is shared, so the interrupt
     * must stay free for the device that raised it. */
    if (status == 0xFFFFFFFFUL) {
        return FALSE;
    }

    status &= devExt->InterruptEnableShadow;
    if (status == 0) {
        return FALSE;
    }

    /*
     * The previously unresolved CFDC2194 status producer is the original
     * ISR itself (FUN_000108D6 at 0x10958). For enabled INTST bit 1 it
     * reads BAR0 ERRS (+0x004) and ORs the raw DWORD into the sticky
     * software latch: main+0x134A == hardware-subobject+0x116A.
     *
     * Preserve the original order: accumulate first, translate ERRS bits
     * 10..14 to BAR1 CLRERR bits 0..4, and acknowledge ERRS with the raw
     * DWORD before the shared INTST acknowledgement below. The mask check
     * above remains the established x64 IRQ-ownership gate.
     */
    if ((status & 0x02UL) != 0) {
        ULONG clearMask = 0;
        volatile ULONG* clrerr = (volatile ULONG*)(
            devExt->Bar[1] + LECS65_BAR1_CLRERR);

        errs = (volatile ULONG*)(devExt->Bar[0] + LECS65_BAR0_ERRS);
        errorState = READ_REGISTER_ULONG(errs);
        InterlockedOr(
            &devExt->LegacyErrorStatusLatch,
            (LONG)errorState);

        if ((errorState & 0x0400UL) != 0) clearMask |= 0x01UL;
        if ((errorState & 0x0800UL) != 0) clearMask |= 0x02UL;
        if ((errorState & 0x1000UL) != 0) clearMask |= 0x04UL;
        if ((errorState & 0x2000UL) != 0) clearMask |= 0x08UL;
        if ((errorState & 0x4000UL) != 0) clearMask |= 0x10UL;

        if (clearMask != 0) {
            WRITE_REGISTER_ULONG(clrerr, clearMask);
        }
        WRITE_REGISTER_ULONG(errs, errorState);
    }

    /*
     * Legacy FUN_000108D6 performs an immediate source-specific acknowledge
     * for transfer-completion bit 0 before it queues deferred processing.
     *
     * FUN_00014847 is constructed at main+0x1E0 and stores BAR0 IIMCL
     * (offset 0x048) at subobject+0x1D8, i.e. main+0x3B8.  The ISR's bit-0
     * branch writes zero through exactly main+0x3B8.  Mirror that write here
     * before recording/acknowledging INTST, rather than waiting for the
     * synchronous acquisition thread's later cleanup.
     */
    if ((status & 0x01UL) != 0) {
        iimcl = (volatile ULONG*)(
            devExt->Bar[0] + LECS65_BAR0_IIMCL);
        WRITE_REGISTER_ULONG(iimcl, 0UL);
    }

    /*
     * The same legacy ISR performs a second, source-specific acknowledge for
     * board-side interrupt sources 2..5 through BAR1 CLRIRQ.
     *
     * FUN_00014847 maps acquisition-subobject +0x200 to
     * BAR1 +0x008 ("CLRIRQ"). Because the acquisition subobject lives at
     * main+0x1E0, original ISR writes through main+0x3E0:
     *
     *   INTST 0x04 -> CLRIRQ 1
     *   INTST 0x08 -> CLRIRQ 2
     *   INTST 0x10 -> CLRIRQ 4
     *   INTST 0x20 -> CLRIRQ 8
     *
     * These writes happen before the common INTST write-back acknowledge.
     * Omitting them leaves the underlying board source asserted and causes
     * the CFDC2180 command-status event to retrigger continuously.
     */
    clrirq = (volatile ULONG*)(
        devExt->Bar[1] + LECS65_BAR1_CLRIRQ);

    if ((status & 0x04UL) != 0) {
        WRITE_REGISTER_ULONG(clrirq, 1UL);
    }
    if ((status & 0x08UL) != 0) {
        WRITE_REGISTER_ULONG(clrirq, 2UL);
    }
    if ((status & 0x10UL) != 0) {
        WRITE_REGISTER_ULONG(clrirq, 4UL);
    }
    if ((status & 0x20UL) != 0) {
        WRITE_REGISTER_ULONG(clrirq, 8UL);
    }

    /*
     * Legacy FUN_000108D6 accumulates every enabled interrupt source in a
     * pending bitmap before it acknowledges the hardware and queues the DPC.
     * Coalesce multiple interrupts safely when one DPC is already queued.
     */
    InterlockedOr(
        (volatile LONG*)&devExt->InterruptPendingShadow,
        (LONG)status);

    /*
     * Legacy hardware uses write-back-to-acknowledge semantics for INTST.
     * Only acknowledge sources that this replacement driver explicitly owns.
     */
    WRITE_REGISTER_ULONG(intst, status);

    /*
     * Original FUN_000108D6 waits 1 us after acknowledging an ERRS IRQ.
     * If INTST bit 1 is still set and ERRS is unchanged, it widens the
     * cached ERRM mask with those error bits and marks bit 31 of the
     * sticky software latch. This is a genuine second status producer
     * (original 0x10A67), not a fabricated constant/error-code mapping.
     */
    if ((status & 0x02UL) != 0) {
        KeStallExecutionProcessor(1);
        if ((READ_REGISTER_ULONG(intst) & 0x02UL) != 0 &&
            READ_REGISTER_ULONG(errs) == errorState) {
            ULONG previousMask = (ULONG)InterlockedOr(
                &devExt->LegacyErrmShadow,
                (LONG)errorState);
            volatile ULONG* errm = (volatile ULONG*)(
                devExt->Bar[0] + LECS65_BAR0_ERRM);

            WRITE_REGISTER_ULONG(errm, previousMask | errorState);
            InterlockedOr(
                &devExt->LegacyErrorStatusLatch,
                (LONG)0x80000000UL);
        }
    }

    /*
     * The original ISR queues deferred processing for every accepted source,
     * not only acquisition-completion bit 0. This is required for the
     * CFDC2180/CFDC218C user events that wake XStream's acquisition control
     * threads before any CFDC2124/CFDC2138 request exists.
     */
    /* Publish physical evidence only after the existing IRQ acknowledgement.
     * A software-dispatched DPC cannot consume an early marker. */
    if ((status & 0x01UL) != 0) {
        ULONGLONG generation = (ULONGLONG)InterlockedCompareExchange64(
            &devExt->DmaActiveGeneration, 0, 0);
        /* As in the original, a board error in the same interrupt does not
         * revoke the completion. The client gets the data and learns of the
         * error through CFDC218C and CFDC2194. A board that no longer answers
         * reads as all ones; that is no completion. */
        if (generation != 0) {
            if (errorState == 0xFFFFFFFFUL) {
                (void)LecDmaCompletionFinishWait(&devExt->DmaCompletion,
                    generation, FALSE);
            } else {
                (void)LecDmaCompletionObservePhysicalIrq(
                    &devExt->DmaCompletion, generation);
            }
        }
    }
    KeInsertQueueDpc(
        &devExt->InterruptDpc,
        NULL,
        NULL);

    return TRUE;
}

VOID
LecInterruptDpc(
    _In_ PKDPC Dpc,
    _In_opt_ PVOID DeferredContext,
    _In_opt_ PVOID SystemArgument1,
    _In_opt_ PVOID SystemArgument2
    )
{
    PLECS65_DEVICE_EXTENSION devExt =
        (PLECS65_DEVICE_EXTENSION)DeferredContext;
    ULONG pending;

    UNREFERENCED_PARAMETER(Dpc);
    UNREFERENCED_PARAMETER(SystemArgument1);
    UNREFERENCED_PARAMETER(SystemArgument2);

    /*
     * Recovered legacy DPC mapping:
     *
     *   INTST 0x01 -> selected acquisition transfer completion event
     *   INTST 0x02 -> CFDC218C event
     *   INTST 0x04,
     *         0x10,
     *         0x20 -> CFDC2180 event
     *   INTST 0x08 -> read/clear BAR1 HWInt, latch its 16-bit enabled
     *                 command mask, wake CFDC2180 for nonzero HWInt.
     *
     * FUN_00011390 calls FUN_000176A2(transport, &hwIntWord).
     * Ghidra's C decompiler misses the stack out-parameter and misleadingly
     * displays the following FUN_000157A6(this, hwIntWord) as a zero input.
     * Raw assembly at 0x114A2..0x114C8 proves the actual value is passed.
     *
     * The separate internal RX_CONTROL-ready event is not required by the
     * replacement's existing bounded synchronous receive polling.
     */
    pending = (ULONG)InterlockedExchange(
        (volatile LONG*)&devExt->InterruptPendingShadow,
        0);

    if ((pending & 0x03UL) == 0x03UL) {
        LecTrace(
            "IRQ: completion together with a board error, ERRS latch=0x%08lX\n",
            (ULONG)devExt->LegacyErrorStatusLatch);
    }

    {
        PLECS65_TRANSFER transfer;
        KeAcquireSpinLockAtDpcLevel(&devExt->DmaCompletionLock);
        transfer = (PLECS65_TRANSFER)devExt->CurrentTransfer;
        /* Software CFDC2400 pending bits alone cannot signal a mapped
         * transfer. Other legacy pending bits retain their original ABI. */
        if (transfer != NULL &&
            LecDmaCompletionConsumeSignal(&devExt->DmaCompletion,
                (ULONGLONG)devExt->DmaActiveGeneration)) {
            KeSetEvent(&transfer->CompletionEvent, IO_NO_INCREMENT, FALSE);
        }
        KeReleaseSpinLockFromDpcLevel(&devExt->DmaCompletionLock);
    }

    if ((pending & (0x02UL | 0x04UL | 0x10UL | 0x20UL)) != 0) {
        KeAcquireSpinLockAtDpcLevel(&devExt->LegacyEventLock);

        /*
         * The legacy command-status object has a 16-bit enabled mask and a
         * sticky 16-bit pending mask. FUN_00011390 latches these command bits
         * from the corresponding hardware interrupt sources before waking the
         * CFDC2180 event:
         *
         *   INTST 0x04 -> command pending 0x0080
         *   INTST 0x10 -> command pending 0x0800
         *   INTST 0x20 -> command pending 0x0100
         *
         * Only bits enabled through family-0 opcode 0x85 become pending.
         */
        if ((pending & 0x04UL) != 0) {
            devExt->LegacyCommandPendingMask |=
                (USHORT)(devExt->LegacyCommandEnableMask & 0x0080U);
        }
        if ((pending & 0x10UL) != 0) {
            devExt->LegacyCommandPendingMask |=
                (USHORT)(devExt->LegacyCommandEnableMask & 0x0800U);
        }
        if ((pending & 0x20UL) != 0) {
            devExt->LegacyCommandPendingMask |=
                (USHORT)(devExt->LegacyCommandEnableMask & 0x0100U);
        }

        if ((pending & 0x02UL) != 0 &&
            devExt->LegacyEvent1 != NULL) {
            KeSetEvent(
                devExt->LegacyEvent1,
                IO_NO_INCREMENT,
                FALSE);
        }

        if ((pending & (0x04UL | 0x10UL | 0x20UL)) != 0 &&
            devExt->LegacyEvent0 != NULL) {
            KeSetEvent(
                devExt->LegacyEvent0,
                IO_NO_INCREMENT,
                FALSE);
        }

        KeReleaseSpinLockFromDpcLevel(&devExt->LegacyEventLock);
    }

    /*
     * Legacy INTST source 0x08 is also an asynchronous command-status path.
     * FUN_000176A2 reads BAR1 HWInt (0x410), returns its low 16 bits through
     * a stack out-parameter, and clears the register by writing zero only
     * when nonzero. FUN_00011390 then latches (HWInt & enabledMask) and wakes
     * CFDC2180 (FUN_00010816), independent of the separate RX-ready event.
     *
     * In particular, the original ProBus insertion trace receives HWInt
     * 0x0200 here. Do not synthesize probe presence without real hardware
     * input, and do not repeatedly poll HWInt from this DPC.
     */
    if ((pending & 0x08UL) != 0 && !devExt->DmaHardwareUnavailable &&
        devExt->Bar[1] != NULL &&
        devExt->BarLength[1] >= LECS65_BAR1_HWINT + sizeof(ULONG)) {
        volatile ULONG* hwInt = (volatile ULONG*)(
            devExt->Bar[1] + LECS65_BAR1_HWINT);
        USHORT commandBits = (USHORT)READ_REGISTER_ULONG(hwInt);

        if (commandBits != 0) {
            WRITE_REGISTER_ULONG(hwInt, 0UL);

            KeAcquireSpinLockAtDpcLevel(&devExt->LegacyEventLock);
            devExt->LegacyCommandPendingMask |=
                (USHORT)(commandBits & devExt->LegacyCommandEnableMask);

            if (devExt->LegacyEvent0 != NULL) {
                KeSetEvent(
                    devExt->LegacyEvent0,
                    IO_NO_INCREMENT,
                    FALSE);
            }
            KeReleaseSpinLockFromDpcLevel(&devExt->LegacyEventLock);
        }
    }
}

/*
 * Original CFDC2400 (FUN_00012EDE) copies a caller DWORD into
 * DAT_0001CE1C, ORs it into DAT_0001CE10 under interrupt
 * synchronization (LAB_00012EC2), then calls the *derived hardware
 * subobject* virtual slot +0x24 (table 0x1C62C, entry 0x1C650).
 * The actual slot points to thunk 0x114F2, which adjusts this by
 * -0x1E0 and directly invokes original DPC dispatcher FUN_00011390.
 *
 * Invoke the existing replacement DPC processing immediately, not
 * KeInsertQueueDpc: that would change the observable timing. Its event
 * spin-lock operations require DISPATCH_LEVEL, so temporarily raise
 * IRQL if DeviceControl was entered below that level. Never invent
 * BAR writes or a hardware interrupt to implement this request.
 *
 * A zero mask still runs the pending dispatcher, exactly as the
 * original unconditional post-callback virtual call does. A nonzero
 * mask is software interrupt injection, not a passive query.
 */
NTSTATUS
LecInjectLegacyPendingAndDispatch(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ ULONG PendingMask
    )
{
    KIRQL callerIrql = KeGetCurrentIrql();
    KIRQL previousIrql = callerIrql;
    BOOLEAN raisedIrql = FALSE;

    if (callerIrql > DISPATCH_LEVEL) {
        return STATUS_INVALID_DEVICE_STATE;
    }

    (VOID)InterlockedOr(
        (volatile LONG*)&DevExt->InterruptPendingShadow,
        (LONG)PendingMask);

    if (callerIrql < DISPATCH_LEVEL) {
        previousIrql = KeRaiseIrqlToDpcLevel();
        raisedIrql = TRUE;
    }

    LecInterruptDpc(
        &DevExt->InterruptDpc,
        DevExt,
        NULL,
        NULL);

    if (raisedIrql) {
        KeLowerIrql(previousIrql);
    }

    return STATUS_SUCCESS;
}

NTSTATUS
LecConnectInterrupt(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt
    )
{
    NTSTATUS status;

    if (DevExt->InterruptConnected) {
        return STATUS_SUCCESS;
    }

    if (DevExt->InterruptVector == 0) {
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }

    status = IoConnectInterrupt(
        &DevExt->InterruptObject,
        LecInterruptService,
        DevExt,
        NULL,
        DevExt->InterruptVector,
        DevExt->InterruptIrql,
        DevExt->InterruptSynchronizeIrql,
        DevExt->InterruptMode,
        DevExt->InterruptShareVector,
        DevExt->InterruptAffinity,
        FALSE);

    if (NT_SUCCESS(status)) {
        DevExt->InterruptConnected = TRUE;
        LecTrace(
            "IRQ connected: vector=%lu irql=%u sync=%u affinity=%p mode=%u shared=%u\n",
            DevExt->InterruptVector,
            DevExt->InterruptIrql,
            DevExt->InterruptSynchronizeIrql,
            (PVOID)DevExt->InterruptAffinity,
            (ULONG)DevExt->InterruptMode,
            DevExt->InterruptShareVector);
    }
    else {
        LecTrace(
            "IRQ connect failed: 0x%08X\n",
            status);
    }

    return status;
}

static
BOOLEAN
LecMaskInterruptsSynchronized(
    _In_ PVOID Context
    )
{
    PLECS65_DEVICE_EXTENSION devExt = (PLECS65_DEVICE_EXTENSION)Context;

    InterlockedExchange(
        (volatile LONG*)&devExt->InterruptEnableShadow,
        0);
    WRITE_REGISTER_ULONG(
        (volatile ULONG*)(devExt->Bar[0] + LECS65_BAR0_INTEN),
        0UL);

    /* The write is posted. Reading INTST forces it to the board, so the
     * interrupt line is released before the handler is gone. */
    (VOID)READ_REGISTER_ULONG(
        (volatile ULONG*)(devExt->Bar[0] + LECS65_BAR0_INTST));
    return TRUE;
}

/*
 * The original writes INTEN = 0 before it removes or powers down the device. Without this
 * write a source that is still enabled can hold the level-triggered line after
 * the handler was disconnected. It masks interrupts only and does not stop DMA.
 *
 * IOCTLs are drained, so nothing enables a source again. A device that is gone
 * or powered down is not touched.
 */
VOID
LecMaskHardwareInterrupts(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt
    )
{
    ULONG previous = DevExt->InterruptEnableShadow;

    if (DevExt->Bar[0] == NULL ||
        DevExt->BarLength[0] < LECS65_BAR0_INTEN + sizeof(ULONG) ||
        DevExt->DmaHardwareUnavailable) {
        return;
    }

    if (DevExt->InterruptConnected &&
        DevExt->InterruptObject != NULL) {
        (VOID)KeSynchronizeExecution(
            DevExt->InterruptObject,
            LecMaskInterruptsSynchronized,
            DevExt);
    }
    else {
        (VOID)LecMaskInterruptsSynchronized(DevExt);
    }

    LecTrace("IRQ masked: INTEN 0x%08lX -> 0\n", previous);
}

VOID
LecDisconnectInterrupt(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt
    )
{
    LecMaskHardwareInterrupts(DevExt);

    if (DevExt->InterruptConnected &&
        DevExt->InterruptObject != NULL) {
        IoDisconnectInterrupt(DevExt->InterruptObject);
        DevExt->InterruptObject = NULL;
        DevExt->InterruptConnected = FALSE;
        DevExt->InterruptEnableShadow = 0;
        InterlockedExchange(
            (volatile LONG*)&DevExt->InterruptPendingShadow,
            0);
        InterlockedExchange(&DevExt->LegacyErrorStatusLatch, 0);
        InterlockedExchange(&DevExt->LegacyErrmShadow, (LONG)0xFFFFFFFFUL);
        LecTrace("IRQ disconnected\n");
    }
}

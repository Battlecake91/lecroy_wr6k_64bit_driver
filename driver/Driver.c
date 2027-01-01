#include "LecS65Drv.h"
#include <stdarg.h>

const GUID g_LecS65InterfaceGuids[LECS65_INTERFACE_COUNT] = {
    /*
     * Passive original-XStream tracing established five distinct interface
     * GUIDs. The 958695A4 interface is the main acquisition/control endpoint;
     * omitting it caused XStream to select a different startup path.
     */
    { 0x958695a4, 0x693a, 0x435e, { 0x82, 0x97, 0x66, 0xf8, 0x05, 0xd8, 0xe4, 0x6a } },
    { 0x7ac34be9, 0xf766, 0x4f15, { 0x9e, 0x88, 0x85, 0x4b, 0xa5, 0xe2, 0x14, 0x6e } },
    { 0x8d1103b8, 0x5bf4, 0x4b5c, { 0xb2, 0x1e, 0xee, 0xaa, 0xce, 0x97, 0xd4, 0x18 } },
    { 0x9007c2bc, 0xedfd, 0x4f2f, { 0xa0, 0x59, 0xdf, 0x11, 0x31, 0xcb, 0x1a, 0xe5 } },
    { 0xfc5df040, 0xd6cd, 0x4ba0, { 0xb5, 0xe0, 0x25, 0x61, 0x97, 0x29, 0x63, 0xa2 } }
};

VOID
LecTrace(
    _In_z_ _Printf_format_string_ PCSTR Format,
    ...
    )
{
    va_list args;

    va_start(args, Format);
    vDbgPrintExWithPrefix(
        "[LecS65x64] ",
        DPFLTR_IHVDRIVER_ID,
        DPFLTR_ERROR_LEVEL,
        Format,
        args);
    va_end(args);
}

VOID
LecHexDump(
    _In_reads_bytes_opt_(Length) const UCHAR* Buffer,
    _In_ ULONG Length
    )
{
    static const CHAR Hex[] = "0123456789ABCDEF";
    ULONG offset;
    ULONG limit;

    if (Buffer == NULL || Length == 0) {
        return;
    }

    limit = min(Length, 64UL);

    for (offset = 0; offset < limit; offset += 16) {
        CHAR line[80];
        ULONG pos = 0;
        ULONG i;

        line[pos++] = ' ';
        line[pos++] = ' ';
        line[pos++] = Hex[(offset >> 12) & 0x0F];
        line[pos++] = Hex[(offset >> 8) & 0x0F];
        line[pos++] = Hex[(offset >> 4) & 0x0F];
        line[pos++] = Hex[offset & 0x0F];
        line[pos++] = ' ';
        line[pos++] = ':';

        for (i = 0; i < 16 && (offset + i) < limit; ++i) {
            UCHAR value = Buffer[offset + i];
            line[pos++] = ' ';
            line[pos++] = Hex[(value >> 4) & 0x0F];
            line[pos++] = Hex[value & 0x0F];
        }

        line[pos] = '\0';
        LecTrace("%s\n", line);
    }

    if (Length > limit) {
        LecTrace("  ... %lu more bytes\n", Length - limit);
    }
}

NTSTATUS
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath
    )
{
    ULONG i;

    UNREFERENCED_PARAMETER(RegistryPath);

    LecTrace("DriverEntry: native x64 bring-up driver, legacy build emulation=%lu\n",
        LECS65_LEGACY_DRIVER_BUILD);

    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; ++i) {
        DriverObject->MajorFunction[i] = LecS65PassThrough;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = LecS65Create;
    DriverObject->MajorFunction[IRP_MJ_CLEANUP] = LecS65Cleanup;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = LecS65Close;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = LecS65DeviceControl;
    DriverObject->MajorFunction[IRP_MJ_PNP] = LecS65Pnp;
    DriverObject->MajorFunction[IRP_MJ_POWER] = LecS65Power;

    DriverObject->DriverExtension->AddDevice = LecS65AddDevice;
    DriverObject->DriverUnload = LecS65Unload;

    return STATUS_SUCCESS;
}

NTSTATUS
LecS65AddDevice(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PDEVICE_OBJECT PhysicalDeviceObject
    )
{
    UNICODE_STRING deviceName;
    UNICODE_STRING deviceSddl;
    PDEVICE_OBJECT deviceObject = NULL;
    PLECS65_DEVICE_EXTENSION devExt;
    NTSTATUS status;
    ULONG i;

    RtlInitUnicodeString(&deviceName, LECS65_DEVICE_NAME);
    RtlInitUnicodeString(&deviceSddl, LECS65_DEVICE_SDDL);

    status = IoCreateDeviceSecure(
        DriverObject,
        sizeof(LECS65_DEVICE_EXTENSION),
        &deviceName,
        FILE_DEVICE_UNKNOWN,
        FILE_DEVICE_SECURE_OPEN,
        FALSE,
        &deviceSddl,
        NULL,
        &deviceObject);

    if (!NT_SUCCESS(status)) {
        LecTrace("AddDevice: IoCreateDeviceSecure failed 0x%08X\n", status);
        return status;
    }

    devExt = (PLECS65_DEVICE_EXTENSION)deviceObject->DeviceExtension;
    RtlZeroMemory(devExt, sizeof(*devExt));
    /* Original BAR0 ERRM register wrapper starts with cached 0xFFFFFFFF. */
    devExt->LegacyErrmShadow = (LONG)0xFFFFFFFFUL;
    KeInitializeMutex(&devExt->DallasMutex, 0);
    KeInitializeMutex(&devExt->TransferMutex, 0);
    IoInitializeRemoveLock(&devExt->RemoveLock, LECS65_TAG, 0, 0);
    ExInitializeRundownProtection(&devExt->IoRundown);
    KeInitializeMutex(&devExt->IoLifecycleMutex, 0);
    KeInitializeEvent(&devExt->IoClosingEvent, NotificationEvent, FALSE);
    KeInitializeSpinLock(&devExt->DmaCompletionLock);
    LecDmaCompletionInitialize(&devExt->DmaCompletion);
    InitializeListHead(&devExt->TransferList);
    devExt->NextTransferToken = 0;
    devExt->CurrentTransfer = NULL;
    KeInitializeDpc(&devExt->InterruptDpc, LecInterruptDpc, devExt);
    KeInitializeSpinLock(&devExt->LegacyEventLock);
    KeInitializeSpinLock(&devExt->TraceLock);

    devExt->Self = deviceObject;
    devExt->PhysicalDeviceObject = PhysicalDeviceObject;

    devExt->PowerUpWorkItem = IoAllocateWorkItem(deviceObject);
    if (devExt->PowerUpWorkItem == NULL) {
        LecTrace("AddDevice: IoAllocateWorkItem failed\n");
        IoDeleteDevice(deviceObject);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    devExt->LowerDeviceObject = IoAttachDeviceToDeviceStack(deviceObject, PhysicalDeviceObject);
    if (devExt->LowerDeviceObject == NULL) {
        LecTrace("AddDevice: IoAttachDeviceToDeviceStack failed\n");
        IoFreeWorkItem(devExt->PowerUpWorkItem);
        IoDeleteDevice(deviceObject);
        return STATUS_NO_SUCH_DEVICE;
    }

    deviceObject->Flags |= DO_POWER_PAGABLE;

    for (i = 0; i < LECS65_INTERFACE_COUNT; ++i) {
        status = IoRegisterDeviceInterface(
            PhysicalDeviceObject,
            &g_LecS65InterfaceGuids[i],
            NULL,
            &devExt->InterfaceLink[i]);

        if (NT_SUCCESS(status)) {
            devExt->InterfaceRegistered[i] = TRUE;
            LecTrace("AddDevice: interface[%lu] registered: %wZ\n",
                i, &devExt->InterfaceLink[i]);
        }
        else {
            LecTrace("AddDevice: interface[%lu] registration failed 0x%08X\n",
                i, status);
        }
    }

    /*
     * Do NOT publish \\.\ALADDINAcqDriver0.
     *
     * Passive tracing of the original 32-bit system proves that XStream first
     * probes this legacy DOS name and expects the open to fail with
     * STATUS_OBJECT_NAME_NOT_FOUND. It then falls back to the
     * {958695A4-693A-435E-8297-66F805D8E46A} PnP interface, which is where the
     * original driver receives CFDC2110/acquisition traffic.
     *
     * Publishing the DOS alias on x64 changed XStream's control path and sent
     * the main IOCTL stream through an endpoint that does not exist on the
     * reference installation.
     */
    devExt->SymbolicLinkCreated = FALSE;
    LecTrace("AddDevice: legacy DOS alias intentionally not published\n");

    deviceObject->Flags &= ~DO_DEVICE_INITIALIZING;

    LecTrace("AddDevice: PDO=%p FDO=%p lower=%p\n",
        PhysicalDeviceObject, deviceObject, devExt->LowerDeviceObject);

    return STATUS_SUCCESS;
}

VOID
LecS65Unload(
    _In_ PDRIVER_OBJECT DriverObject
    )
{
    UNREFERENCED_PARAMETER(DriverObject);
    LecTrace("Unload\n");
}

/* Close admission before draining; the lifecycle mutex serializes STOP,
 * power-down, power-up and START. No wait is performed with an IOCTL rundown
 * reference. Resume is TRUE for a power-down that a power-up may undo. */
VOID
LecCloseIoAdmission(PLECS65_DEVICE_EXTENSION DevExt, BOOLEAN Resume)
{
    BOOLEAN wasOpen;

    KeWaitForSingleObject(&DevExt->IoLifecycleMutex, Executive, KernelMode, FALSE, NULL);
    wasOpen = InterlockedExchange(&DevExt->IoAdmissionOpen, 0) != 0;
    DevExt->ResumePending = Resume && (wasOpen || DevExt->ResumePending);
    /* A client-chosen legacy wait must not hold up STOP, REMOVE or power-down. */
    KeSetEvent(&DevExt->IoClosingEvent, IO_NO_INCREMENT, FALSE);
    if (!DevExt->IoRundownClosed) {
        ExWaitForRundownProtectionRelease(&DevExt->IoRundown);
        DevExt->IoRundownClosed = TRUE;
    }
    KeReleaseMutex(&DevExt->IoLifecycleMutex, FALSE);
}

VOID
LecOpenIoAdmission(PLECS65_DEVICE_EXTENSION DevExt)
{
    KeWaitForSingleObject(&DevExt->IoLifecycleMutex, Executive, KernelMode, FALSE, NULL);
    if (!DevExt->DmaUnknownActive && !DevExt->DmaHardwareUnavailable) {
        if (DevExt->IoRundownClosed) {
            ExReInitializeRundownProtection(&DevExt->IoRundown);
            DevExt->IoRundownClosed = FALSE;
        }
        KeClearEvent(&DevExt->IoClosingEvent);
        InterlockedExchange(&DevExt->IoAdmissionOpen, 1);
    }
    KeReleaseMutex(&DevExt->IoLifecycleMutex, FALSE);
}

/* A program can be suspended at any time, for example before sleep. The critical
 * region delays that until the request is done. A thread suspended in the middle
 * would keep the rundown reference, and a power-down or STOP would hang. */
BOOLEAN
LecEnterIoctl(PLECS65_DEVICE_EXTENSION DevExt)
{
    KeEnterCriticalRegion();
    if (DevExt->IoAdmissionOpen && !DevExt->DmaUnknownActive &&
        ExAcquireRundownProtection(&DevExt->IoRundown)) {
        if (DevExt->IoAdmissionOpen && !DevExt->DmaUnknownActive &&
            !DevExt->DmaHardwareUnavailable) {
            return TRUE;
        }
        ExReleaseRundownProtection(&DevExt->IoRundown);
    }
    KeLeaveCriticalRegion();
    return FALSE;
}

VOID
LecLeaveIoctl(PLECS65_DEVICE_EXTENSION DevExt)
{
    ExReleaseRundownProtection(&DevExt->IoRundown);
    KeLeaveCriticalRegion();
}

NTSTATUS
LecS65PassThrough(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PLECS65_DEVICE_EXTENSION devExt = DeviceObject->DeviceExtension;
    NTSTATUS status = IoAcquireRemoveLock(&devExt->RemoveLock, Irp);
    if (!NT_SUCCESS(status)) {
        Irp->IoStatus.Status = status;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return status;
    }
    if (devExt->LowerDeviceObject == NULL) {
        IoReleaseRemoveLock(&devExt->RemoveLock, Irp);
        Irp->IoStatus.Status = STATUS_INVALID_DEVICE_STATE;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_INVALID_DEVICE_STATE;
    }
    return LecForwardLockedIrp(devExt, Irp, FALSE);
}

NTSTATUS
LecS65Create(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PLECS65_DEVICE_EXTENSION devExt = DeviceObject->DeviceExtension;
    NTSTATUS status = IoAcquireRemoveLock(&devExt->RemoveLock, Irp);
    if (NT_SUCCESS(status)) {
        LONGLONG count = InterlockedIncrement64(&devExt->CreateCount);
        LecTrace("CREATE: pid=%p requestor=%s started=%u count=%lld\n",
            PsGetCurrentProcessId(), Irp->RequestorMode == UserMode ? "user" : "kernel",
            devExt->Started, count);
        status = devExt->Removed ? STATUS_DELETE_PENDING : STATUS_SUCCESS;
        IoReleaseRemoveLock(&devExt->RemoveLock, Irp);
    }
    Irp->IoStatus.Status = status;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

/* The last handle to this file object is closed. Requests may still run. */
NTSTATUS
LecS65Cleanup(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PLECS65_DEVICE_EXTENSION devExt = DeviceObject->DeviceExtension;
    NTSTATUS status = IoAcquireRemoveLock(&devExt->RemoveLock, Irp);
    if (NT_SUCCESS(status)) {
        LecReleaseClientEvents(devExt, IoGetCurrentIrpStackLocation(Irp)->FileObject);
        LecReleaseTransfersForFile(devExt, IoGetCurrentIrpStackLocation(Irp)->FileObject);
        IoReleaseRemoveLock(&devExt->RemoveLock, Irp);
    }
    Irp->IoStatus.Status = status;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

/* No request of this file object is left. Catches a registration that was
 * still running during cleanup. */
NTSTATUS
LecS65Close(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PLECS65_DEVICE_EXTENSION devExt = DeviceObject->DeviceExtension;
    NTSTATUS status = IoAcquireRemoveLock(&devExt->RemoveLock, Irp);
    if (NT_SUCCESS(status)) {
        LONGLONG count = InterlockedIncrement64(&devExt->CloseCount);
        LecTrace("CLOSE: pid=%p count=%lld\n", PsGetCurrentProcessId(), count);
        LecReleaseTransfersForFile(devExt, IoGetCurrentIrpStackLocation(Irp)->FileObject);
        IoReleaseRemoveLock(&devExt->RemoveLock, Irp);
    }
    Irp->IoStatus.Status = status;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return status;
}

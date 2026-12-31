#include "LecS65Drv.h"

/*
 * Power management. This driver is the power policy owner of its device stack:
 * it requests the device power change that belongs to a system power change.
 *
 * Sleep takes the supply voltage from the board and with it every register
 * value. The board is drained and masked before, and set up again afterwards
 * with the sequence of the original driver.
 *
 * Windows sends one system power IRP at a time, and the next device power IRP
 * only after the last one is complete. SystemPowerIrp and PowerUpIrp rely on it.
 */

/*
 * After sleep the board needs time, in two steps. PCI.SYS compares its identity once
 * for each D0 request and failed the first one after 90 ms with
 * STATUS_NO_SUCH_DEVICE. The second one, 350 ms after the wake, succeeded, but START
 * bit 0 did not stay set yet. Both steps are repeated.
 */
#define LECS65_POWER_UP_RETRIES 40
#define LECS65_START_RETRIES 40
#define LECS65_POWER_UP_RETRY_MS 250

/*
 * Drain, then mask the board while it still answers. Resume says that a later
 * power-up may set it up again. Only START reopens a device after a shutdown.
 */
static
VOID
LecPowerDown(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ BOOLEAN Resume
    )
{
    LecCloseIoAdmission(DevExt, Resume);

    if (!DevExt->DmaHardwareUnavailable) {
        DevExt->ResumeInterruptMask = DevExt->InterruptEnableShadow;
        LecMaskHardwareInterrupts(DevExt);
        InterlockedExchange(&DevExt->DmaHardwareUnavailable, 1);
    }

    /* A DPC that is still queued may read a board register. */
    KeFlushQueuedDpcs();
}

static
VOID
LecPowerUpDelay(
    VOID
    )
{
    LARGE_INTEGER interval;

    interval.QuadPart = -10000LL * LECS65_POWER_UP_RETRY_MS;
    (VOID)KeDelayExecutionThread(KernelMode, FALSE, &interval);
}

/* PASSIVE_LEVEL, with the device back in D0. */
static
VOID
LecPowerUp(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt
    )
{
    NTSTATUS status = STATUS_DEVICE_NOT_READY;
    ULONG retries = LECS65_START_RETRIES;

    /*
     * Held while the board is touched. STOP and REMOVE close the admission first,
     * so they wait here before they unmap the registers. If they came first, also
     * between two attempts, ResumePending is clear.
     */
    KeWaitForSingleObject(&DevExt->IoLifecycleMutex, Executive, KernelMode, FALSE, NULL);
    while (DevExt->ResumePending && DevExt->Started && !DevExt->DmaUnknownActive &&
        retries != 0 && !NT_SUCCESS(LecStartBoard(DevExt))) {
        retries--;
        KeReleaseMutex(&DevExt->IoLifecycleMutex, FALSE);
        LecPowerUpDelay();
        KeWaitForSingleObject(&DevExt->IoLifecycleMutex, Executive, KernelMode, FALSE, NULL);
    }

    if (DevExt->ResumePending && DevExt->Started && !DevExt->DmaUnknownActive) {
        status = LecRunLegacyStartupProbe(DevExt);
        if (NT_SUCCESS(status)) {
            status = LecRestoreHardwareState(DevExt);
        }
        if (NT_SUCCESS(status)) {
            DevExt->ResumePending = FALSE;
            LecOpenIoAdmission(DevExt);
        }
    }
    KeReleaseMutex(&DevExt->IoLifecycleMutex, FALSE);

    /* After a failure requests stay refused until the next power-up or START. */
    LecTrace("POWER: board set up again, status=0x%08X\n", status);
}

static
VOID
LecPowerUpWorker(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_opt_ PVOID Context
    )
{
    PLECS65_DEVICE_EXTENSION devExt = DeviceObject->DeviceExtension;
    PIRP irp = devExt->PowerUpIrp;

    UNREFERENCED_PARAMETER(Context);

    if (NT_SUCCESS(irp->IoStatus.Status)) {
        POWER_STATE state;

        state.DeviceState = PowerDeviceD0;
        (VOID)PoSetPowerState(DeviceObject, DevicePowerState, state);
        LecPowerUp(devExt);
    }

    PoStartNextPowerIrp(irp);
    IoReleaseRemoveLock(&devExt->RemoveLock, irp);
    IoCompleteRequest(irp, IO_NO_INCREMENT);
}

/* The lower drivers finished D0. Setting up the board needs PASSIVE_LEVEL. */
static
NTSTATUS
LecDevicePoweredUp(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PIRP Irp,
    _In_ PVOID Context
    )
{
    PLECS65_DEVICE_EXTENSION devExt = Context;

    UNREFERENCED_PARAMETER(DeviceObject);

    devExt->PowerUpIrp = Irp;
    IoQueueWorkItem(devExt->PowerUpWorkItem, LecPowerUpWorker, DelayedWorkQueue, NULL);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

static
VOID
LecPowerUpRetryWorker(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_opt_ PVOID Context
    );

/* The device power change is complete. Continue the system power IRP. */
static
VOID
LecDevicePowerDone(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ UCHAR MinorFunction,
    _In_ POWER_STATE PowerState,
    _In_opt_ PVOID Context,
    _In_ PIO_STATUS_BLOCK IoStatus
    )
{
    PLECS65_DEVICE_EXTENSION devExt = Context;
    PIRP irp = devExt->SystemPowerIrp;

    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(MinorFunction);

    LecTrace("POWER: device state D%u status=0x%08X\n",
        (ULONG)PowerState.DeviceState - PowerDeviceD0, IoStatus->Status);

    /* The system power IRP stays held, so no new power change can start. */
    if (PowerState.DeviceState == PowerDeviceD0 && !NT_SUCCESS(IoStatus->Status) &&
        devExt->ResumePending && devExt->PowerUpRetries != 0) {
        devExt->PowerUpRetries--;
        IoQueueWorkItem(devExt->PowerUpWorkItem, LecPowerUpRetryWorker, DelayedWorkQueue, NULL);
        return;
    }

    devExt->SystemPowerIrp = NULL;
    PoStartNextPowerIrp(irp);
    if (PowerState.DeviceState != PowerDeviceD0) {
        (VOID)LecForwardLockedIrp(devExt, irp, TRUE);
        return;
    }

    /* Also if the board is lost. The client then reports an error. */
    LecSignalLegacyResume(devExt);
    IoReleaseRemoveLock(&devExt->RemoveLock, irp);
    IoCompleteRequest(irp, IO_NO_INCREMENT);
}

static
NTSTATUS
LecRequestDevicePower(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ PIRP SystemIrp,
    _In_ DEVICE_POWER_STATE DeviceState
    )
{
    POWER_STATE state;
    NTSTATUS status;

    state.DeviceState = DeviceState;
    DevExt->SystemPowerIrp = SystemIrp;
    status = PoRequestPowerIrp(
        DevExt->PhysicalDeviceObject,
        IRP_MN_SET_POWER,
        state,
        LecDevicePowerDone,
        DevExt,
        NULL);
    if (!NT_SUCCESS(status)) {
        DevExt->SystemPowerIrp = NULL;
        LecTrace("POWER: device power request failed 0x%08X\n", status);
    }
    return status;
}

static
VOID
LecPowerUpRetryWorker(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_opt_ PVOID Context
    )
{
    PLECS65_DEVICE_EXTENSION devExt = DeviceObject->DeviceExtension;
    PIRP irp = devExt->SystemPowerIrp;

    UNREFERENCED_PARAMETER(Context);

    LecPowerUpDelay();
    if (!NT_SUCCESS(LecRequestDevicePower(devExt, irp, PowerDeviceD0))) {
        LecSignalLegacyResume(devExt);
        PoStartNextPowerIrp(irp);
        IoReleaseRemoveLock(&devExt->RemoveLock, irp);
        IoCompleteRequest(irp, IO_NO_INCREMENT);
    }
}

/*
 * The system works again. As in the original, its power IRP is held until the
 * device power change is complete. Requests that come earlier are refused.
 */
static
NTSTATUS
LecSystemWorking(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PIRP Irp,
    _In_ PVOID Context
    )
{
    PLECS65_DEVICE_EXTENSION devExt = Context;

    UNREFERENCED_PARAMETER(DeviceObject);

    devExt->PowerUpRetries = LECS65_POWER_UP_RETRIES;
    if (NT_SUCCESS(LecRequestDevicePower(devExt, Irp, PowerDeviceD0))) {
        return STATUS_MORE_PROCESSING_REQUIRED;
    }

    LecSignalLegacyResume(devExt);
    PoStartNextPowerIrp(Irp);
    IoReleaseRemoveLock(&devExt->RemoveLock, Irp);
    return STATUS_CONTINUE_COMPLETION;
}

/* Forward a power-up. The completion routine decides when the IRP ends. */
static
NTSTATUS
LecForwardPowerUp(
    _In_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ PIRP Irp,
    _In_ PIO_COMPLETION_ROUTINE Completion
    )
{
    IoMarkIrpPending(Irp);
    IoCopyCurrentIrpStackLocationToNext(Irp);
    IoSetCompletionRoutine(Irp, Completion, DevExt, TRUE, TRUE, TRUE);
    (VOID)PoCallDriver(DevExt->LowerDeviceObject, Irp);
    return STATUS_PENDING;
}

static
NTSTATUS
LecSetPower(
    _Inout_ PLECS65_DEVICE_EXTENSION DevExt,
    _In_ PIRP Irp,
    _In_ POWER_STATE_TYPE Type,
    _In_ POWER_STATE State
    )
{
    if (Type == DevicePowerState) {
        if (State.DeviceState == PowerDeviceD0) {
            if (DevExt->ResumePending) {
                return LecForwardPowerUp(DevExt, Irp, LecDevicePoweredUp);
            }
        }
        else {
            LecPowerDown(DevExt, TRUE);
            (VOID)PoSetPowerState(DevExt->Self, DevicePowerState, State);
        }
    }
    else if (State.SystemState == PowerSystemWorking) {
        if (DevExt->ResumePending) {
            return LecForwardPowerUp(DevExt, Irp, LecSystemWorking);
        }
        /* The system asked about sleep and then stayed awake. */
        LecSignalLegacyResume(DevExt);
    }
    else if (State.SystemState == PowerSystemShutdown) {
        LecPowerDown(DevExt, FALSE);
    }
    else if (DevExt->Started) {
        /* Sleep or hibernation: the board goes to D3 before the system. */
        IoMarkIrpPending(Irp);
        if (!NT_SUCCESS(LecRequestDevicePower(DevExt, Irp, PowerDeviceD3))) {
            LecPowerDown(DevExt, TRUE);
            PoStartNextPowerIrp(Irp);
            (VOID)LecForwardLockedIrp(DevExt, Irp, TRUE);
        }
        return STATUS_PENDING;
    }

    PoStartNextPowerIrp(Irp);
    return LecForwardLockedIrp(DevExt, Irp, TRUE);
}

NTSTATUS
LecS65Power(
    _In_ PDEVICE_OBJECT DeviceObject,
    _Inout_ PIRP Irp
    )
{
    PLECS65_DEVICE_EXTENSION devExt =
        (PLECS65_DEVICE_EXTENSION)DeviceObject->DeviceExtension;
    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(Irp);

    NTSTATUS status = IoAcquireRemoveLock(&devExt->RemoveLock, Irp);
    if (!NT_SUCCESS(status)) {
        PoStartNextPowerIrp(Irp);
        Irp->IoStatus.Status = status;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return status;
    }
    LecTrace("POWER: minor=0x%02X type=%u state=%u\n",
        stack->MinorFunction,
        stack->Parameters.Power.Type,
        stack->Parameters.Power.State.SystemState);

    if (stack->MinorFunction == IRP_MN_SET_POWER) {
        return LecSetPower(
            devExt,
            Irp,
            stack->Parameters.Power.Type,
            stack->Parameters.Power.State);
    }

    /* Applications still run at this point, unlike when the power goes down. */
    if (stack->MinorFunction == IRP_MN_QUERY_POWER &&
        stack->Parameters.Power.Type == SystemPowerState &&
        stack->Parameters.Power.State.SystemState > PowerSystemWorking &&
        stack->Parameters.Power.State.SystemState < PowerSystemShutdown) {
        LecPauseLegacyClient(devExt);
    }

    PoStartNextPowerIrp(Irp);
    return LecForwardLockedIrp(devExt, Irp, TRUE);
}

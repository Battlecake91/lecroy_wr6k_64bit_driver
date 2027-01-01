/*
 * Host test for sleep, resume and shutdown. It runs the real functions, extracted
 * from driver/Power.c and driver/Driver.c. The host plays the power manager, the
 * bus driver and the work queue, either at once or step by step.
 */
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define IRP_MN_WAIT_WAKE 0
#define IRP_MN_SET_POWER 2
#define IRP_MN_QUERY_POWER 3
#define IO_NO_INCREMENT 0
#define STATUS_CONTINUE_COMPLETION STATUS_SUCCESS
#define DelayedWorkQueue 1
typedef enum { SystemPowerState = 0, DevicePowerState } POWER_STATE_TYPE;
typedef union { SYSTEM_POWER_STATE SystemState; DEVICE_POWER_STATE DeviceState; } POWER_STATE;
typedef struct { NTSTATUS Status; ULONG_PTR Information; } IO_STATUS_BLOCK, *PIO_STATUS_BLOCK;
typedef struct { UCHAR MinorFunction; struct { struct { POWER_STATE_TYPE Type; POWER_STATE State; } Power; } Parameters; void* FileObject; } IO_STACK_LOCATION, *PIO_STACK_LOCATION;
typedef struct { void* DeviceExtension; } DEVICE_OBJECT, *PDEVICE_OBJECT;
struct _IRP;
typedef NTSTATUS (*PIO_COMPLETION_ROUTINE)(PDEVICE_OBJECT, struct _IRP*, PVOID);
typedef VOID (*PIO_WORKITEM_ROUTINE)(PDEVICE_OBJECT, PVOID);
typedef VOID (*PREQUEST_POWER_COMPLETE)(PDEVICE_OBJECT, UCHAR, POWER_STATE, PVOID, PIO_STATUS_BLOCK);
typedef struct _IRP {
    IO_STATUS_BLOCK IoStatus; IO_STACK_LOCATION Stack;
    PIO_COMPLETION_ROUTINE Routine; PVOID RoutineContext;
    PREQUEST_POWER_COMPLETE Done; PVOID DoneContext;
    int Pending, Completed, Locked, Copied;
} IRP, *PIRP;
typedef struct {
    int RemoveLock, IoLifecycleMutex, IoRundown, IoClosingEvent;
    BOOLEAN Started, IoRundownClosed, ResumePending;
    volatile LONG DmaHardwareUnavailable, DmaUnknownActive, IoAdmissionOpen;
    ULONG InterruptEnableShadow, ResumeInterruptMask;
    PIRP SystemPowerIrp, PowerUpIrp;
    PVOID PowerUpWorkItem; ULONG PowerUpRetries; PDEVICE_OBJECT Self, PhysicalDeviceObject, LowerDeviceObject;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

static LECS65_DEVICE_EXTENSION Ext;
static DEVICE_OBJECT Device = { &Ext };
static NTSTATUS LockResult, BusStatus, RequestStatus, ProbeStatus;
static char Log[512];
static int Checks, Failures, Errors, Stepwise, Mutex, Region, Powered, Beeps, Closed, Announced, Late, Delays, Dead, StopAt;
static DEVICE_OBJECT Physical = { NULL }, Lower = { NULL };
static IRP Request, DeviceIrps[8]; static int DeviceIrpCount;
static PIRP BusQueue, RequestQueue; static PIO_WORKITEM_ROUTINE WorkQueue;

static void Note(const char* text) { strcat(Log, text); strcat(Log, " "); }
static void Wrong(const char* text) { Errors++; printf("      WRONG: %s\n", text); }
NTSTATUS LecS65Power(PDEVICE_OBJECT DeviceObject, PIRP Irp);

/* The IRP reached the top of the stack. */
static void Complete(PIRP irp)
{
    if (irp->Completed++) Wrong("IRP completed twice");
    if (irp->Locked) Wrong("IRP completed with its remove lock held");
    if (irp->Done != NULL) irp->Done(&Device, irp->Stack.MinorFunction, irp->Stack.Parameters.Power.State, irp->DoneContext, &irp->IoStatus);
}
static void BusComplete(PIRP irp)
{
    NTSTATUS status = STATUS_CONTINUE_COMPLETION;
    irp->IoStatus.Status = irp->Stack.Parameters.Power.Type == DevicePowerState ? BusStatus : STATUS_SUCCESS;
    if (Late && irp->Stack.Parameters.Power.Type == DevicePowerState && irp->Stack.Parameters.Power.State.DeviceState == PowerDeviceD0) { Late--; irp->IoStatus.Status = STATUS_NO_SUCH_DEVICE; }
    if (irp->Stack.MinorFunction == IRP_MN_SET_POWER && irp->Stack.Parameters.Power.Type == DevicePowerState && NT_SUCCESS(irp->IoStatus.Status))
        Powered = irp->Stack.Parameters.Power.State.DeviceState == PowerDeviceD0;
    if (irp->Routine != NULL) status = irp->Routine(&Device, irp, irp->RoutineContext);
    else irp->Locked--;
    if (status != STATUS_MORE_PROCESSING_REQUIRED) Complete(irp);
}
static void Bus(PIRP irp)
{
    char text[16];
    sprintf(text, "%s%d", irp->Stack.Parameters.Power.Type == DevicePowerState ? "busD" : "busS", (int)irp->Stack.Parameters.Power.State.SystemState - 1);
    Note(text);
    if (Stepwise) { if (BusQueue) Wrong("two IRPs at the bus"); BusQueue = irp; } else BusComplete(irp);
}
static NTSTATUS PoCallDriver(PDEVICE_OBJECT lower, PIRP irp) { if (lower != &Lower || !irp->Copied) Wrong("forwarded without target or parameters"); Bus(irp); return STATUS_PENDING; }
static NTSTATUS LecForwardLockedIrp(PLECS65_DEVICE_EXTENSION d, PIRP irp, BOOLEAN power)
{
    (void)d; if (!power) Wrong("forwarded as a normal request");
    irp->Routine = NULL; Bus(irp); return STATUS_SUCCESS;
}
static NTSTATUS PoRequestPowerIrp(PDEVICE_OBJECT target, UCHAR minor, POWER_STATE state, PREQUEST_POWER_COMPLETE done, PVOID context, PIRP* irpOut)
{
    PIRP irp;
    (void)irpOut; if (target != &Physical) Wrong("device power requested from the wrong device");
    if (!NT_SUCCESS(RequestStatus)) return RequestStatus;
    irp = &DeviceIrps[DeviceIrpCount++ % 8]; memset(irp, 0, sizeof(*irp));
    irp->Stack.MinorFunction = minor; irp->Stack.Parameters.Power.Type = DevicePowerState; irp->Stack.Parameters.Power.State = state;
    irp->Done = done; irp->DoneContext = context;
    if (Stepwise) RequestQueue = irp; else (void)LecS65Power(&Device, irp);
    return STATUS_PENDING;
}
static void IoQueueWorkItem(PVOID item, PIO_WORKITEM_ROUTINE routine, int queue, PVOID context)
{
    (void)queue; if (item == NULL || context != NULL) Wrong("work item");
    if (Stepwise) WorkQueue = routine; else routine(&Device, context);
}
/* One waiting step of the bus, the power manager or the work queue. */
static int Step(void)
{
    if (BusQueue) { PIRP irp = BusQueue; BusQueue = NULL; BusComplete(irp); return 1; }
    if (RequestQueue) { PIRP irp = RequestQueue; RequestQueue = NULL; (void)LecS65Power(&Device, irp); return 1; }
    if (WorkQueue) { PIO_WORKITEM_ROUTINE routine = WorkQueue; WorkQueue = NULL; routine(&Device, NULL); return 1; }
    return 0;
}

static void LecMaskHardwareInterrupts(PLECS65_DEVICE_EXTENSION d)
{
    if (!Powered) Wrong("masked without power");
    if (d->IoAdmissionOpen || d->IoRundown) Wrong("masked before the requests were done");
    d->InterruptEnableShadow = 0; Note("mask");
}
static NTSTATUS LecRunLegacyStartupProbe(PLECS65_DEVICE_EXTENSION d)
{
    if (!Powered || !Mutex || !d->DmaHardwareUnavailable) Wrong("probe conditions");
    Beeps++; Note("probe"); return ProbeStatus;
}
/* A board that needs Dead attempts until START works. */
static NTSTATUS LecStartBoard(PLECS65_DEVICE_EXTENSION d)
{
    if (!Powered || !Mutex || !d->DmaHardwareUnavailable) Wrong("START conditions");
    if (Dead == 0) return STATUS_SUCCESS;
    Dead--; return STATUS_DEVICE_NOT_READY;
}
static NTSTATUS LecRestoreHardwareState(PLECS65_DEVICE_EXTENSION d)
{
    if (!Powered || !Mutex) Wrong("restore conditions");
    d->DmaHardwareUnavailable = 0; d->InterruptEnableShadow = d->ResumeInterruptMask;
    Note("restore"); return STATUS_SUCCESS;
}
static void LecPauseLegacyClient(PLECS65_DEVICE_EXTENSION d) { if (d->Started && !d->IoAdmissionOpen) Wrong("client asked after the device closed"); if (Mutex) Wrong("asked under the mutex"); Note("pause"); }
static void LecSignalLegacyResume(PLECS65_DEVICE_EXTENSION d) { Note(d->IoAdmissionOpen ? "signal" : "signal-closed"); }

static void LecReleaseClientEvents(PLECS65_DEVICE_EXTENSION d, void* file) { (void)d; if (file != &Request) Wrong("another file"); Note("client"); }
static void LecReleaseTransfersForFile(PLECS65_DEVICE_EXTENSION d, void* file) { (void)d; if (file != &Request) Wrong("another file"); Note("transfers"); }

#define IoGetCurrentIrpStackLocation(i) (&(i)->Stack)
#define IoAcquireRemoveLock(l, i) ((i)->Locked += NT_SUCCESS(LockResult), LockResult)
#define IoReleaseRemoveLock(l, i) ((i)->Locked--)
#define IoMarkIrpPending(i) ((i)->Pending = 1)
#define IoCopyCurrentIrpStackLocationToNext(i) ((i)->Copied = 1)
#define IoSetCompletionRoutine(i, r, c, a, b, e) ((a) && (b) && (e) ? (void)0 : Wrong("not called on every result"), (i)->Routine = (r), (i)->RoutineContext = (c))
#define IoCompleteRequest(i, b) Complete(i)
#define PoStartNextPowerIrp(i) ((void)0)
#define PoSetPowerState(d, t, s) (Announced = (int)(s).DeviceState - 1, (s))
#define KeFlushQueuedDpcs() Note("flush")
#define KeDelayExecutionThread(m, a, t) Delay((t)->QuadPart)
#define KeWaitForSingleObject(o, a, b, c, d) (Mutex++)
#define KeReleaseMutex(o, w) (Mutex--)
#define KeSetEvent(o, a, b) (*(o) = 1)
#define KeClearEvent(o) (*(o) = 0)
#define KeEnterCriticalRegion() (Region++)
#define KeLeaveCriticalRegion() (Region--)
#define ExAcquireRundownProtection(r) (Closed ? FALSE : ((*(r))++, TRUE))
#define ExReleaseRundownProtection(r) ((*(r))--)
#define ExReInitializeRundownProtection(r) (Closed = 0, *(r) = 0)
#define ExWaitForRundownProtectionRelease(r) do { if (*(r) || !Ext.IoClosingEvent) Wrong("power-down would hang"); Closed = 1; } while (0)
#define LecTrace(...) ((void)0)
#pragma warning(disable: 4100 4152)
#define LECS65_POWER_UP_RETRIES 40
#define LECS65_START_RETRIES 40
static VOID LecCloseIoAdmission(PLECS65_DEVICE_EXTENSION DevExt, BOOLEAN Resume);
static NTSTATUS Delay(LONGLONG interval)
{
    if (interval != -2500000LL) Wrong("delay");
    if (Mutex) Wrong("STOP is blocked during the delay");
    if (Request.Completed) Wrong("released while the board is not ready");
    if (++Delays == StopAt) LecCloseIoAdmission(&Ext, FALSE);
    return STATUS_SUCCESS;
}
#define LECS65_POWER_UP_RETRY_MS 250
static VOID LecPowerUpRetryWorker(PDEVICE_OBJECT DeviceObject, PVOID Context);
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    if (Errors) ok = 0;
    Checks++; if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) printf("      log: %s\n", Log);
    Errors = 0;
}
static void Reset(void)
{
    memset(&Ext, 0, sizeof(Ext));
    Ext.Self = &Device; Ext.PhysicalDeviceObject = &Physical; Ext.LowerDeviceObject = &Lower; Ext.PowerUpWorkItem = &Ext;
    Ext.Started = TRUE; Ext.IoAdmissionOpen = 1; Ext.InterruptEnableShadow = 0x0E;
    LockResult = BusStatus = RequestStatus = ProbeStatus = STATUS_SUCCESS; Powered = 1;
    BusQueue = RequestQueue = NULL; WorkQueue = NULL; Stepwise = 0; Mutex = Region = Closed = Announced = Late = Delays = Dead = StopAt = 0;
}
static NTSTATUS Send(UCHAR minor, POWER_STATE_TYPE type, int state)
{
    memset(&Request, 0, sizeof(Request)); Log[0] = 0;
    Request.Stack.MinorFunction = minor; Request.Stack.Parameters.Power.Type = type; Request.Stack.Parameters.Power.State.SystemState = (SYSTEM_POWER_STATE)state;
    return LecS65Power(&Device, &Request);
}
/* Sent, completed exactly once, nothing held, and exactly these steps. */
static int Power(UCHAR minor, POWER_STATE_TYPE type, int state, const char* expected)
{
    NTSTATUS status = Send(minor, type, state);
    while (Step()) { }
    return Request.Completed == 1 && Request.Locked == 0 && Mutex == 0 && Region == 0 && Ext.SystemPowerIrp == NULL &&
        (status == STATUS_PENDING) == (Request.Pending != 0) && strcmp(Log, expected) == 0;
}
static int System(int state, const char* expected) { return Power(IRP_MN_SET_POWER, SystemPowerState, state, expected); }
static int Admitted(void) { int ok = LecEnterIoctl(&Ext); if (Region != ok) Wrong("critical region"); if (ok) LecLeaveIoctl(&Ext); if (Region) Wrong("critical region left open"); return ok; }

#define SLEEP(n) "mask flush busD3 busS" n " "
#define WAKE "busS0 busD0 probe restore signal "

int main(void)
{
    int state, steps;

    for (Stepwise = 0; Stepwise < 2; Stepwise++) {
        int stepwise = Stepwise;
        Reset(); Stepwise = stepwise;
        Check(Admitted(), "requests run before sleep");
        for (state = PowerSystemSleeping1; state <= PowerSystemHibernate; state++) {
            char expected[64]; sprintf(expected, SLEEP("%d"), state - 1);
            Check(System(state, expected) && !Powered && Announced == 3 && Ext.IoClosingEvent && Ext.InterruptEnableShadow == 0, "sleep drains and masks the board, then D3, then the system state");
            Check(!Admitted(), "requests are refused during sleep");
            Check(System(PowerSystemWorking, WAKE) && Powered && Announced == 0 && !Ext.IoClosingEvent && Ext.InterruptEnableShadow == 0x0E, "wake sets up the board and restores the interrupt mask");
            Check(Admitted() && !Ext.ResumePending && !Ext.DmaHardwareUnavailable, "requests run again");
        }
    }

    Reset(); Stepwise = 1;
    (void)Send(IRP_MN_SET_POWER, SystemPowerState, PowerSystemSleeping3);
    Check(strcmp(Log, "") == 0 && !Request.Completed, "the system request waits for the device request");
    while (Step()) { }
    (void)Send(IRP_MN_SET_POWER, SystemPowerState, PowerSystemWorking);
    for (steps = 0; !WorkQueue && steps < 9; steps++) (void)Step();
    Check(WorkQueue != NULL && !Request.Completed && !Admitted(), "the system request is held until the board is ready");
    while (Step()) { }
    Check(Request.Completed == 1 && Admitted(), "and ends afterwards");

    Reset();
    Check(LecEnterIoctl(&Ext) && Region == 1, "a request runs in a critical region");
    LecLeaveIoctl(&Ext);
    Check(Region == 0, "which ends with the request");

    Reset(); ProbeStatus = STATUS_UNSUCCESSFUL;
    Check(System(PowerSystemSleeping3, SLEEP("3")) && System(PowerSystemWorking, "busS0 busD0 probe signal-closed ") && !Admitted(), "a board that does not answer stays closed, and the client is told");
    ProbeStatus = STATUS_SUCCESS;
    Check(System(PowerSystemSleeping3, "flush busD3 busS3 ") && System(PowerSystemWorking, WAKE) && Admitted() && Ext.InterruptEnableShadow == 0x0E, "the next sleep tries again with the first mask");

    Reset(); BusStatus = STATUS_SUCCESS;
    (void)System(PowerSystemSleeping3, SLEEP("3")); BusStatus = STATUS_UNSUCCESSFUL; Beeps = 0;
    (void)System(PowerSystemWorking, "");
    Check(Request.Completed == 1 && Request.Locked == 0 && Delays == LECS65_POWER_UP_RETRIES && !Beeps && strstr(Log, "busD0 signal-closed ") && !Admitted(), "a power-up that never succeeds ends and does not touch the board");
    BusStatus = STATUS_SUCCESS;
    Check(System(PowerSystemSleeping3, "flush busD3 busS3 ") && System(PowerSystemWorking, WAKE) && Admitted(), "the next sleep starts afresh");

    Reset(); (void)System(PowerSystemSleeping3, SLEEP("3")); Late = 3;
    Check(System(PowerSystemWorking, "busS0 busD0 busD0 busD0 busD0 probe restore signal ") && Delays == 3 && Admitted(), "a board that answers late is powered up again");
    (void)System(PowerSystemSleeping3, SLEEP("3")); Late = LECS65_POWER_UP_RETRIES; Delays = 0; (void)System(PowerSystemWorking, "");
    Check(Request.Completed == 1 && Delays == LECS65_POWER_UP_RETRIES && Admitted(), "every wake has all its attempts");
    Reset(); (void)System(PowerSystemSleeping3, SLEEP("3")); Late = 20; Stepwise = 1;
    (void)Send(IRP_MN_SET_POWER, SystemPowerState, PowerSystemWorking);
    while (Late > 18) { (void)Step(); if (Request.Completed) Wrong("released while the board is still off"); }
    LecCloseIoAdmission(&Ext, FALSE); Delays = 0; while (Step()) { }
    Check(Request.Completed == 1 && Request.Locked == 0 && Delays <= 1 && !Admitted(), "STOP ends the attempts");
    Reset(); (void)System(PowerSystemSleeping3, SLEEP("3")); Late = 1; Stepwise = 1;
    (void)Send(IRP_MN_SET_POWER, SystemPowerState, PowerSystemWorking);
    while (Late) (void)Step();
    RequestStatus = STATUS_INSUFFICIENT_RESOURCES; while (Step()) { }
    Check(Request.Completed == 1 && Request.Locked == 0 && Ext.SystemPowerIrp == NULL && strcmp(Log, "busS0 busD0 signal-closed ") == 0 && !Admitted(), "an attempt that cannot be sent ends the wake");

    Reset(); (void)System(PowerSystemSleeping3, SLEEP("3")); Dead = 5; Beeps = 0;
    Check(System(PowerSystemWorking, WAKE) && Delays == 5 && Beeps == 1 && Admitted(), "a board whose START works late is set up once, when it is ready");
    (void)System(PowerSystemSleeping3, SLEEP("3")); Dead = LECS65_START_RETRIES; Delays = 0;
    Check(System(PowerSystemWorking, WAKE) && Delays == LECS65_START_RETRIES && Admitted(), "every wake has all its START attempts");
    (void)System(PowerSystemSleeping3, SLEEP("3")); Dead = 1000; Delays = 0; ProbeStatus = STATUS_UNSUCCESSFUL;
    Check(System(PowerSystemWorking, "busS0 busD0 probe signal-closed ") && Delays == LECS65_START_RETRIES && !Admitted(), "a board that never starts ends with the failure signal and stays closed");
    Dead = 0; ProbeStatus = STATUS_SUCCESS;
    Check(System(PowerSystemSleeping3, "flush busD3 busS3 ") && System(PowerSystemWorking, WAKE) && Admitted(), "and gets a new chance after the next sleep");
    Reset(); (void)System(PowerSystemSleeping3, SLEEP("3")); Dead = 1000; StopAt = 3;
    Check(System(PowerSystemWorking, "busS0 busD0 signal-closed ") && Delays == 3 && Dead == 1000 - 3 && !Admitted(), "STOP between two START attempts ends them");

    Reset(); (void)System(PowerSystemSleeping3, SLEEP("3")); LecCloseIoAdmission(&Ext, FALSE);
    Check(System(PowerSystemWorking, "signal-closed busS0 ") && !Admitted(), "after STOP a wake does not touch the board");
    Reset(); (void)System(PowerSystemSleeping3, SLEEP("3")); Stepwise = 1;
    (void)Send(IRP_MN_SET_POWER, SystemPowerState, PowerSystemWorking);
    while (!WorkQueue) (void)Step();
    LecCloseIoAdmission(&Ext, FALSE); while (Step()) { }
    Check(Request.Completed == 1 && strcmp(Log, "busS0 busD0 signal-closed ") == 0 && !Admitted(), "nor if STOP comes just before the set-up");

    Reset(); Ext.DmaUnknownActive = 1;
    Check(System(PowerSystemSleeping3, SLEEP("3")) && System(PowerSystemWorking, "busS0 busD0 signal-closed ") && !Admitted(), "a quarantine survives sleep");

    Reset(); RequestStatus = STATUS_INSUFFICIENT_RESOURCES;
    Check(System(PowerSystemSleeping3, "mask flush busS3 ") && !Admitted(), "without memory the board is still masked before sleep");
    Check(System(PowerSystemWorking, "busS0 signal-closed ") && !Admitted(), "and the wake ends without the board");

    Reset(); Ext.Started = FALSE; Ext.IoAdmissionOpen = 0;
    Check(System(PowerSystemSleeping3, "busS3 ") && System(PowerSystemWorking, "signal-closed busS0 "), "a device that never started is left alone");

    Reset();
    Check(System(PowerSystemWorking, "signal busS0 ") && Admitted(), "return to work without sleep only tells the client");
    Check(Power(IRP_MN_SET_POWER, DevicePowerState, PowerDeviceD0, "busD0 ") && Admitted(), "so is a device power-up without power-down");
    for (state = PowerDeviceD1; state <= PowerDeviceD3; state++) {
        char expected[64]; Reset(); sprintf(expected, "mask flush busD%d ", state - 1);
        Check(Power(IRP_MN_SET_POWER, DevicePowerState, state, expected) && !Admitted() &&
            Power(IRP_MN_SET_POWER, DevicePowerState, PowerDeviceD0, "busD0 probe restore ") && Admitted(), "a device power change alone does the same");
    }

    Reset();
    Check(System(PowerSystemShutdown, "mask flush busS5 ") && !Admitted() && !Ext.ResumePending, "shutdown drains, masks the board and forwards");
    Check(System(PowerSystemShutdown, "flush busS5 "), "a second announcement does not touch the board");
    Check(System(PowerSystemWorking, "signal-closed busS0 ") && !Admitted(), "nothing reopens the device after a shutdown");
    Reset();
    for (state = PowerSystemSleeping1; state <= PowerSystemHibernate; state++) {
        char expected[64]; sprintf(expected, "pause busS%d ", state - 1);
        Check(Power(IRP_MN_QUERY_POWER, SystemPowerState, state, expected) && Admitted(), "a question about sleep only pauses the client");
    }
    Check(Power(IRP_MN_QUERY_POWER, SystemPowerState, PowerSystemShutdown, "busS5 ") && Power(IRP_MN_QUERY_POWER, SystemPowerState, PowerSystemWorking, "busS0 ") &&
        Power(IRP_MN_QUERY_POWER, DevicePowerState, PowerDeviceD3, "busD3 ") && Admitted(), "other questions do not");
    memset(&Request, 0, sizeof(Request)); Request.Stack.FileObject = &Request; Log[0] = 0;
    Check(LecS65Cleanup(&Device, &Request) == STATUS_SUCCESS && strcmp(Log, "client transfers ") == 0 && Request.Completed == 1 && !Request.Locked, "a closed handle gives back its events and transfers");
    Check(Power(IRP_MN_WAIT_WAKE, SystemPowerState, PowerSystemShutdown, "busS5 ") && Admitted(), "wake requests change nothing");
    LockResult = STATUS_DELETE_PENDING;
    Check(System(PowerSystemSleeping3, "") && Request.IoStatus.Status == STATUS_DELETE_PENDING && Ext.IoAdmissionOpen, "a removed device completes the request itself");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

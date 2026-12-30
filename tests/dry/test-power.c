/*
 * Host test for the power handler. It runs the real functions, extracted from
 * driver/Device.c, and checks the order of the shutdown steps.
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
typedef enum { SystemPowerState = 0, DevicePowerState } POWER_STATE_TYPE;
typedef union { SYSTEM_POWER_STATE SystemState; DEVICE_POWER_STATE DeviceState; } POWER_STATE;
typedef struct { UCHAR MinorFunction; struct { struct { POWER_STATE_TYPE Type; POWER_STATE State; } Power; } Parameters; } IO_STACK_LOCATION, *PIO_STACK_LOCATION;
typedef struct { struct { NTSTATUS Status; ULONG_PTR Information; } IoStatus; IO_STACK_LOCATION Stack; } IRP, *PIRP;
typedef struct { int RemoveLock; volatile LONG DmaHardwareUnavailable; } LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;
typedef struct { void* DeviceExtension; } DEVICE_OBJECT, *PDEVICE_OBJECT;

static LECS65_DEVICE_EXTENSION Ext;
static DEVICE_OBJECT Device = { &Ext };
static NTSTATUS LockResult;
static char Log[128];
static int Checks, Failures;
static void Note(const char* text) { strcat(Log, text); strcat(Log, " "); }

static void LecCloseIoAdmission(PLECS65_DEVICE_EXTENSION d) { (void)d; Note("close"); }
static void LecMaskHardwareInterrupts(PLECS65_DEVICE_EXTENSION d) { Note(d->DmaHardwareUnavailable ? "skip" : "mask"); }
static NTSTATUS LecForwardLockedIrp(PLECS65_DEVICE_EXTENSION d, PIRP i, BOOLEAN power) { (void)d; (void)i; Note(power ? "forward" : "WRONG"); return STATUS_SUCCESS; }
#define IoGetCurrentIrpStackLocation(i) (&(i)->Stack)
#define IoAcquireRemoveLock(l, i) (LockResult)
#define PoStartNextPowerIrp(i) Note("next")
#define IoCompleteRequest(i, b) Note("complete")
#define LecTrace(...) ((void)0)
#include "extracted.inc"

static void Check(int ok, const char* name)
{
    Checks++; if (!ok) Failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) printf("      log: %s\n", Log);
}
static int Power(UCHAR minor, POWER_STATE_TYPE type, int state, const char* expected)
{
    IRP irp; NTSTATUS status;
    memset(&irp, 0, sizeof(irp)); Log[0] = 0;
    irp.Stack.MinorFunction = minor; irp.Stack.Parameters.Power.Type = type; irp.Stack.Parameters.Power.State.SystemState = (SYSTEM_POWER_STATE)state;
    status = LecS65Power(&Device, &irp);
    return status == LockResult && strcmp(Log, expected) == 0;
}

int main(void)
{
    static const char down[] = "close mask next forward ", pass[] = "next forward ";
    int state;

    Check(Power(IRP_MN_SET_POWER, SystemPowerState, PowerSystemShutdown, down) && Ext.DmaHardwareUnavailable, "shutdown drains, masks the board and forwards");
    Check(Power(IRP_MN_SET_POWER, SystemPowerState, PowerSystemShutdown, "close skip next forward "), "a second announcement does not touch the board");
    for (state = PowerDeviceD1; state <= PowerDeviceD3; state++) {
        Ext.DmaHardwareUnavailable = 0;
        Check(Power(IRP_MN_SET_POWER, DevicePowerState, state, down) && Ext.DmaHardwareUnavailable, "device power-down does the same");
    }
    Ext.DmaHardwareUnavailable = 0;
    Check(Power(IRP_MN_SET_POWER, DevicePowerState, PowerDeviceD0, pass) && !Ext.DmaHardwareUnavailable, "device power-up is only forwarded");
    Check(Power(IRP_MN_SET_POWER, SystemPowerState, PowerSystemWorking, pass) && !Ext.DmaHardwareUnavailable, "return to work is only forwarded");
    for (state = PowerSystemSleeping1; state <= PowerSystemHibernate; state++)
        Check(Power(IRP_MN_SET_POWER, SystemPowerState, state, pass) && !Ext.DmaHardwareUnavailable, "sleep keeps its behaviour");
    Check(Power(IRP_MN_QUERY_POWER, SystemPowerState, PowerSystemShutdown, pass) && !Ext.DmaHardwareUnavailable, "a question about shutdown changes nothing");
    Check(Power(IRP_MN_WAIT_WAKE, SystemPowerState, PowerSystemShutdown, pass) && !Ext.DmaHardwareUnavailable, "wake requests change nothing");
    LockResult = STATUS_DELETE_PENDING;
    Check(Power(IRP_MN_SET_POWER, SystemPowerState, PowerSystemShutdown, "next complete ") && !Ext.DmaHardwareUnavailable, "a removed device completes the request itself");

    printf("%d checks, %d failed\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}

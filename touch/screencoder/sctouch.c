/*
 * sctouch - ScreenCoder UR7HCTS2-USB (USB VID 047A, PID 0004) as a Windows touch screen.
 *
 * The controller reports itself as an absolute HID mouse. This driver takes the place of
 * mouhid on that HID collection, reads the input reports and feeds a virtual single-contact
 * HID touch screen through the Virtual HID Framework. Calibration is then done by Windows.
 */
#include <ntddk.h>
#include <wdf.h>
#include <hidpddi.h>
#include <hidclass.h>
#include <vhf.h>

#define TAG 'hTcS'
#define RID_TOUCH 1
#define RID_MAXCOUNT 2
#define MAX_REPORT 64
#define REPEAT_MS 15                    /* Windows expects reports while a contact is down. */
#define REPEAT_LIMIT (30000 / REPEAT_MS) /* Lift a contact if the release got lost. */

/* Physical size in 0.01 cm (10.4 inch, 4:3). Calibration does not depend on it. */
static const UCHAR TouchDescriptor[] = {
    0x05, 0x0D, 0x09, 0x04, 0xA1, 0x01,             /* Digitizer, Touch Screen, application */
    0x85, RID_TOUCH,
    0x09, 0x22, 0xA1, 0x02,                         /*  Finger, logical collection */
    0x09, 0x42, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x01, 0x81, 0x02, /* Tip Switch */
    0x95, 0x07, 0x81, 0x03,                         /*   padding */
    0x09, 0x51, 0x75, 0x08, 0x95, 0x01, 0x25, 0x7F, 0x81, 0x02, /* Contact Identifier */
    0x05, 0x01,                                     /*   Generic Desktop */
    0x26, 0xFF, 0x7F, 0x75, 0x10, 0x55, 0x0E, 0x65, 0x11, /* 0..32767, 16 bit, cm * 10^-2 */
    0x35, 0x00, 0x46, 0x40, 0x08, 0x09, 0x30, 0x81, 0x02, /* X, 2112 */
    0x46, 0x30, 0x06, 0x09, 0x31, 0x81, 0x02,       /*   Y, 1584 */
    0x45, 0x00, 0x55, 0x00, 0x65, 0x00,
    0xC0,
    0x05, 0x0D, 0x09, 0x54, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x81, 0x02, /* Contact Count */
    0x85, RID_MAXCOUNT, 0x09, 0x55, 0x25, 0x0F, 0xB1, 0x02, /* Contact Count Maximum */
    0xC0
};

#include <pshpack1.h>
typedef struct _TOUCH_REPORT {
    UCHAR ReportId;
    UCHAR Tip;
    UCHAR ContactId;
    USHORT X;
    USHORT Y;
    UCHAR ContactCount;
} TOUCH_REPORT;
#include <poppack.h>

typedef struct _DEVICE_CONTEXT {
    WDFIOTARGET Target;                 /* Target to ReadBuffer: reader thread only. */
    WDFREQUEST ReadRequest;
    WDFMEMORY ReadMemory;
    PUCHAR ReadBuffer;
    PHIDP_PREPARSED_DATA Preparsed;
    USHORT ReportLength;
    PKTHREAD Reader;
    KEVENT Stop, ReadDone;
    VHFHANDLE Vhf;
    BOOLEAN TipDown;
    USHORT LastX, LastY;
    ULONG SwapXY, InvertX, InvertY, Trace;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, GetContext)

#define LOG(...) DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "sctouch: " __VA_ARGS__)

DRIVER_INITIALIZE DriverEntry;
static EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
static EVT_WDF_DEVICE_SELF_MANAGED_IO_INIT EvtIoInit;
static EVT_WDF_DEVICE_SELF_MANAGED_IO_SUSPEND EvtIoSuspend;
static EVT_WDF_DEVICE_SELF_MANAGED_IO_RESTART EvtIoRestart;
static EVT_WDF_OBJECT_CONTEXT_CLEANUP EvtDeviceCleanup;
static EVT_WDF_REQUEST_COMPLETION_ROUTINE EvtReadComplete;
static EVT_VHF_ASYNC_OPERATION EvtGetFeature;
static KSTART_ROUTINE ReaderThread;

static VOID SubmitTouch(PDEVICE_CONTEXT ctx, BOOLEAN tip, USHORT x, USHORT y)
{
    TOUCH_REPORT report;
    HID_XFER_PACKET packet;
    NTSTATUS status;

    report.ReportId = RID_TOUCH;
    report.Tip = tip ? 1 : 0;
    report.ContactId = 0;
    report.X = x;
    report.Y = y;
    report.ContactCount = 1;
    packet.reportBuffer = (PUCHAR)&report;
    packet.reportBufferLen = sizeof(report);
    packet.reportId = RID_TOUCH;
    status = VhfReadReportSubmit(ctx->Vhf, &packet);

    if (ctx->Trace && tip != ctx->TipDown) {
        LOG("%s x=%u y=%u status=%08X\n", tip ? "down" : "up", x, y, status);
    }
    ctx->TipDown = tip;
    ctx->LastX = x;
    ctx->LastY = y;
}

static VOID HandleInput(PDEVICE_CONTEXT ctx, ULONG length)
{
    ULONG x = 0, y = 0, count = 8, i;
    USAGE usages[8];
    BOOLEAN tip = FALSE;

    if (length < ctx->ReportLength) {
        return;
    }
    if (HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, 0, HID_USAGE_GENERIC_X, &x,
                           ctx->Preparsed, (PCHAR)ctx->ReadBuffer, ctx->ReportLength) != HIDP_STATUS_SUCCESS ||
        HidP_GetUsageValue(HidP_Input, HID_USAGE_PAGE_GENERIC, 0, HID_USAGE_GENERIC_Y, &y,
                           ctx->Preparsed, (PCHAR)ctx->ReadBuffer, ctx->ReportLength) != HIDP_STATUS_SUCCESS) {
        return;
    }
    if (HidP_GetUsages(HidP_Input, HID_USAGE_PAGE_BUTTON, 0, usages, &count,
                       ctx->Preparsed, (PCHAR)ctx->ReadBuffer, ctx->ReportLength) == HIDP_STATUS_SUCCESS) {
        for (i = 0; i < count; i++) {
            if (usages[i] == 1) {
                tip = TRUE;
            }
        }
    }

    x = min(x, 32767);
    y = min(y, 32767);
    if (ctx->SwapXY) {
        ULONG t = x; x = y; y = t;
    }
    if (ctx->InvertX) {
        x = 32767 - x;
    }
    if (ctx->InvertY) {
        y = 32767 - y;
    }

    /* A report without contact is only of interest as the end of a touch. */
    if (tip) {
        SubmitTouch(ctx, TRUE, (USHORT)x, (USHORT)y);
    } else if (ctx->TipDown) {
        SubmitTouch(ctx, FALSE, ctx->LastX, ctx->LastY);
    }
}

static VOID LiftContact(PDEVICE_CONTEXT ctx)
{
    if (ctx->TipDown) {
        SubmitTouch(ctx, FALSE, ctx->LastX, ctx->LastY);
    }
}

static VOID EvtReadComplete(WDFREQUEST Request, WDFIOTARGET Target,
                            PWDF_REQUEST_COMPLETION_PARAMS Params, WDFCONTEXT Context)
{
    PDEVICE_CONTEXT ctx = (PDEVICE_CONTEXT)Context;

    UNREFERENCED_PARAMETER(Request);
    UNREFERENCED_PARAMETER(Target);
    UNREFERENCED_PARAMETER(Params);

    /* Only signal: sending the next read from here could recurse without bound. */
    KeSetEvent(&ctx->ReadDone, IO_NO_INCREMENT, FALSE);
}

static NTSTATUS GetPreparsedData(WDFDEVICE Device, PDEVICE_CONTEXT ctx)
{
    HID_COLLECTION_INFORMATION info;
    HIDP_CAPS caps;
    WDF_MEMORY_DESCRIPTOR out;
    WDF_OBJECT_ATTRIBUTES attributes;
    WDFMEMORY memory;
    PHIDP_PREPARSED_DATA data;
    NTSTATUS status;

    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&out, &info, sizeof(info));
    status = WdfIoTargetSendIoctlSynchronously(ctx->Target, NULL, IOCTL_HID_GET_COLLECTION_INFORMATION,
                                               NULL, &out, NULL, NULL);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    WDF_OBJECT_ATTRIBUTES_INIT(&attributes);
    attributes.ParentObject = Device;
    status = WdfMemoryCreate(&attributes, NonPagedPoolNx, TAG, info.DescriptorSize, &memory,
                             (PVOID *)&data);
    if (!NT_SUCCESS(status)) {
        return status;
    }
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&out, data, info.DescriptorSize);
    status = WdfIoTargetSendIoctlSynchronously(ctx->Target, NULL, IOCTL_HID_GET_COLLECTION_DESCRIPTOR,
                                               NULL, &out, NULL, NULL);
    if (!NT_SUCCESS(status)) {
        WdfObjectDelete(memory);
        return status;
    }
    if (HidP_GetCaps(data, &caps) != HIDP_STATUS_SUCCESS ||
        caps.InputReportByteLength == 0 || caps.InputReportByteLength > MAX_REPORT) {
        WdfObjectDelete(memory);
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }
    ctx->ReportLength = caps.InputReportByteLength;
    ctx->Preparsed = data;
    return STATUS_SUCCESS;
}

/* Opens our own stack by the PDO name, so the HID class driver gets a file object for the reads. */
static NTSTATUS OpenTarget(WDFDEVICE Device, PDEVICE_CONTEXT ctx)
{
    WDF_OBJECT_ATTRIBUTES attributes;
    WDF_IO_TARGET_OPEN_PARAMS open;
    WDFMEMORY nameMemory;
    UNICODE_STRING name;
    size_t nameBytes;
    NTSTATUS status;

    WDF_OBJECT_ATTRIBUTES_INIT(&attributes);
    attributes.ParentObject = Device;
    status = WdfDeviceAllocAndQueryProperty(Device, DevicePropertyPhysicalDeviceObjectName,
                                            NonPagedPoolNx, &attributes, &nameMemory);
    if (!NT_SUCCESS(status)) {
        return status;
    }
    RtlInitUnicodeString(&name, (PCWSTR)WdfMemoryGetBuffer(nameMemory, &nameBytes));

    status = WdfIoTargetCreate(Device, &attributes, &ctx->Target);
    if (NT_SUCCESS(status)) {
        WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&open, &name, FILE_READ_ACCESS);
        open.ShareAccess = FILE_SHARE_READ | FILE_SHARE_WRITE;
        status = WdfIoTargetOpen(ctx->Target, &open);
    }
    WdfObjectDelete(nameMemory);
    return status;
}

static VOID CloseTarget(PDEVICE_CONTEXT ctx)
{
    if (ctx->Target != NULL) {
        /* Deleting the target cancels the pending read and waits for its completion. */
        WdfObjectDelete(ctx->Target);
        ctx->Target = NULL;
    }
}

/* Everything the reader needs from the device. Safe to repeat until it succeeds. */
static NTSTATUS PrepareReading(WDFDEVICE Device, PDEVICE_CONTEXT ctx)
{
    WDF_OBJECT_ATTRIBUTES attributes;
    NTSTATUS status;

    status = OpenTarget(Device, ctx);
    if (NT_SUCCESS(status) && ctx->Preparsed == NULL) {
        status = GetPreparsedData(Device, ctx);
    }
    WDF_OBJECT_ATTRIBUTES_INIT(&attributes);
    attributes.ParentObject = Device;
    if (NT_SUCCESS(status) && ctx->ReadMemory == NULL) {
        status = WdfMemoryCreate(&attributes, NonPagedPoolNx, TAG, ctx->ReportLength,
                                 &ctx->ReadMemory, (PVOID *)&ctx->ReadBuffer);
    }
    if (NT_SUCCESS(status) && ctx->ReadRequest == NULL) {
        status = WdfRequestCreate(&attributes, NULL, &ctx->ReadRequest);
    }
    return status;
}

/*
 * Reads one report. While a contact is down the last position is repeated, because the
 * controller may stay silent for a finger that does not move.
 * Returns FALSE if the reader has to stop.
 */
static BOOLEAN ReadOnce(PDEVICE_CONTEXT ctx, NTSTATUS *Status)
{
    WDF_REQUEST_REUSE_PARAMS reuse;
    WDF_REQUEST_COMPLETION_PARAMS params;
    PVOID events[2];
    LARGE_INTEGER repeat;
    ULONG repeats = 0;
    NTSTATUS status;

    WDF_REQUEST_REUSE_PARAMS_INIT(&reuse, WDF_REQUEST_REUSE_NO_FLAGS, STATUS_SUCCESS);
    status = WdfRequestReuse(ctx->ReadRequest, &reuse);
    if (NT_SUCCESS(status)) {
        status = WdfIoTargetFormatRequestForRead(ctx->Target, ctx->ReadRequest, ctx->ReadMemory, NULL, NULL);
    }
    if (!NT_SUCCESS(status)) {
        *Status = status;
        return TRUE;
    }
    WdfRequestSetCompletionRoutine(ctx->ReadRequest, EvtReadComplete, ctx);
    KeClearEvent(&ctx->ReadDone);
    if (!WdfRequestSend(ctx->ReadRequest, ctx->Target, WDF_NO_SEND_OPTIONS)) {
        *Status = WdfRequestGetStatus(ctx->ReadRequest);
        return TRUE;
    }

    events[0] = &ctx->Stop;
    events[1] = &ctx->ReadDone;
    repeat.QuadPart = -10000LL * REPEAT_MS;
    for (;;) {
        status = KeWaitForMultipleObjects(2, events, WaitAny, Executive, KernelMode, FALSE,
                                          ctx->TipDown ? &repeat : NULL, NULL);
        if (status == STATUS_WAIT_0) {
            WdfRequestCancelSentRequest(ctx->ReadRequest);
            KeWaitForSingleObject(&ctx->ReadDone, Executive, KernelMode, FALSE, NULL);
            return FALSE;
        }
        if (status == STATUS_WAIT_1) {
            break;
        }
        if (++repeats < REPEAT_LIMIT) {
            SubmitTouch(ctx, TRUE, ctx->LastX, ctx->LastY);
        } else {
            LiftContact(ctx);
        }
    }

    WDF_REQUEST_COMPLETION_PARAMS_INIT(&params);
    WdfRequestGetCompletionParams(ctx->ReadRequest, &params);
    *Status = params.IoStatus.Status;
    if (NT_SUCCESS(*Status)) {
        HandleInput(ctx, (ULONG)params.IoStatus.Information);
    }
    return TRUE;
}

/*
 * The only user of the target and the read request. It opens the device outside of the
 * PnP start and power paths and tries again after any error, until told to stop.
 */
static VOID ReaderThread(PVOID Context)
{
    WDFDEVICE device = (WDFDEVICE)Context;
    PDEVICE_CONTEXT ctx = GetContext(device);
    LARGE_INTEGER delay;
    ULONG delayMs = 100;
    NTSTATUS status;

    for (;;) {
        status = PrepareReading(device, ctx);
        if (NT_SUCCESS(status)) {
            do {
                if (!ReadOnce(ctx, &status)) {
                    goto done;
                }
                if (NT_SUCCESS(status)) {
                    delayMs = 100;
                }
            } while (NT_SUCCESS(status));
        }
        LiftContact(ctx);
        CloseTarget(ctx);
        /* Cancelled without Stop: the framework closed the target for a removal. Do not reopen
           at once, or the new handle can veto it. */
        if (status == STATUS_CANCELLED) {
            delayMs = 5000;
        }
        LOG("not reading (%08X), retry in %u ms\n", status, delayMs);
        delay.QuadPart = -10000LL * delayMs;
        if (KeWaitForSingleObject(&ctx->Stop, Executive, KernelMode, FALSE, &delay) != STATUS_TIMEOUT) {
            break;
        }
        delayMs = min(delayMs * 2, 5000);
    }
done:
    LiftContact(ctx);
    CloseTarget(ctx);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS StartReader(WDFDEVICE Device)
{
    PDEVICE_CONTEXT ctx = GetContext(Device);
    OBJECT_ATTRIBUTES attributes;
    HANDLE thread;
    NTSTATUS status;

    KeClearEvent(&ctx->Stop);
    InitializeObjectAttributes(&attributes, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    status = PsCreateSystemThread(&thread, THREAD_ALL_ACCESS, &attributes, NULL, NULL, ReaderThread, Device);
    if (!NT_SUCCESS(status)) {
        return status;
    }
    /* Cannot fail for a handle we have just created. */
    (VOID)ObReferenceObjectByHandle(thread, THREAD_ALL_ACCESS, *PsThreadType, KernelMode,
                                    (PVOID *)&ctx->Reader, NULL);
    ZwClose(thread);
    return STATUS_SUCCESS;
}

static VOID StopReader(PDEVICE_CONTEXT ctx)
{
    if (ctx->Reader != NULL) {
        KeSetEvent(&ctx->Stop, IO_NO_INCREMENT, FALSE);
        KeWaitForSingleObject(ctx->Reader, Executive, KernelMode, FALSE, NULL);
        ObDereferenceObject(ctx->Reader);
        ctx->Reader = NULL;
    }
}

static NTSTATUS EvtIoInit(WDFDEVICE Device)
{
    PDEVICE_CONTEXT ctx = GetContext(Device);
    VHF_CONFIG config;
    NTSTATUS status;

    VHF_CONFIG_INIT(&config, WdfDeviceWdmGetDeviceObject(Device),
                    sizeof(TouchDescriptor), (PUCHAR)TouchDescriptor);
    /* Deliberately not 047A/0004: the INF must not match the virtual device. */
    config.VendorID = 0xF055;
    config.ProductID = 0x7C01;
    config.VersionNumber = 0x0001;
    config.VhfClientContext = ctx;
    config.EvtVhfAsyncOperationGetFeature = EvtGetFeature;

    status = VhfCreate(&config, &ctx->Vhf);
    if (!NT_SUCCESS(status)) {
        LOG("VhfCreate failed %08X\n", status);
        return status;
    }
    status = VhfStart(ctx->Vhf);
    if (!NT_SUCCESS(status)) {
        LOG("VhfStart failed %08X\n", status);
        return status;      /* EvtDeviceCleanup deletes the virtual device. */
    }
    return StartReader(Device);
}

static NTSTATUS EvtIoSuspend(WDFDEVICE Device)
{
    StopReader(GetContext(Device));
    return STATUS_SUCCESS;
}

static NTSTATUS EvtIoRestart(WDFDEVICE Device)
{
    return StartReader(Device);
}

static VOID EvtDeviceCleanup(WDFOBJECT Object)
{
    PDEVICE_CONTEXT ctx = GetContext(Object);

    StopReader(ctx);
    if (ctx->Vhf != NULL) {
        VhfDelete(ctx->Vhf, TRUE);
        ctx->Vhf = NULL;
    }
}

static VOID EvtGetFeature(PVOID VhfClientContext, VHFOPERATIONHANDLE VhfOperationHandle,
                          PVOID VhfOperationContext, PHID_XFER_PACKET HidTransferPacket)
{
    NTSTATUS status = STATUS_INVALID_PARAMETER;

    UNREFERENCED_PARAMETER(VhfClientContext);
    UNREFERENCED_PARAMETER(VhfOperationContext);

    if (HidTransferPacket->reportId == RID_MAXCOUNT && HidTransferPacket->reportBufferLen >= 2) {
        HidTransferPacket->reportBuffer[0] = RID_MAXCOUNT;
        HidTransferPacket->reportBuffer[1] = 1;
        status = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(VhfOperationHandle, status);
}

static ULONG ReadSetting(WDFKEY key, PCWSTR valueName)
{
    UNICODE_STRING name;
    ULONG value = 0;

    RtlInitUnicodeString(&name, valueName);
    if (!NT_SUCCESS(WdfRegistryQueryULong(key, &name, &value))) {
        value = 0;
    }
    return value;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT DeviceInit)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pnp;
    WDF_OBJECT_ATTRIBUTES attributes;
    WDFDEVICE device;
    PDEVICE_CONTEXT ctx;
    WDFKEY key;
    NTSTATUS status;

    UNREFERENCED_PARAMETER(Driver);

    /* Filter: creates, reads and IOCTLs are passed to the HID class PDO unchanged. */
    WdfFdoInitSetFilter(DeviceInit);
    /*
     * HIDCLASS owns the power policy of its collections: it requests the device power IRP
     * itself (HidpPdoPower). A second owner stops the system with bug check 0x10D at sleep.
     */
    WdfDeviceInitSetPowerPolicyOwnership(DeviceInit, FALSE);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pnp);
    pnp.EvtDeviceSelfManagedIoInit = EvtIoInit;
    pnp.EvtDeviceSelfManagedIoSuspend = EvtIoSuspend;
    pnp.EvtDeviceSelfManagedIoRestart = EvtIoRestart;
    WdfDeviceInitSetPnpPowerEventCallbacks(DeviceInit, &pnp);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attributes, DEVICE_CONTEXT);
    attributes.EvtCleanupCallback = EvtDeviceCleanup;
    status = WdfDeviceCreate(&DeviceInit, &attributes, &device);
    if (!NT_SUCCESS(status)) {
        return status;
    }
    ctx = GetContext(device);
    KeInitializeEvent(&ctx->Stop, NotificationEvent, FALSE);
    KeInitializeEvent(&ctx->ReadDone, NotificationEvent, FALSE);
    if (NT_SUCCESS(WdfDeviceOpenRegistryKey(device, PLUGPLAY_REGKEY_DEVICE, KEY_READ,
                                            WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        ctx->SwapXY = ReadSetting(key, L"SwapXY");
        ctx->InvertX = ReadSetting(key, L"InvertX");
        ctx->InvertY = ReadSetting(key, L"InvertY");
        ctx->Trace = ReadSetting(key, L"Trace");
        WdfRegistryClose(key);
    }
    return STATUS_SUCCESS;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG config;

    WDF_DRIVER_CONFIG_INIT(&config, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}

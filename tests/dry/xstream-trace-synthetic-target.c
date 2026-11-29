#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <stdint.h>
#include <string.h>

#define TARGET_IOCTL 0xCFDC2110U

typedef struct TEST_IO_STATUS_BLOCK {
    LONG Status;
    ULONG_PTR Information;
} TEST_IO_STATUS_BLOCK;

typedef LONG (NTAPI *PFN_NtDeviceIoControlFile)(
    HANDLE,HANDLE,PVOID,PVOID,TEST_IO_STATUS_BLOCK*,ULONG,
    PVOID,ULONG,PVOID,ULONG);

typedef struct TRACE_THREAD_CONTEXT {
    HANDLE Device;
    const BYTE* Request;
    volatile LONG* Calls;
    volatile LONG* Failures;
    int ExpectSuccess;
} TRACE_THREAD_CONTEXT;

static void write_u16(BYTE* target,USHORT value)
{
    target[0] = (BYTE)value;
    target[1] = (BYTE)(value >> 8);
}

static void build_request(BYTE request[130])
{
    DWORD i;
    ZeroMemory(request,130);
    write_u16(request,6);
    write_u16(request+2,112);
    write_u16(request+4,3);
    write_u16(request+6,0xA5FB);
    request[8] = 0x40;
    request[9] = 2;
    request[10] = 3;
    for (i=11; i<120; ++i)
        request[i] = (i % 9U == 0U) ? 0U : (BYTE)(i ^ 0xA5U);
    write_u16(request+120,8);
    write_u16(request+122,2);
    write_u16(request+124,3);
    write_u16(request+126,0x85FB);
    request[128] = 0x40;
    request[129] = 0;
}

static DWORD WINAPI issue_requests(LPVOID parameter)
{
    TRACE_THREAD_CONTEXT* context = (TRACE_THREAD_CONTEXT*)parameter;
    DWORD index;
    for (index=0; index<3; ++index) {
        BYTE output[14];
        DWORD returned = 0;
        ZeroMemory(output,sizeof(output));
        SetLastError(ERROR_SUCCESS);
        BOOL ok = DeviceIoControl(
            context->Device,TARGET_IOCTL,(LPVOID)context->Request,130,
            output,sizeof(output),&returned,NULL);
        if (context->ExpectSuccess ? (!ok || returned != 14U) :
            (ok || GetLastError() == ERROR_SUCCESS || returned != 0))
            InterlockedIncrement(context->Failures);
        InterlockedIncrement(context->Calls);
    }
    return 0;
}

static int issue_successful_output_ioctl(void)
{
    WCHAR directory[MAX_PATH];
    WCHAR path[MAX_PATH];
    HANDLE file;
    USHORT compression = 0;
    DWORD returned = 0;
    if (!GetTempPathW(MAX_PATH,directory) ||
        !GetTempFileNameW(directory,L"LCT",0,path)) return 0;
    file = CreateFileW(
        path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
        NULL,OPEN_EXISTING,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL);
    if (file == INVALID_HANDLE_VALUE) {
        DeleteFileW(path);
        return 0;
    }
    if (!DeviceIoControl(
        file,FSCTL_GET_COMPRESSION,NULL,0,&compression,sizeof(compression),
        &returned,NULL) || returned != sizeof(compression)) {
        CloseHandle(file);
        return 0;
    }
    CloseHandle(file);
    return 1;
}

static int issue_native_ioctl(const BYTE request[130])
{
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    FARPROC entry;
    PFN_NtDeviceIoControlFile nativeCall = NULL;
    HANDLE device;
    BYTE output[14];
    TEST_IO_STATUS_BLOCK ioStatus;
    LONG status;
    if (!ntdll) return 0;
    entry = GetProcAddress(ntdll,"NtDeviceIoControlFile");
    if (!entry || sizeof(nativeCall) != sizeof(entry)) return 0;
    CopyMemory(&nativeCall,&entry,sizeof(nativeCall));
    device = CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,
        FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
    if (device == INVALID_HANDLE_VALUE) return 0;
    ZeroMemory(output,sizeof(output));
    ZeroMemory(&ioStatus,sizeof(ioStatus));
    status = nativeCall(device,NULL,NULL,NULL,&ioStatus,TARGET_IOCTL,
        (PVOID)request,130,output,sizeof(output));
    CloseHandle(device);
    return status < 0 && ioStatus.Information == 0;
}

static int write_dispatch_marker(void)
{
    WCHAR path[MAX_PATH*4];
    HANDLE marker;
    DWORD length = GetEnvironmentVariableW(
        L"LECS65_SYNTHETIC_DISPATCH_MARKER",path,
        (DWORD)(sizeof(path)/sizeof(path[0])));
    if (!length || length >= (DWORD)(sizeof(path)/sizeof(path[0]))) return 0;
    marker = CreateFileW(
        path,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL,NULL);
    if (marker == INVALID_HANDLE_VALUE) return 0;
    CloseHandle(marker);
    return 1;
}

static int selfTerminateOnClose;

static LRESULT CALLBACK fixture_window_proc(
    HWND window,UINT message,WPARAM wParam,LPARAM lParam)
{
    if (message == WM_CLOSE && selfTerminateOnClose) {
        if (!TerminateProcess(GetCurrentProcess(),0)) PostQuitMessage(19);
        return 0;
    }
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window,message,wParam,lParam);
}

static int run_fixture_window(int selfTerminate)
{
    WNDCLASSW cls;
    MSG msg;
    HWND window;
    BOOL result;
    ZeroMemory(&cls,sizeof(cls));
    cls.lpfnWndProc = fixture_window_proc;
    cls.hInstance = GetModuleHandleW(NULL);
    cls.lpszClassName = L"LecS65TraceFixture";
    selfTerminateOnClose = selfTerminate;
    if (!RegisterClassW(&cls)) return 17;
    window = CreateWindowExW(0,cls.lpszClassName,L"LecS65 trace close fixture",
        WS_OVERLAPPEDWINDOW|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,360,160,
        NULL,NULL,cls.hInstance,NULL);
    if (!window) return 18;
    while ((result = GetMessageW(&msg,NULL,0,0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return result == 0 ? (int)msg.wParam : 19;
}

static DWORD WINAPI issue_interrupted_call(LPVOID event)
{
    OVERLAPPED overlapped;
    DWORD returned = 0;
    ZeroMemory(&overlapped,sizeof(overlapped));
    overlapped.hEvent = (HANDLE)event;
    DeviceIoControl(INVALID_HANDLE_VALUE,TARGET_IOCTL,
        NULL,0,NULL,0,&returned,&overlapped);
    return 20;
}

int wmain(int argc,WCHAR** argv)
{
    BYTE request[130];
    HANDLE devices[2];
    HANDLE threads[2];
    TRACE_THREAD_CONTEXT contexts[2];
    volatile LONG calls = 0;
    volatile LONG failures = 0;
    DWORD index;
    WCHAR expectEmbedding[2];
    WCHAR mode[32];
    WCHAR successMode[8];
    DWORD expectLength;
    DWORD modeLength;
    int expectSuccess;

    expectLength = GetEnvironmentVariableW(
        L"LECS65_EXPECT_EMBEDDING",expectEmbedding,
        (DWORD)(sizeof(expectEmbedding)/sizeof(expectEmbedding[0])));
    if (expectLength != 0 &&
        (argc != 2 || lstrcmpiW(argv[1],L"/Embedding") != 0)) return 13;
    if (GetEnvironmentVariableW(L"LECS65_EXPECT_NORMAL_STARTUP",
            expectEmbedding,(DWORD)(sizeof(expectEmbedding)/sizeof(expectEmbedding[0]))) != 0 &&
        argc != 1) return 13;

    modeLength = GetEnvironmentVariableW(
        L"LECS65_SYNTHETIC_TARGET_MODE",mode,
        (DWORD)(sizeof(mode)/sizeof(mode[0])));
    if (modeLength && modeLength < sizeof(mode)/sizeof(mode[0]) &&
        lstrcmpiW(mode,L"hang") == 0) {
        for (;;) Sleep(1000);
    }
    if (modeLength && modeLength < sizeof(mode)/sizeof(mode[0]) &&
        (lstrcmpiW(mode,L"crash") == 0 ||
         lstrcmpiW(mode,L"crashzero") == 0)) {
        TerminateProcess(GetCurrentProcess(),
            lstrcmpiW(mode,L"crashzero") == 0 ? 0UL : 0xC0000005UL);
        return 15;
    }
    expectSuccess = GetEnvironmentVariableW(
        L"LECS65_TEST_IOCTL_SUCCESS",successMode,
        (DWORD)(sizeof(successMode)/sizeof(successMode[0]))) == 1 &&
        successMode[0] == L'1';

    build_request(request);
    for (index=0; index<2; ++index) {
        devices[index] = CreateFileW(
            L"NUL",GENERIC_READ|GENERIC_WRITE,
            FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
        if (devices[index] == INVALID_HANDLE_VALUE) return 10;
        contexts[index].Device = devices[index];
        contexts[index].Request = request;
        contexts[index].Calls = &calls;
        contexts[index].Failures = &failures;
        contexts[index].ExpectSuccess = expectSuccess;
        threads[index] = CreateThread(
            NULL,0,issue_requests,&contexts[index],0,NULL);
        if (!threads[index]) return 11;
    }
    WaitForMultipleObjects(2,threads,TRUE,10000);
    for (index=0; index<2; ++index) {
        CloseHandle(threads[index]);
        CloseHandle(devices[index]);
    }
    if (!issue_successful_output_ioctl()) return 12;
    if (calls != 6 || failures != 0 || !issue_native_ioctl(request) ||
        !write_dispatch_marker()) return 14;
    if (modeLength && modeLength < sizeof(mode)/sizeof(mode[0]) &&
        lstrcmpiW(mode,L"hang-after-requests") == 0) {
        for (;;) Sleep(1000);
    }
    if (modeLength && modeLength < sizeof(mode)/sizeof(mode[0]) &&
        (lstrcmpiW(mode,L"gui-close") == 0 ||
         lstrcmpiW(mode,L"gui-close-self-terminate") == 0))
        return run_fixture_window(lstrcmpiW(mode,L"gui-close-self-terminate") == 0);
    if (modeLength && modeLength < sizeof(mode)/sizeof(mode[0]) &&
        lstrcmpiW(mode,L"exit-active-ioctl") == 0) {
        HANDLE entered = CreateEventW(NULL,TRUE,FALSE,NULL);
        if (!entered || !CreateThread(NULL,0,issue_interrupted_call,entered,0,NULL) ||
            WaitForSingleObject(entered,5000) != WAIT_OBJECT_0) return 21;
        ExitProcess(0);
    }
    if (modeLength && modeLength < sizeof(mode)/sizeof(mode[0]) &&
        lstrcmpiW(mode,L"exit23") == 0) return 23;
    if (modeLength && modeLength < sizeof(mode)/sizeof(mode[0]) &&
        lstrcmpiW(mode,L"gui-test") == 0) Sleep(3000);
    return 0;
}

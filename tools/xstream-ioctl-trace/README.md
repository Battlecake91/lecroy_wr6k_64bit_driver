# XStream user-mode IOCTL tracer

This tool captures the original 32-bit XStream application talking to the
legacy LeCroy driver without modifying the kernel driver.

Components:

- `xstream_trace_launcher.exe`: starts XStream suspended, injects the hook DLL, then resumes it.
- `xstream_io_hook.dll`: patches loaded-module imports for `DeviceIoControl`, `CreateFileA/W`, `CloseHandle`, `LoadLibraryA/W` and `GetProcAddress`.

The hook forwards calls unchanged and records JSONL with exact IOCTL input bytes
before the call and output bytes after synchronous completion. Format 4 also
records a UTC timestamp, sequence, thread, handle, family/opcode metadata and a
normal-completion footer with the record count and capture-write status.

The launcher keeps XStream suspended until the hook DLL has been loaded and its
exported `InitializeXStreamTrace` routine has completed successfully. Hook setup
therefore runs outside `DllMain` and outside the loader lock.

## Build

From the repository root on a machine with MSVC x86 tools:

```powershell
.\scripts\build-xstream-ioctl-trace.ps1
```

Outputs:

```text
tools\xstream-ioctl-trace\build\x86\xstream_trace_launcher.exe
tools\xstream-ioctl-trace\build\x86\xstream_io_hook.dll
```

Both files must stay in the same directory.

## Controlled COM-server capture

Do not start XStream manually. Run from an elevated PowerShell:

```powershell
.\xstream_trace_launcher.exe "C:\Program Files\LeCroy\XStream\lecroyxstreamdso.exe"
```

For a COM local-server observation, provide the fixed `/Embedding` mode, an
exclusive private trace path and an exclusive readiness marker:

```powershell
.\xstream_trace_launcher.exe --embedding `
  "C:\Program Files\LeCroy\XStream\lecroyxstreamdso.exe" `
  "C:\PrivateEvidence\xstream-ioctl.jsonl" `
  "C:\PrivateEvidence\xstream-ready.txt"
```

The launcher rejects existing trace/marker paths, starts the target suspended,
initializes the hook, writes the PID-bound readiness marker, and only then
resumes the target. It waits for orderly target exit so the trace footer is
flushed. `scripts/invoke-xstream-lossless-capture.ps1` combines this path with
the bounded single-waveform observer; its active mode still requires explicit
owner authorization and physical-disk isolation confirmation.

Validate a private capture without publishing opaque bytes:

```powershell
.\scripts\validate-xstream-ioctl-capture.ps1 `
  -TracePath "C:\PrivateEvidence\xstream-ioctl.jsonl" `
  -ResultPath "C:\PrivateEvidence\validation.json" `
  -PrivateEvidenceRoot "C:\PrivateEvidence" `
  -RepositoryRoot (Resolve-Path .)
```

## Trace format

The first JSONL record is a header. Subsequent records include:

- `create_file`: file/device opens, including path and returned handle;
- `ioctl`: code, input/output sizes, exact captured bytes, return value,
  `GetLastError`, bytes returned, duration, thread id and overlapped state;
- `close_handle`: handle closes.

Buffers are capped at 1 MiB per direction and records mark truncation. The
validator rejects a target 130-byte request unless all bytes and the complete
14-byte synchronous output contract are present. Raw JSONL is private evidence
and must never be committed to the public repository.
Asynchronous calls are marked `pending=true`; this first tracer version does not
yet hook completion APIs, so pending calls do not contain final completion output.

The capture is intentionally user-mode only. The original legacy kernel driver
is not patched or replaced.

## Offline qualification

Build on the 64-bit development system:

```powershell
cd C:\Users\LeCroyUser\Git\lecroy_wr6k_64bit_driver
git pull
.\scripts\build-xstream-ioctl-trace.ps1
```

The focused suite builds a deterministic x86 target and exercises the actual
launcher, hook, validator and orchestration path under Windows PowerShell 5.1:

```powershell
.\tests\dry\test-xstream-ioctl-trace.ps1
```

It covers exact 130/14-byte binary preservation including NULs, concurrency,
multiple handles, failures, output capture, write failure, collision handling,
`/Embedding`, private-evidence containment, footer integrity and the complete
mocked launch/validation chain. It performs no driver or hardware operation.

## Batch 32 production rebuild and synthetic validation

The production x86 launcher and hook were rebuilt from the tracked sources at
commit `efb1ad4fbf1100c8ff2648bedba6a4b0717f5998` using MSVC x86 toolset
14.41.34120 under Windows PowerShell 5.1. The resulting ignored local outputs
are pinned by SHA-256:

| Artifact | SHA-256 |
|---|---|
| `build\x86\xstream_trace_launcher.exe` | `75AA30B4F6E09D7BC7C86DDB707B32C3C07FE38EAF8D4F3CF67C3726FAD1EE0B` |
| `build\x86\xstream_io_hook.dll` | `B3BBE925B6CF93376200D2282F4C8AF8ABCD36D3C4272C663549F1044F3E1712` |

Both artifacts are PE x86 (`0x014C`) and import only `KERNEL32.dll`. A
synthetic x86 target was run through these production binaries; six Win32 and
one direct `NtDeviceIoControlFile` request each carried the complete 130-byte
payload. The native record also preserved returned NTSTATUS and
`IO_STATUS_BLOCK.Information`. The `NUL` target returned an expected failure
and zero bytes, so this run does not claim a successful 14-byte production
response. Normal trace finalization, parent flush and validator `PASS` were
confirmed. The 29/29 focused test-mode suite separately verifies a synthetic
complete 14-byte response through a test-only shim and error/termination
classifications.
No XStream executable, device, driver, kernel capture component or hardware
was used. Do not commit these generated binaries or synthetic raw traces.

## Batch 33 timeout and process-lifetime evidence

The native launcher now records UTC timestamps for process creation, resume,
target wait/deadline, timeout observation, termination request, the
`TerminateProcess` result, wait completion and observed process exit. A timeout
result records whether the target was unsignaled at the deadline and the exact
wait outcome. Failure finalization still emits partial-trace metadata; it does
not promote a missing footer to a complete capture.

`ExitProcess` normally calls DLL process-detach handlers after terminating
other threads. Direct `TerminateProcess` and job termination can skip
detach. During shutdown Windows can also end a process immediately if
`EnterCriticalSection` would block. Consequently, a successful window
close and exit code zero are compatible with a missing footer. See
[process termination](https://learn.microsoft.com/en-us/windows/win32/procthread/terminating-a-process)
and [critical-section semantics](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-entercriticalsection).

The hook attempts the writer lock without blocking at detach. It emits
its real footer only when there are no outstanding traced calls. Process
exit reclaims the writer handle, and the parent opens the existing file
and flushes it after observing exit. Parent flush and exit metadata
cannot recover unwritten records. The independent normal-capture
classifier also checks that the single header and footer enclose a
complete, unique sequence and that the footer count agrees. This proves
the recorded stream closed consistently. Hook coverage and async
completion visibility remain separate limits.

The PowerShell supervisor writes a flushed JSONL lifecycle journal before
synchronous COM operations, after their return or exception, and at each
supervision boundary. It snapshots target and observer process/thread state
before cleanup where available. The native-process runner additionally
persists its wait deadline, process-tree cleanup request/result and exit
observation in the exclusive process-info file. These records separate
observer timeout from target timeout and allow the next offline review to
correlate RPC errors with server lifetime. Thread wait reasons are descriptive
snapshots, not proof of a kernel wait dependency.

Batch 32's recorded `0x800706BA` overlaps the possible 260-second target
timeout window because its launcher did not record the exact resume/termination
times. This is strong temporal evidence for a launcher-induced RPC failure,
but not proof; see the [Batch 33 handoff](../../docs/handoffs/batch-33-xstream-com-timeout-causality.md).
The changes are offline-only and do not alter IOCTLs, the driver or capture
hook behavior. No XStream or hardware run was performed for Batch 33.

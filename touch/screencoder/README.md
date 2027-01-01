# ScreenCoder touch driver

Touch screen driver for the ScreenCoder UR7HCTS2-USB controller (`USB\VID_047A&PID_0004`)
found in a WR6k scope. It is independent of the acquisition driver.

## Why

The controller reports itself as an absolute HID mouse, so Windows 10 x64 moves the pointer
but offers no touch calibration. LeCroy's touch service expects the third-party UPDD driver
for this controller, which was not present on the x64 system.

## How it works

- `sctouch.sys` (KMDF) replaces `mouhid` on the controller's HID collection.
- A system thread reads the input reports from its own device stack.
- Through the Virtual HID Framework it provides a single-contact HID touch screen.
- Windows then treats the screen as touch and calibrates it
  (Control Panel, Tablet PC Settings, Calibrate).

While a finger is down the last position is repeated every 15 ms. A contact without any
report for 30 s is lifted.

## Build and install

Requirements: Visual Studio 2022 C++ tools, WDK 10.0.28000.0, test-signing mode, and a code
signing certificate `CN=LecS65 x64 Test` in `LocalMachine\My`. Tool paths and versions are
set at the top of `build.ps1`.

Run from an elevated PowerShell:

```powershell
.\build.ps1
```

```powershell
.\install.ps1
```

`.\install.ps1 -Uninstall` returns to the Windows mouse driver.

## Settings

DWORD values under the device's `Device Parameters` registry key, read when the device
starts:

| Value | Default | Meaning |
| --- | --- | --- |
| `SwapXY` | 0 | Exchange the axes |
| `InvertX` | 0 | Mirror horizontally |
| `InvertY` | 0 | Mirror vertically |
| `Trace` | 1 | Log contact down/up through `DbgPrintEx` |

## Status

Verified on 2026-12-31 on one WR6k (Windows 10 build 19045): installation, start of all
devices, detection as an integrated touch screen, and the owner's confirmation that touch
works.

Version 1.0.0.1 crashed the system at the first sleep (bug check `0x10D`, parameter 1 =
`0xD`, `\Driver\sctouch`). It declared itself the power policy owner, but HIDCLASS owns the
power policy of its collections. Version 1.0.0.2 leaves it there. Do not use 1.0.0.1.

With 1.0.0.2 a restart and one sleep of 29 s passed without a crash, and all devices came
back. Touch input after the sleep was not checked.

Not verified: disable/enable, uninstall, Driver Verifier, and the
accuracy after calibration.

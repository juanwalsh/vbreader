# vbreader

A minimal **kernel-mode memory reader/writer** for external game hacks (built around **Valorant + Vanguard**).

## Why

Vanguard blocks user-mode `ReadProcessMemory` / `WriteProcessMemory` against the game process. This driver runs in **kernel mode** and copies memory directly with `KeStackAttachProcess` + `RtlCopyMemory`, so an external cheat can read (and write) game memory without injecting into the process.

It also solves the **driver signature problem**: a self-signed `.sys` only loads with `testsigning ON`, but Vanguard requires it `OFF`. Signing through an open-source CA (e.g. [SignPath](https://signpath.io)) produces a driver that loads even with integrity checks on.

## IOCTLs

| IOCTL | Code | Direction | Payload |
|-------|------|-----------|---------|
| `IOCTL_READ_MEM`  | `0x800` | read  | `{ Pid, Address, Size }` in, `{ Pid, Address, Size, Data }` out |
| `IOCTL_WRITE_MEM` | `0x801` | write | `{ Pid, Address, Size, Data }` in |

Request struct (`VB_READ_REQUEST`, used by both):

```c
typedef struct _VB_READ_REQUEST {
    ULONG    Pid;
    uint64_t Address;
    ULONG    Size;
} VB_READ_REQUEST;
```

Max transfer per call: `0x200000` (2 MiB).

## Build

Requires **Visual Studio 2022 Build Tools** + **WDK 10**.

```cmd
:: driver (vbreader.sys)
build.cmd

:: user-mode test harness (test.exe)
build_test.cmd
```

## Test

```cmd
test.exe <pid>
```

Reads the target PEB → image base → verifies the `MZ` signature, then performs a **write** into its own scratch buffer and reads it back to confirm the write path works.

## Install

`vbreader.inf` installs the driver as a service (`VbReader`), exposing `\\.\VbReader`.

## Signing (open-source)

The driver is signed via an open-source signing service so it loads without `testsigning`. See the GitHub Actions workflow in `.github/workflows/build.yml`.
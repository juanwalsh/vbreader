# vbreader

A minimal **kernel-mode memory reader/writer** for external game hacks (built around **Valorant + Vanguard**).

## Why

Vanguard blocks user-mode `ReadProcessMemory` / `WriteProcessMemory` against the game process. This driver runs in **kernel mode** and copies memory directly with `KeStackAttachProcess` + `RtlCopyMemory`, so an external cheat can read (and write) game memory without injecting into the process.

It also targets the **driver signature problem**: a self-signed `.sys` only loads with `testsigning ON`, but Vanguard requires it `OFF`. Signing through an open-source CA (e.g. [SignPath](https://signpath.io)) produces an Authenticode-signed driver that can load without `testsigning` when Secure Boot is off. On Windows 10 1607+ / Windows 11 with Secure Boot **on**, Windows only loads kernel-mode drivers with a Microsoft-issued signature (attestation or WHQL via the Hardware Dev Center); an OV/EV certificate signature alone is not enough.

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

The GitHub Actions workflow in `.github/workflows/build.yml` builds `vbreader.sys` (embedded version metadata: product `vbreader`, version `1.0.0.0`) on every push/PR. Once SignPath signing is configured (repository secrets `SIGNPATH_API_TOKEN`, `SIGNPATH_ORG_ID`, `SIGNPATH_PROJECT_SLUG`, `SIGNPATH_POLICY_SLUG`), the unsigned artifact is submitted to SignPath on `v*` tags and manual `workflow_dispatch` runs, and the signed `.sys` is uploaded as `vbreader-signed`.

Signing status: workflow ready; pending SignPath Foundation approval and signing policy configuration.

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- Committers and reviewers: [juanwalsh](https://github.com/juanwalsh) (repository owner)
- Approvers: [juanwalsh](https://github.com/juanwalsh) (repository owner)
- Privacy policy: This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

## License

MIT. See [LICENSE](LICENSE).

## Third-party components

- **WinRing0** (GPL-3.0; original author hiyohiyo, maintained by GermanAizek): local, git-ignored reference checkout in `winring0/`. It is not required to build or run `vbreader` and is not part of the distributed driver. If you redistribute WinRing0 binaries, comply with GPL-3.0 (include source and license).
- **Windows Driver Kit** headers and import libraries (`ntoskrnl.lib`, `hal.lib`, `bufferoverflowk.lib`) are used at build time only and are not redistributed here.
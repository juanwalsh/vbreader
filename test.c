#include <windows.h>
#include <stdio.h>
#include <stdint.h>

#define IOCTL_READ_MEM CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_WRITE_MEM CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _VB_READ_REQUEST {
    ULONG    Pid;
    uint64_t Address;
    ULONG    Size;
} VB_READ_REQUEST;

typedef struct _PROCESS_BASIC_INFORMATION {
    LONG     ExitStatus;
    void*    PebBaseAddress;
    unsigned long long AffinityMask;
    void*    BaseAddress;
    unsigned long long UniqueProcessId;
    void*    InheritedFromUniqueProcessId;
} PROCESS_BASIC_INFORMATION;

typedef NTSTATUS(WINAPI *NtQIP_t)(HANDLE, ULONG, void*, ULONG, ULONG*);

static int driver_read(HANDLE hDev, DWORD pid, uint64_t addr, void* buf, ULONG size) {
    VB_READ_REQUEST req;
    req.Pid = pid;
    req.Address = addr;
    req.Size = size;
    DWORD returned = 0;
    unsigned char outbuf[4 + 8 + 4 + 4096];
    ULONG outLen = (ULONG)(sizeof(VB_READ_REQUEST) + size);
    if (outLen > (ULONG)sizeof(outbuf)) { printf("  size too big\n"); return 0; }
    BOOL ok = DeviceIoControl(hDev, IOCTL_READ_MEM, &req, (ULONG)sizeof(VB_READ_REQUEST),
                              outbuf, outLen, &returned, NULL);
    if (!ok) { printf("  DeviceIoControl err=%lu\n", GetLastError()); return 0; }
    if (returned < outLen) { printf("  short return %lu\n", returned); return 0; }
    CopyMemory(buf, outbuf + sizeof(VB_READ_REQUEST), size);
    return 1;
}

static int driver_write(HANDLE hDev, DWORD pid, uint64_t addr, const void* data, ULONG size) {
    static unsigned char inbuf[4 + 8 + 4 + 4096];
    VB_READ_REQUEST* req = (VB_READ_REQUEST*)inbuf;
    req->Pid = pid;
    req->Address = addr;
    req->Size = size;
    CopyMemory(inbuf + sizeof(VB_READ_REQUEST), data, size);
    ULONG inLen = (ULONG)(sizeof(VB_READ_REQUEST) + size);
    if (inLen > (ULONG)sizeof(inbuf)) { printf("  write size too big\n"); return 0; }
    DWORD returned = 0;
    BOOL ok = DeviceIoControl(hDev, IOCTL_WRITE_MEM, inbuf, inLen, NULL, 0, &returned, NULL);
    if (!ok) { printf("  write DeviceIoControl err=%lu\n", GetLastError()); return 0; }
    return 1;
}

int main(int argc, char** argv) {
    DWORD pid = (argc > 1) ? (DWORD)strtoul(argv[1], NULL, 0) : 19740;
    printf("target pid=%lu\n", pid);

    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    NtQIP_t NtQIP = (NtQIP_t)GetProcAddress(ntdll, "NtQueryInformationProcess");
    HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hProc) { printf("OpenProcess err=%lu\n", GetLastError()); return 1; }

    PROCESS_BASIC_INFORMATION pbi;
    ZeroMemory(&pbi, sizeof(pbi));
    ULONG retLen = 0;
    NTSTATUS st = NtQIP(hProc, 0, &pbi, sizeof(pbi), &retLen);
    printf("NtQueryInformationProcess status=0x%08lX PebBaseAddress=%p\n", st, pbi.PebBaseAddress);
    if (st != 0) { printf("NtQIP failed\n"); return 1; }

    HANDLE hDev = CreateFileW(L"\\\\.\\VbReader", GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                              OPEN_EXISTING, 0, NULL);
    if (hDev == INVALID_HANDLE_VALUE) {
        printf("open \\\\.\\VbReader failed err=%lu (driver loaded?)\n", GetLastError());
        return 1;
    }
    printf("driver opened OK\n");

    unsigned char peb[64];
    if (!driver_read(hDev, pid, (uint64_t)pbi.PebBaseAddress, peb, sizeof(peb))) {
        printf("read PEB failed\n"); return 1;
    }
    uint64_t imageBase = *(uint64_t*)(peb + 0x10);
    printf("ImageBaseAddress (PEB+0x10) = 0x%llX\n", imageBase);

    unsigned char mz[64];
    if (!driver_read(hDev, pid, imageBase, mz, sizeof(mz))) {
        printf("read image base failed\n"); return 1;
    }
    printf("at image base: %02X %02X %02X %02X  (expect 4D 5A = 'MZ')\n",
           mz[0], mz[1], mz[2], mz[3]);
    if (mz[0] == 'M' && mz[1] == 'Z') {
        printf("SUCCESS: driver reads kernel memory, MZ signature found\n");
    } else {
        printf("MZ not found at image base\n");
    }

    // WRITE test: write a known pattern into our own scratch buffer, then read it back.
    {
        static unsigned char scratch[64];
        unsigned char pattern[8] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02, 0x03, 0x04 };
        ZeroMemory(scratch, sizeof(scratch));
        DWORD selfPid = (DWORD)GetCurrentProcessId();
        if (!driver_write(hDev, selfPid, (uint64_t)scratch, pattern, sizeof(pattern))) {
            printf("write failed\n");
        } else {
            unsigned char verify[8];
            ZeroMemory(verify, sizeof(verify));
            if (driver_read(hDev, selfPid, (uint64_t)scratch, verify, sizeof(verify))) {
                if (memcmp(verify, pattern, sizeof(pattern)) == 0) {
                    printf("SUCCESS: driver write works (read-back matches)\n");
                } else {
                    printf("FAIL: write read-back mismatch\n");
                }
            } else {
                printf("write read-back failed\n");
            }
        }
    }

    CloseHandle(hDev);
    CloseHandle(hProc);
    return 0;
}
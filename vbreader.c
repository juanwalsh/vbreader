#include <ntifs.h>

#define DEVICE_NAME     L"\\Device\\VbReader"
#define SYMLINK_NAME    L"\\DosDevices\\VbReader"
#define IOCTL_READ_MEM  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_WRITE_MEM CTL_CODE(FILE_DEVICE_UNKNOWN, 0x801, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define POOL_TAG        'rbV'
#define MAX_READ        0x200000

typedef struct _VB_READ_REQUEST {
    ULONG    Pid;
    ULONG64  Address;
    ULONG    Size;
} VB_READ_REQUEST, *PVB_READ_REQUEST;

PDEVICE_OBJECT g_DeviceObject = NULL;

#define LOG(fmt, ...) DbgPrint("[VbReader] " fmt "\n", __VA_ARGS__)

_Use_decl_annotations_
VOID VbReaderUnload(PDRIVER_OBJECT DriverObject) {
    UNREFERENCED_PARAMETER(DriverObject);
    LOG("Unload called");
    if (g_DeviceObject) {
        UNICODE_STRING sym;
        RtlInitUnicodeString(&sym, SYMLINK_NAME);
        IoDeleteSymbolicLink(&sym);
        IoDeleteDevice(g_DeviceObject);
        g_DeviceObject = NULL;
        LOG("Unload complete");
    }
}

_Use_decl_annotations_
NTSTATUS VbReaderCreateClose(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    LOG("CreateClose called");
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

_Use_decl_annotations_
NTSTATUS VbReaderDeviceControl(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    UNREFERENCED_PARAMETER(DeviceObject);
    PIO_STACK_LOCATION stack = IoGetCurrentIrpStackLocation(Irp);
    ULONG controlCode = stack->Parameters.DeviceIoControl.IoControlCode;
    ULONG inLen  = stack->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outLen = stack->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS status = STATUS_SUCCESS;
    ULONG info = 0;

    LOG("DeviceControl: code=0x%08X inLen=%u outLen=%u", controlCode, inLen, outLen);

    if (controlCode == IOCTL_WRITE_MEM) {
        if (inLen < sizeof(VB_READ_REQUEST)) { status = STATUS_BUFFER_TOO_SMALL; goto done; }
        PVB_READ_REQUEST wreq = (PVB_READ_REQUEST)Irp->AssociatedIrp.SystemBuffer;
        ULONG wpid   = wreq->Pid;
        ULONG64 waddr = wreq->Address;
        ULONG wsize  = wreq->Size;
        LOG("Write: pid=%u addr=0x%llX size=%u", wpid, waddr, wsize);
        if (wsize == 0 || wsize > MAX_READ) { status = STATUS_INVALID_PARAMETER; goto done; }
        if (inLen < sizeof(VB_READ_REQUEST) + wsize) { status = STATUS_BUFFER_TOO_SMALL; goto done; }
        PCHAR wdata = (PCHAR)Irp->AssociatedIrp.SystemBuffer + sizeof(VB_READ_REQUEST);

        PEPROCESS wprocess = NULL;
        NTSTATUS wst = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)wpid, &wprocess);
        LOG("PsLookupProcessByProcessId(write): status=0x%llX", wst);
        if (!NT_SUCCESS(wst)) { status = wst; goto done; }

        KAPC_STATE wapc;
        KeStackAttachProcess(wprocess, &wapc);
        NTSTATUS wresult = STATUS_SUCCESS;
        __try {
            RtlCopyMemory((PVOID)(ULONG_PTR)waddr, wdata, wsize);
            LOG("Write RtlCopyMemory OK");
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            wresult = STATUS_ACCESS_VIOLATION;
            LOG("Write EXCEPTION: code=0x%llX", GetExceptionCode());
        }
        KeUnstackDetachProcess(&wapc);
        ObDereferenceObject(wprocess);

        status = wresult;
        if (NT_SUCCESS(status)) info = sizeof(VB_READ_REQUEST) + wsize;
        goto done;
    }

    if (controlCode != IOCTL_READ_MEM) { status = STATUS_INVALID_DEVICE_REQUEST; goto done; }
    if (inLen < sizeof(VB_READ_REQUEST)) { status = STATUS_BUFFER_TOO_SMALL; goto done; }

    PVB_READ_REQUEST req = (PVB_READ_REQUEST)Irp->AssociatedIrp.SystemBuffer;
    ULONG pid   = req->Pid;
    ULONG64 addr = req->Address;
    ULONG size  = req->Size;

    LOG("Request: pid=%u addr=0x%llX size=%u", pid, addr, size);

    if (size == 0 || size > MAX_READ) { status = STATUS_INVALID_PARAMETER; goto done; }

    PEPROCESS process = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &process);
    LOG("PsLookupProcessByProcessId: status=0x%llX", st);
    if (!NT_SUCCESS(st)) { status = st; goto done; }

    LOG("Process found: %p", process);

    PVOID buffer = ExAllocatePoolWithTag(NonPagedPool, size, POOL_TAG);
    if (!buffer) { ObDereferenceObject(process); status = STATUS_INSUFFICIENT_RESOURCES; goto done; }
    LOG("Buffer allocated: %p", buffer);

    KAPC_STATE apcState;
    KeStackAttachProcess(process, &apcState);
    LOG("KeStackAttachProcess done");

    __try {
        RtlCopyMemory(buffer, (PVOID)(ULONG_PTR)addr, size);
        LOG("RtlCopyMemory OK");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        RtlZeroMemory(buffer, size);
        LOG("RtlCopyMemory EXCEPTION: code=0x%llX", GetExceptionCode());
    }
    KeUnstackDetachProcess(&apcState);
    LOG("KeUnstackDetachProcess done");

    ObDereferenceObject(process);

    if (outLen >= sizeof(VB_READ_REQUEST) + size) {
        PCHAR out = (PCHAR)Irp->AssociatedIrp.SystemBuffer;
        RtlCopyMemory(out + sizeof(VB_READ_REQUEST), buffer, size);
        info = sizeof(VB_READ_REQUEST) + size;
        LOG("Output copied: info=%u", info);
    } else {
        status = STATUS_BUFFER_TOO_SMALL;
        LOG("Buffer too small: outLen=%u need=%u", outLen, (ULONG)(sizeof(VB_READ_REQUEST) + size));
    }

    ExFreePoolWithTag(buffer, POOL_TAG);
    LOG("Buffer freed");

done:
    Irp->IoStatus.Status = status;
    Irp->IoStatus.Information = info;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    LOG("DeviceControl done: status=0x%llX info=%u", status, info);
    return status;
}

_Use_decl_annotations_
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    NTSTATUS status;
    UNICODE_STRING devName, symName;
    PDEVICE_OBJECT dev = NULL;
    UNREFERENCED_PARAMETER(RegistryPath);

    LOG("=== DriverEntry START ===");
    LOG("DriverObject: %p", DriverObject);

    RtlInitUnicodeString(&devName, DEVICE_NAME);
    LOG("Creating device: %wZ", &devName);
    status = IoCreateDevice(DriverObject, 0, &devName, FILE_DEVICE_UNKNOWN, 0, FALSE, &dev);
    LOG("IoCreateDevice: status=0x%llX", status);
    if (!NT_SUCCESS(status)) return status;
    g_DeviceObject = dev;
    LOG("Device created: %p", dev);

    RtlInitUnicodeString(&symName, SYMLINK_NAME);
    LOG("Creating symlink: %wZ", &symName);
    status = IoCreateSymbolicLink(&symName, &devName);
    LOG("IoCreateSymbolicLink: status=0x%llX", status);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(dev);
        g_DeviceObject = NULL;
        return status;
    }
    LOG("Symlink created");

    DriverObject->DriverUnload = VbReaderUnload;
    DriverObject->MajorFunction[IRP_MJ_CREATE]         = VbReaderCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]          = VbReaderCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = VbReaderDeviceControl;
    LOG("Dispatch routines set");

    LOG("=== DriverEntry SUCCESS ===");
    return STATUS_SUCCESS;
}

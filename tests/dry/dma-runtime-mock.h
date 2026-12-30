#pragma once
/* Host-only device extension and kernel shims for the real DmaRuntime.c. */
#include "sg-stage-mock.h"
#include "../../driver/DmaCompletion.h"

#define LECS65_DMA_TABLE_BYTES 0x33000
#define LECS65_DMA_MAX_TRANSFER_BYTES 0x06000000
#ifndef STATUS_IO_DEVICE_ERROR
#define STATUS_IO_DEVICE_ERROR ((NTSTATUS)0xC0000185L)
#endif
#define NormalPagePriority 16
#define MdlMappingNoExecute 0x40000000
#define KeMemoryBarrier() MemoryBarrier()

typedef KEVENT KMUTEX;
typedef struct _KINTERRUPT* PKINTERRUPT;
typedef BOOLEAN (*PKSYNCHRONIZE_ROUTINE)(PVOID);

struct _LECS65_DMA_RUNTIME;
typedef struct _LECS65_TRANSFER {
    ULONG Token;
    ULONG DataBytes;
    PMDL SourceMdlChain;
    ULONG DescriptorTablePhysical;
} LECS65_TRANSFER, *PLECS65_TRANSFER;

typedef struct _LECS65_DEVICE_EXTENSION {
    PDEVICE_OBJECT PhysicalDeviceObject;
    KMUTEX TransferMutex;
    volatile PLECS65_TRANSFER CurrentTransfer;
    struct _LECS65_DMA_RUNTIME* DmaRuntime;
    LECS65_DMA_COMPLETION_TRACKER DmaCompletion;
    KSPIN_LOCK DmaCompletionLock;
    volatile LONG64 DmaActiveGeneration;
    volatile LONG DmaUnknownActive;
    volatile LONG DmaHardwareUnavailable;
    PKINTERRUPT InterruptObject;
    BOOLEAN InterruptConnected;
} LECS65_DEVICE_EXTENSION, *PLECS65_DEVICE_EXTENSION;

VOID LecTrace(PCSTR Format, ...);
LONG KeReleaseMutex(KMUTEX* Mutex, BOOLEAN Wait);
BOOLEAN KeSynchronizeExecution(PKINTERRUPT Interrupt, PKSYNCHRONIZE_ROUTINE Routine, PVOID Context);
PVOID MmGetSystemAddressForMdlSafe(PMDL Mdl, ULONG Priority);
VOID WRITE_REGISTER_ULONG(volatile ULONG* Register, ULONG Value);
ULONG READ_REGISTER_ULONG(volatile ULONG* Register);

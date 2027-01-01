#include "DmaPool.h"

static BOOLEAN
LecDmaPoolBlockUsable(_In_ PVOID Virtual, _In_ PHYSICAL_ADDRESS Logical)
{
    return (BOOLEAN)(
        (((ULONG_PTR)Virtual) & (PAGE_SIZE - 1U)) == 0 &&
        (Logical.QuadPart & (PAGE_SIZE - 1U)) == 0 &&
        Logical.QuadPart >= 0 &&
        (ULONGLONG)Logical.QuadPart <=
            (ULONGLONG)MAXULONG - (LECS65_DMA_POOL_BLOCK_BYTES - 1U));
}

NTSTATUS
LecDmaPoolCreate(
    _In_ PLECS65_DMA_ADAPTER_CONTEXT Context,
    _In_ ULONG RequestedBlocks,
    _Outptr_ PLECS65_DMA_POOL* Result)
{
    PLECS65_DMA_POOL pool;
    PDMA_ADAPTER adapter;

    if (Result == NULL) {
        return STATUS_INVALID_PARAMETER;
    }
    *Result = NULL;
    if (Context == NULL || Context->Adapter == NULL ||
        RequestedBlocks == 0 || RequestedBlocks > LECS65_DMA_POOL_MAX_BLOCKS) {
        return STATUS_INVALID_PARAMETER;
    }
    adapter = Context->Adapter;
    if (Context->NumberOfMapRegisters <
        LECS65_DMA_POOL_BLOCK_BYTES / PAGE_SIZE) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    pool = (PLECS65_DMA_POOL)ExAllocatePool2(
        POOL_FLAG_NON_PAGED, sizeof(*pool), LECS65_TAG);
    if (pool == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    RtlZeroMemory(pool, sizeof(*pool));
    pool->Context = Context;

    while (pool->BlockCount < RequestedBlocks) {
        PHYSICAL_ADDRESS logical;
        PVOID buffer;

        logical.QuadPart = 0;
        buffer = adapter->DmaOperations->AllocateCommonBuffer(
            adapter, LECS65_DMA_POOL_BLOCK_BYTES, &logical, TRUE);
        if (buffer == NULL) {
            break;
        }
        if (!LecDmaPoolBlockUsable(buffer, logical)) {
            adapter->DmaOperations->FreeCommonBuffer(
                adapter, LECS65_DMA_POOL_BLOCK_BYTES, logical, buffer, TRUE);
            break;
        }
        RtlZeroMemory(buffer, LECS65_DMA_POOL_BLOCK_BYTES);
        pool->Blocks[pool->BlockCount].Virtual = buffer;
        pool->Blocks[pool->BlockCount].Logical = logical;
        ++pool->BlockCount;
        pool->Bytes += LECS65_DMA_POOL_BLOCK_BYTES;
    }

    if (pool->BlockCount == 0) {
        ExFreePoolWithTag(pool, LECS65_TAG);
        return STATUS_INSUFFICIENT_RESOURCES;
    }
    *Result = pool;
    return STATUS_SUCCESS;
}

VOID
LecDmaPoolFree(_In_opt_ PLECS65_DMA_POOL Pool)
{
    PDMA_ADAPTER adapter;

    if (Pool == NULL) {
        return;
    }
    adapter = Pool->Context->Adapter;
    while (Pool->BlockCount != 0) {
        --Pool->BlockCount;
        adapter->DmaOperations->FreeCommonBuffer(
            adapter,
            LECS65_DMA_POOL_BLOCK_BYTES,
            Pool->Blocks[Pool->BlockCount].Logical,
            Pool->Blocks[Pool->BlockCount].Virtual,
            TRUE);
    }
    ExFreePoolWithTag(Pool, LECS65_TAG);
}

NTSTATUS
LecDmaPoolDescribe(
    _In_ const LECS65_DMA_POOL* Pool,
    _In_ ULONG Bytes,
    _Out_writes_to_(Capacity, *Count) LECS65_DMA_MAPPED_SEGMENT* Segments,
    _In_ ULONG Capacity,
    _Out_ PULONG Count)
{
    ULONG remaining = Bytes;
    ULONG i;

    if (Count == NULL) {
        return STATUS_INVALID_PARAMETER;
    }
    *Count = 0;
    if (Pool == NULL || Segments == NULL || Bytes == 0) {
        return STATUS_INVALID_PARAMETER;
    }
    if (Bytes > Pool->Bytes) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    for (i = 0; remaining != 0; ++i) {
        ULONG length = remaining < LECS65_DMA_POOL_BLOCK_BYTES ?
            remaining : LECS65_DMA_POOL_BLOCK_BYTES;

        if (i >= Capacity) {
            return STATUS_BUFFER_TOO_SMALL;
        }
        Segments[i].DeviceAddress =
            (uint64_t)Pool->Blocks[i].Logical.QuadPart;
        Segments[i].LengthBytes = length;
        remaining -= length;
    }
    *Count = i;
    return STATUS_SUCCESS;
}

NTSTATUS
LecDmaPoolCopy(
    _In_ const LECS65_DMA_POOL* Pool,
    _In_ ULONG Offset,
    _Inout_ PVOID Buffer,
    _In_ ULONG Length,
    _In_ BOOLEAN ToPool)
{
    PUCHAR linear = (PUCHAR)Buffer;

    if (Pool == NULL || Buffer == NULL ||
        Offset > Pool->Bytes || Length > Pool->Bytes - Offset) {
        return STATUS_INVALID_PARAMETER;
    }

    while (Length != 0) {
        ULONG inBlock = Offset % LECS65_DMA_POOL_BLOCK_BYTES;
        ULONG chunk = LECS65_DMA_POOL_BLOCK_BYTES - inBlock;
        PUCHAR block = (PUCHAR)Pool->Blocks[
            Offset / LECS65_DMA_POOL_BLOCK_BYTES].Virtual + inBlock;

        if (chunk > Length) {
            chunk = Length;
        }
        if (ToPool) {
            RtlCopyMemory(block, linear, chunk);
        }
        else {
            RtlCopyMemory(linear, block, chunk);
        }
        linear += chunk;
        Offset += chunk;
        Length -= chunk;
    }
    return STATUS_SUCCESS;
}

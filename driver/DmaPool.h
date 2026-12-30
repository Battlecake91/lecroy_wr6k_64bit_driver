#pragma once

#include "DmaAdapterStage.h"
#include "DmaLayout.h"

/*
 * Driver-owned DMA target memory.
 *
 * The board writes only into these adapter common buffers, never into caller
 * pages. That removes the map-register limit of packet mappings and keeps an
 * uncertain DMA away from process memory. Every block spans far fewer pages
 * than NumberOfMapRegisters, which Microsoft documents as the upper limit of
 * one common buffer.
 *
 * The module does no locking. The parent serializes all calls and frees the
 * pool only while the board is known to be idle. Under quarantine the pool is
 * never freed.
 */
#define LECS65_DMA_POOL_BLOCK_BYTES 0x10000U
#define LECS65_DMA_POOL_MAX_BLOCKS  256U

typedef struct _LECS65_DMA_POOL_BLOCK {
    PVOID Virtual;
    PHYSICAL_ADDRESS Logical;
} LECS65_DMA_POOL_BLOCK;

typedef struct _LECS65_DMA_POOL {
    PLECS65_DMA_ADAPTER_CONTEXT Context;
    ULONG BlockCount;
    ULONG Bytes;
    LECS65_DMA_POOL_BLOCK Blocks[LECS65_DMA_POOL_MAX_BLOCKS];
} LECS65_DMA_POOL, *PLECS65_DMA_POOL;

/*
 * PASSIVE_LEVEL, during START. Succeeds with fewer blocks than requested when
 * memory below 4 GiB is scarce; the caller must check Bytes per transfer.
 */
NTSTATUS LecDmaPoolCreate(
    _In_ PLECS65_DMA_ADAPTER_CONTEXT Context,
    _In_ ULONG RequestedBlocks,
    _Outptr_ PLECS65_DMA_POOL* Result);

/* PASSIVE_LEVEL, before the adapter context is released. */
VOID LecDmaPoolFree(_In_opt_ PLECS65_DMA_POOL Pool);

/* Describes the first Bytes bytes as device-logical segments. */
NTSTATUS LecDmaPoolDescribe(
    _In_ const LECS65_DMA_POOL* Pool,
    _In_ ULONG Bytes,
    _Out_writes_to_(Capacity, *Count) LECS65_DMA_MAPPED_SEGMENT* Segments,
    _In_ ULONG Capacity,
    _Out_ PULONG Count);

/* Copies between a linear buffer and the pool bytes [Offset, Offset+Length). */
NTSTATUS LecDmaPoolCopy(
    _In_ const LECS65_DMA_POOL* Pool,
    _In_ ULONG Offset,
    _Inout_ PVOID Buffer,
    _In_ ULONG Length,
    _In_ BOOLEAN ToPool);

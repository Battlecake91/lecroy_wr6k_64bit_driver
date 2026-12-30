/* Runs the real DmaPool.c and DmaLayout.c under fake WDM DDIs. */
#include <stdio.h>
#include "../../driver/DmaPool.h"

#define BLOCK LECS65_DMA_POOL_BLOCK_BYTES
#define TABLE_BYTES 0x33000U
#define FAILING_REQUEST 3334144U /* XStream request that failed with 8 GiB */

static unsigned passed, failed;
static long poolOutstanding, blocksOutstanding, badFree, badLength;
static int failPool;
static unsigned allowBlocks;
static uint64_t nextLogical;
static uint64_t logicalStep;
static DMA_ADAPTER adapter;
static DMA_OPERATIONS ops;
static LECS65_DMA_ADAPTER_CONTEXT context;

static struct { void* Virtual; uint64_t Logical; } issued[512];
static unsigned issuedCount;

void* FakeExAllocatePool2(ULONG flags, size_t size, ULONG tag)
{
    (void)flags; (void)tag;
    if (failPool) return NULL;
    ++poolOutstanding;
    return malloc(size);
}

VOID FakeExFreePoolWithTag(void* p, ULONG tag)
{
    (void)tag;
    if (p != NULL) { --poolOutstanding; free(p); }
}

PDMA_ADAPTER FakeIoGetDmaAdapter(PDEVICE_OBJECT d, PDEVICE_DESCRIPTION x, PULONG n)
{
    (void)d; (void)x; (void)n;
    return NULL;
}

static PVOID allocateCommon(PDMA_ADAPTER a, ULONG length, LARGE_INTEGER* logical, BOOLEAN cache)
{
    void* p;
    if (a != &adapter || length != BLOCK || !cache) ++badLength;
    if (allowBlocks == 0) return NULL;
    --allowBlocks;
    p = _aligned_malloc(length, PAGE_SIZE);
    if (p == NULL) return NULL;
    memset(p, 0xA5, length);
    logical->QuadPart = (LONGLONG)nextLogical;
    issued[issuedCount].Virtual = p;
    issued[issuedCount].Logical = nextLogical;
    ++issuedCount;
    nextLogical += logicalStep;
    ++blocksOutstanding;
    return p;
}

static VOID freeCommon(PDMA_ADAPTER a, ULONG length, LARGE_INTEGER logical, PVOID p, BOOLEAN cache)
{
    unsigned i;
    if (a != &adapter || length != BLOCK || !cache) ++badLength;
    for (i = 0; i < issuedCount; ++i) {
        if (issued[i].Virtual == p && issued[i].Logical == (uint64_t)logical.QuadPart) {
            issued[i].Virtual = NULL;
            --blocksOutstanding;
            _aligned_free(p);
            return;
        }
    }
    ++badFree;
}

static void reset(unsigned blocks, uint64_t base, uint64_t step)
{
    allowBlocks = blocks;
    nextLogical = base;
    logicalStep = step;
    issuedCount = 0;
    failPool = 0;
    context.Adapter = &adapter;
    context.NumberOfMapRegisters = 512; /* measured on the 8 GiB scope */
}

static void check(const char* label, int ok)
{
    printf("[%s] %s\n", ok ? "PASS" : "FAIL", label);
    if (ok) ++passed; else ++failed;
}

/* Follows the encoded table like the board does and writes a pattern. */
static uint32_t boardWrite(const LECS65_DMA_LAYOUT_ENTRY* table, uint32_t tableBase, uint32_t stopAfterDwords)
{
    uint32_t slot = 0, written = 0;
    for (;;) {
        uint32_t count = table[slot].CountDwords, address = table[slot].DeviceAddress, i;
        unsigned b;
        if (count == 0 && address == 0) return written;
        if (count == 0) { slot = (address - tableBase) / 8U; continue; }
        for (b = 0; b < issuedCount; ++b)
            if (issued[b].Virtual && address >= issued[b].Logical && address < issued[b].Logical + BLOCK) break;
        if (b == issuedCount) return 0xFFFFFFFFU;
        for (i = 0; i < count; ++i) {
            if (written == stopAfterDwords) return written;
            ((uint32_t*)((char*)issued[b].Virtual + (address - issued[b].Logical)))[i] = 0xC0DE0000U ^ written;
            ++written;
        }
        ++slot;
    }
}

int main(void)
{
    PLECS65_DMA_POOL pool = NULL;
    static LECS65_DMA_MAPPED_SEGMENT segments[LECS65_DMA_POOL_MAX_BLOCKS];
    LECS65_DMA_LAYOUT_ENTRY* table = _aligned_malloc(TABLE_BYTES, PAGE_SIZE);
    uint32_t* user = malloc(FAILING_REQUEST);
    ULONG count = 0;
    uint32_t used = 0, i, bad;
    const uint32_t tableBase = 0x00800000U;

    ops.AllocateCommonBuffer = allocateCommon;
    ops.FreeCommonBuffer = freeCommon;
    adapter.DmaOperations = &ops;
    if (table == NULL || user == NULL) return 2;

    reset(1000, 0x10000000U, 0x30000U);
    check("full pool", LecDmaPoolCreate(&context, 256, &pool) == STATUS_SUCCESS &&
        pool->BlockCount == 256 && pool->Bytes == 0x1000000U && blocksOutstanding == 256);
    check("fresh blocks are cleared", ((UCHAR*)pool->Blocks[255].Virtual)[BLOCK - 1] == 0);

    check("failing XStream request is described",
        LecDmaPoolDescribe(pool, FAILING_REQUEST, segments, 256, &count) == STATUS_SUCCESS &&
        count == 51 && segments[50].LengthBytes == FAILING_REQUEST - 50U * BLOCK);
    memset(table, 0, TABLE_BYTES);
    check("one descriptor per page plus two chain links and terminator",
        LecDmaEncodeMappedSegments(table, TABLE_BYTES, tableBase, segments, count,
            FAILING_REQUEST, &used) == LecDmaLayoutOk && used == 814U + 1U + 1U);

    for (i = 0; i < FAILING_REQUEST / 4U; ++i) user[i] = 0x11110000U ^ i;
    check("copy to pool", LecDmaPoolCopy(pool, 0, user, FAILING_REQUEST, TRUE) == STATUS_SUCCESS);
    check("board writes the complete extent",
        boardWrite(table, tableBase, 0xFFFFFFFFU) == FAILING_REQUEST / 4U);
    check("copy back in two unaligned pieces",
        LecDmaPoolCopy(pool, 0, user, BLOCK + 12U, FALSE) == STATUS_SUCCESS &&
        LecDmaPoolCopy(pool, BLOCK + 12U, (char*)user + BLOCK + 12U,
            FAILING_REQUEST - BLOCK - 12U, FALSE) == STATUS_SUCCESS);
    for (bad = 0, i = 0; i < FAILING_REQUEST / 4U; ++i) bad += user[i] != (0xC0DE0000U ^ i);
    check("caller sees every board word in order", bad == 0);

    for (i = 0; i < FAILING_REQUEST / 4U; ++i) user[i] = 0x22220000U ^ i;
    (void)LecDmaPoolCopy(pool, 0, user, FAILING_REQUEST, TRUE);
    (void)boardWrite(table, tableBase, 1000);
    (void)LecDmaPoolCopy(pool, 0, user, FAILING_REQUEST, FALSE);
    for (bad = 0, i = 0; i < FAILING_REQUEST / 4U; ++i)
        bad += user[i] != (i < 1000 ? 0xC0DE0000U ^ i : 0x22220000U ^ i);
    check("short board write keeps caller data, no stale pool data", bad == 0);

    check("largest MAM request fits below 16 MiB",
        LecDmaPoolDescribe(pool, 0x00FFFC00U, segments, 256, &count) == STATUS_SUCCESS && count == 256);
    check("oversized request rejected",
        LecDmaPoolDescribe(pool, pool->Bytes + 4U, segments, 256, &count) == STATUS_INSUFFICIENT_RESOURCES && count == 0);
    check("segment array limit respected",
        LecDmaPoolDescribe(pool, 3U * BLOCK, segments, 2, &count) == STATUS_BUFFER_TOO_SMALL && count == 0);
    check("copy outside the pool rejected",
        LecDmaPoolCopy(pool, pool->Bytes - 4U, user, 8, FALSE) == STATUS_INVALID_PARAMETER &&
        LecDmaPoolCopy(pool, 0xFFFFFFFCU, user, 8, FALSE) == STATUS_INVALID_PARAMETER);
    LecDmaPoolFree(pool);
    check("everything freed", blocksOutstanding == 0 && poolOutstanding == 0 && badFree == 0);

    reset(32, 0x10000000U, BLOCK);
    check("partial pool keeps what was granted",
        LecDmaPoolCreate(&context, 256, &pool) == STATUS_SUCCESS && pool->BlockCount == 32 &&
        LecDmaPoolDescribe(pool, FAILING_REQUEST, segments, 256, &count) == STATUS_INSUFFICIENT_RESOURCES);
    LecDmaPoolFree(pool);

    reset(0, 0, 0);
    check("no memory at all", LecDmaPoolCreate(&context, 256, &pool) == STATUS_INSUFFICIENT_RESOURCES && pool == NULL);
    reset(10, 0x10000000U, BLOCK);
    failPool = 1;
    check("bookkeeping allocation failure", LecDmaPoolCreate(&context, 4, &pool) == STATUS_INSUFFICIENT_RESOURCES && issuedCount == 0);

    reset(10, 0xFFFE0000U, BLOCK);
    check("block above 4 GiB is returned and not used",
        LecDmaPoolCreate(&context, 4, &pool) == STATUS_SUCCESS && pool->BlockCount == 2 &&
        issuedCount == 3 && blocksOutstanding == 2);
    LecDmaPoolFree(pool);
    reset(10, 0x10000800U, BLOCK);
    check("misaligned block refused", LecDmaPoolCreate(&context, 4, &pool) == STATUS_INSUFFICIENT_RESOURCES);
    reset(10, 0x10000000U, BLOCK);
    context.NumberOfMapRegisters = 15;
    check("block larger than the adapter limit refused",
        LecDmaPoolCreate(&context, 4, &pool) == STATUS_INSUFFICIENT_RESOURCES && issuedCount == 0);
    context.NumberOfMapRegisters = 512;
    check("invalid block count refused",
        LecDmaPoolCreate(&context, 0, &pool) == STATUS_INVALID_PARAMETER &&
        LecDmaPoolCreate(&context, 257, &pool) == STATUS_INVALID_PARAMETER);
    LecDmaPoolFree(NULL);
    check("no leak, no wrong DDI argument",
        blocksOutstanding == 0 && poolOutstanding == 0 && badFree == 0 && badLength == 0);

    _aligned_free(table);
    free(user);
    printf("DMA pool: %u passed, %u failed\n", passed, failed);
    return failed ? 1 : 0;
}

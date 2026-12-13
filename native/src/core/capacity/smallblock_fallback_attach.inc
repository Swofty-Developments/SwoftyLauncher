// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Ne_MemorySmallblockAllocatorLockfree_Alloc (0x14396dfd0) backs every NeMemoryHeapInternalSmallblocks sub-heap
// through GLOBAL_SMALL_ALLOCS (0x14614c700, 1024 MiB virtual capacity). When both the size-class free list [rdi] and
// the root pool's 1 MiB chunk stack [rcx + 0x2b8] are empty, 0x14396e2e9 calls Ne_SmallblockLockfree_CommitMoreBlocks
// (0x14396ec90) for another 0x100000 bytes and unconditionally loops back to 0x14396e280 when [rdi] is still empty.
// Once a 40+ car GT3 grid commits all 1024 MiB ([rcx + 0xd8] + 0x100000 > [rcx + 0xd0]), CommitMoreBlocks refuses with
// non-fatal heap error 0xe and the allocator spins forever until Ne_Watchdog_KillTimeout terminates the process, even
// though Ne_MemoryHeap_AllocLocked (0x143964620), Free (0x143966473), Realloc (0x1516a832a) and GetAllocSize
// (0x143967d24) all fall back to the caller heap's own main block whenever the smallblock allocator returns null.
//
// When a commit of 0x100000 bytes would exceed [rcx + 0xd0] and neither [rcx + 0x2b8] nor [rdi] gained a free entry,
// the hook leaves at 0x14396e7c5 with r14 = 0 (null) so the caller heap allocates from its main block.
//
// SWOFTY_CAP_SMALLBLOCK_FALLBACK=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace smallblock_fallback_attach {

constexpr const char *NAME = "smallblock fallback";
constexpr uint64_t COMMIT_STEP = 0x100000;
constexpr uint64_t PTR_MASK = 0x8000ffffffffffffull;
constexpr uintptr_t CAPACITY_OFF = 0xd0;
constexpr uintptr_t COMMITTED_OFF = 0xd8;
constexpr uintptr_t FREE_CHUNKS_OFF = 0x2b8;

constexpr uint8_t RETRY_LOOP[] = {0x48, 0x89, 0xc1, 0x48, 0x8b, 0x80, 0xd0, 0x03, 0x00, 0x00};
constexpr uint8_t COMMIT_READ[] = {0x48, 0x8b, 0x91, 0xd8, 0x00, 0x00, 0x00};
constexpr uint8_t COMMIT_CALL[] = {0x41, 0xb8, 0x00, 0x00, 0x10, 0x00, 0xe8, 0x95, 0x09, 0x00, 0x00};
constexpr uint8_t ALLOC_EXIT[] = {0x4c, 0x89, 0xf0, 0x48, 0x83, 0xc4, 0x48, 0x5b, 0x5d, 0x5f, 0x5e};
constexpr uintptr_t RETRY_LOOP_RVA = 0x396e280;
constexpr uintptr_t COMMIT_READ_RVA = 0x396e2e9;
constexpr uintptr_t COMMIT_CALL_RVA = 0x396e2f0;
constexpr uintptr_t ALLOC_EXIT_RVA = 0x396e7c5;

std::atomic<bool> said_fallback{};

void commit_read(safetyhook::Context &c)
{
    const uint64_t committed = *reinterpret_cast<const uint64_t *>(c.rcx + COMMITTED_OFF);
    const uint64_t capacity = *reinterpret_cast<const uint64_t *>(c.rcx + CAPACITY_OFF);
    if (committed + COMMIT_STEP <= capacity)
        return;
    const uint64_t free_chunks = *reinterpret_cast<const uint64_t *>(c.rcx + FREE_CHUNKS_OFF);
    const uint64_t free_pages = *reinterpret_cast<const uint64_t *>(c.rdi);
    if ((free_chunks & PTR_MASK) != 0 || (free_pages & PTR_MASK) != 0) {
        c.rax = c.rsi;
        c.rip = image_base() + RETRY_LOOP_RVA;
        return;
    }
    c.r14 = 0;
    c.rip = image_base() + ALLOC_EXIT_RVA;
    if (!said_fallback.exchange(true))
        swofty::log("[cap] %s: pool 0x%llx reached its %llu MiB capacity (%llu MiB committed); returning null so caller "
                    "heaps fall back to their main blocks (logged once)",
                    NAME, (unsigned long long)c.rcx, (unsigned long long)(capacity >> 20),
                    (unsigned long long)(committed >> 20));
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_SMALLBLOCK_FALLBACK"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {RETRY_LOOP_RVA, RETRY_LOOP}, {COMMIT_CALL_RVA, COMMIT_CALL}, {ALLOC_EXIT_RVA, ALLOC_EXIT}};
    const exact_attach::ExactHook hooks[] = {{{COMMIT_READ_RVA, COMMIT_READ}, commit_read}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam smallblock lockfree capacity fallback"))
        return;
    swofty::log("[cap] %s attached: a full lockfree smallblock pool returns null to fall back to the caller's main heap",
                NAME);
}

} // namespace smallblock_fallback_attach

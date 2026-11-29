// Allocation space for Java objects and their native payloads: size-class pages, dedicated
// large blocks and an allocation-start bitmap per page, so a collector can tell whether a
// word points at the start of an allocation and whether that allocation is an object.
#ifndef KUDROID_KUART_OBJECTSPACE_H
#define KUDROID_KUART_OBJECTSPACE_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace kudroid {
namespace kuart {

class ObjectSpace {
public:
    // kObject starts with a DexObject header; kRaw is a payload owned by an object.
    // Each page holds one kind only.
    enum class Kind : uint8_t { kObject = 0, kRaw = 1 };

    ObjectSpace() = default;
    ~ObjectSpace();

    ObjectSpace(const ObjectSpace&) = delete;
    ObjectSpace& operator=(const ObjectSpace&) = delete;

    // Zero-filled, 8-aligned memory, or nullptr when out of memory.
    void* Allocate(size_t bytes, Kind kind = Kind::kObject);

    // Usable size and kind of the live allocation starting exactly at `address`.
    bool Lookup(const void* address, size_t* size = nullptr, Kind* kind = nullptr) const;
    bool IsAllocationStart(const void* address) const { return Lookup(address); }
    bool IsObjectStart(const void* address) const;

    // Start of the live allocation that contains `address` (its first byte up to, not
    // including, the end of its usable size), or nullptr. Interior pointers resolve.
    void* FindContaining(const void* address, size_t* size = nullptr, Kind* kind = nullptr) const;

    // Visits every live allocation; `visit` must not call back into this space.
    void ForEach(const std::function<void(void* start, size_t size, Kind kind)>& visit) const;

    // Returns a live allocation to its size class (zeroed) or frees its large block.
    // Addresses that are not live allocation starts are ignored.
    void Free(void* start);

    // Collection support. Every allocation has a mark bit, cleared by ClearMarks and Sweep.
    enum class MarkResult : uint8_t { kNotAllocation, kAlreadyMarked, kNewlyMarked };
    // Marks the live allocation starting exactly at `address`.
    MarkResult MarkStart(const void* address, size_t* size = nullptr, Kind* kind = nullptr);
    bool IsMarked(const void* address) const;
    void ClearMarks();
    // While set, new allocations are born marked, so a cycle in progress keeps them.
    void SetAllocateMarked(bool on);
    // ClearMarks and SetAllocateMarked(true) in one step; EndCycle turns the latter off.
    void BeginCycle();
    void EndCycle();

    // Appends to `out` the start of the live allocation containing each word that points
    // into one (interior pointers included); for conservative scans of native memory.
    void FindAllContaining(const uintptr_t* words, size_t count, std::vector<void*>* out) const;

    // Visits every live allocation with its mark bit; `visit` must not call back in.
    void ForEachWithMark(
        const std::function<void(void* start, size_t size, Kind kind, bool marked)>& visit) const;

    struct SweepStats {
        size_t freed_count = 0;
        size_t freed_bytes = 0;
        size_t empty_pages = 0;  // pages left without live cells, pooled for any size class
    };
    // Frees every live allocation that is not marked, then clears all marks. With
    // `poison`, freed cells are filled with kPoisonByte instead of zero (they are zeroed
    // again when reused), so a use after free reads an obvious pattern.
    SweepStats Sweep(bool poison = false);
    static constexpr uint8_t kPoisonByte = 0xDB;
    // First word of a poisoned object: its class pointer.
    static constexpr uintptr_t kPoisonWord = static_cast<uintptr_t>(0xDBDBDBDBDBDBDBDBull);

    // Poisons every live unmarked allocation in place and keeps it allocated, so it is
    // never reused and any later use reads the poison (verification of the root set).
    // Raw payloads keep a terminating zero byte. Returns how many were not poisoned yet.
    size_t PoisonUnmarked();

    // Collection requests. Allocation spends a budget (bytes, or allocations when
    // `stress_allocations` is set); once it is spent while the space holds at least
    // `floor_bytes` (ignored under stress), a collection is requested for the next
    // safepoint. A zero budget and no stress turn requests off (the default).
    void SetCollectionPolicy(size_t budget_bytes, size_t floor_bytes, uint32_t stress_allocations);
    bool CollectionRequested() const { return requested_.load(std::memory_order_relaxed); }
    // Starts a new budget and clears the request, after a collection.
    void ResetCollectionBudget();
    // Clears the request and asks again after `amount` more bytes (or allocations).
    void DeferCollectionRequest(size_t amount);

    size_t BytesInUse() const;
    size_t LiveCount() const;
    size_t PageCount() const;

    // Bytes reserved by every space of this process (pages and large blocks), readable
    // from any thread.
    static size_t ProcessBytes();

    // Pages are aligned to their size, so the page holding an address is found directly.
    static constexpr size_t kPageSize = 256 * 1024;
    // Pages are carved from chunks to keep the number of mappings small.
    static constexpr size_t kChunkPages = 16;
    static constexpr size_t kMaxSmall = 32 * 1024;
    // 8-byte steps up to 256 bytes, then four classes per power of two up to kMaxSmall.
    static constexpr size_t kClassCount = 60;

    // Size class of a request of at most kMaxSmall bytes.
    static size_t ClassIndex(size_t bytes) {
        return bytes <= 256 ? (bytes == 0 ? 0 : (bytes - 1) / 8) : MediumClassIndex(bytes);
    }
    static size_t ClassSize(size_t index);

private:
    struct Page {
        uint8_t* memory = nullptr;
        uint32_t cell_size = 0;
        uint32_t cell_count = 0;
        uint32_t cursor = 0;           // no free cell below this index
        uint16_t class_index = 0;
        Kind kind = Kind::kObject;
        bool queued = false;           // current, waiting in available_, or in free_pages_
        bool poisoned = false;         // freed cells hold kPoisonByte; zero on allocation
        std::vector<uint64_t> starts;  // one bit per cell: allocated
        std::vector<uint64_t> marks;   // one bit per cell: marked in this cycle
    };

    struct LargeBlock {
        size_t size = 0;
        Kind kind = Kind::kObject;
        bool marked = false;
    };

    struct Chunk {
        void* memory = nullptr;
        size_t size = 0;
    };

    static constexpr size_t kKinds = 2;

    static size_t MediumClassIndex(size_t bytes);
    Page* PageFor(const void* address) const;
    static bool LiveCell(const Page* page, const void* address, uint32_t* cell);
    static uint32_t FindFreeCell(const Page* page);
    void* TakeCellLocked(Page* page, uint32_t cell);
    void SpendBudgetLocked(size_t bytes);
    Page* NewPageLocked(size_t index, Kind kind);
    void* AllocateSlowLocked(size_t index, Kind kind);
    void* AllocateLarge(size_t bytes, Kind kind);

    mutable std::mutex mutex_;
    std::unordered_map<uintptr_t, Page*> pages_;  // by page base address
    // Page each class allocates from, and other pages with free cells, per kind.
    std::array<std::array<Page*, kClassCount>, kKinds> current_{};
    std::array<std::array<std::vector<Page*>, kClassCount>, kKinds> available_{};
    std::map<uintptr_t, LargeBlock> large_;  // by start address, ordered for interior lookups
    std::vector<Page*> free_pages_;          // empty pages, re-classed on reuse
    bool allocate_marked_ = false;
    int64_t budget_ = INT64_MAX;             // left before the next request
    size_t budget_bytes_ = 0;
    size_t floor_bytes_ = 0;
    uint32_t stress_ = 0;
    std::atomic<bool> requested_{false};
    std::vector<Chunk> chunks_;
    uint8_t* chunk_next_ = nullptr;
    size_t chunk_pages_left_ = 0;
    size_t reserved_bytes_ = 0;
    size_t bytes_in_use_ = 0;
    size_t live_count_ = 0;
};

}  // namespace kuart
}  // namespace kudroid

#endif  // KUDROID_KUART_OBJECTSPACE_H

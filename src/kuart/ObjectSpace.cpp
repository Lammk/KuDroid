#include "kudroid/kuart/ObjectSpace.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>

#if defined(_WIN32)
#include <malloc.h>
#else
#include <sys/mman.h>
#endif
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#endif

namespace kudroid {
namespace kuart {

namespace {
std::atomic<size_t> g_process_bytes{0};

// Mapped bytes after the last page of a chunk, so a short read past the last cell stays
// inside mapped memory.
constexpr size_t kChunkSlack = 16 * 1024;

uint32_t CountTrailingZeros(uint64_t value) {
#if defined(_MSC_VER) && !defined(__clang__)
    unsigned long index = 0;
    _BitScanForward64(&index, value);
    return static_cast<uint32_t>(index);
#else
    return static_cast<uint32_t>(__builtin_ctzll(value));
#endif
}

// Zero-filled memory aligned to kPageSize; untouched pages stay non-resident.
void* MapChunk(size_t size) {
    constexpr size_t align = ObjectSpace::kPageSize;
#if defined(_WIN32)
    void* memory = _aligned_malloc(size, align);
    if (memory != nullptr) std::memset(memory, 0, size);
    return memory;
#else
    void* mapping = mmap(nullptr, size + align, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (mapping == MAP_FAILED) return nullptr;
    const auto begin = reinterpret_cast<uintptr_t>(mapping);
    const uintptr_t aligned = (begin + align - 1) & ~static_cast<uintptr_t>(align - 1);
    const uintptr_t tail = aligned + size;
    const uintptr_t end = begin + size + align;
    if (aligned > begin) munmap(mapping, aligned - begin);
    if (end > tail) munmap(reinterpret_cast<void*>(tail), end - tail);
    return reinterpret_cast<void*>(aligned);
#endif
}

void UnmapChunk(void* memory, size_t size) {
#if defined(_WIN32)
    (void)size;
    _aligned_free(memory);
#else
    munmap(memory, size);
#endif
}
}  // namespace

ObjectSpace::~ObjectSpace() {
    for (auto& entry : pages_) delete entry.second;
    for (const Chunk& chunk : chunks_) UnmapChunk(chunk.memory, chunk.size);
    for (auto& entry : large_) std::free(reinterpret_cast<void*>(entry.first));
    g_process_bytes.fetch_sub(reserved_bytes_, std::memory_order_relaxed);
}

size_t ObjectSpace::ProcessBytes() { return g_process_bytes.load(std::memory_order_relaxed); }

size_t ObjectSpace::MediumClassIndex(size_t bytes) {
    size_t base = 256;
    size_t index = 32;
    while (bytes > base * 2) {
        base *= 2;
        index += 4;
    }
    const size_t step = base / 4;
    return index + (bytes - base + step - 1) / step - 1;
}

size_t ObjectSpace::ClassSize(size_t index) {
    if (index < 32) return (index + 1) * 8;
    const size_t base = static_cast<size_t>(256) << ((index - 32) / 4);
    return base + ((index - 32) % 4 + 1) * (base / 4);
}

ObjectSpace::Page* ObjectSpace::PageFor(const void* address) const {
    const auto base = reinterpret_cast<uintptr_t>(address) & ~static_cast<uintptr_t>(kPageSize - 1);
    auto it = pages_.find(base);
    return it != pages_.end() ? it->second : nullptr;
}

bool ObjectSpace::LiveCell(const Page* page, const void* address, uint32_t* cell) {
    const size_t offset = reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(page->memory);
    if (offset % page->cell_size != 0) return false;
    const size_t index = offset / page->cell_size;
    if (index >= page->cell_count || ((page->starts[index / 64] >> (index % 64)) & 1) == 0) return false;
    *cell = static_cast<uint32_t>(index);
    return true;
}

// First unallocated cell at or after the page cursor, or cell_count when the page is full.
uint32_t ObjectSpace::FindFreeCell(const Page* page) {
    uint32_t cell = page->cursor;
    while (cell < page->cell_count) {
        const uint32_t word = cell / 64;
        const uint64_t free_bits = ~page->starts[word] & (~uint64_t{0} << (cell % 64));
        if (free_bits != 0) {
            const uint32_t found = word * 64 + CountTrailingZeros(free_bits);
            return found < page->cell_count ? found : page->cell_count;
        }
        cell = (word + 1) * 64;
    }
    return page->cell_count;
}

ObjectSpace::Page* ObjectSpace::NewPageLocked(size_t index, Kind kind) {
    if (chunk_pages_left_ == 0) {
        const size_t size = kPageSize * kChunkPages + kChunkSlack;
        void* memory = MapChunk(size);
        if (memory == nullptr) return nullptr;
        chunks_.push_back(Chunk{memory, size});
        chunk_next_ = static_cast<uint8_t*>(memory);
        chunk_pages_left_ = kChunkPages;
    }
    auto page = std::make_unique<Page>();
    page->memory = chunk_next_;
    page->cell_size = static_cast<uint32_t>(ClassSize(index));
    page->cell_count = static_cast<uint32_t>(kPageSize / page->cell_size);
    page->class_index = static_cast<uint16_t>(index);
    page->kind = kind;
    page->starts.assign((page->cell_count + 63) / 64, 0);
    page->marks.assign(page->starts.size(), 0);
    pages_[reinterpret_cast<uintptr_t>(page->memory)] = page.get();
    chunk_next_ += kPageSize;
    --chunk_pages_left_;
    reserved_bytes_ += kPageSize;
    g_process_bytes.fetch_add(kPageSize, std::memory_order_relaxed);
    return page.release();
}

// Claims `cell` of `page`: sets its start bit, zeroes poisoned memory, and marks it when
// a collection cycle is in progress.
void* ObjectSpace::TakeCellLocked(Page* page, uint32_t cell) {
    const uint64_t bit = uint64_t{1} << (cell % 64);
    page->starts[cell / 64] |= bit;
    if (allocate_marked_) page->marks[cell / 64] |= bit;
    page->cursor = cell + 1;
    bytes_in_use_ += page->cell_size;
    ++live_count_;
    uint8_t* memory = page->memory + static_cast<size_t>(cell) * page->cell_size;
    if (page->poisoned) std::memset(memory, 0, page->cell_size);
    SpendBudgetLocked(page->cell_size);
    return memory;
}

// Counts an allocation against the collection budget and raises a request when it is spent.
void ObjectSpace::SpendBudgetLocked(size_t bytes) {
    budget_ -= stress_ != 0 ? 1 : static_cast<int64_t>(bytes);
    if (budget_ > 0 || requested_.load(std::memory_order_relaxed)) return;
    if (stress_ != 0 || bytes_in_use_ >= floor_bytes_) {
        requested_.store(true, std::memory_order_relaxed);
    } else {
        budget_ = budget_bytes_ != 0 ? static_cast<int64_t>(budget_bytes_) : INT64_MAX;
    }
}

void ObjectSpace::SetCollectionPolicy(size_t budget_bytes, size_t floor_bytes, uint32_t stress_allocations) {
    std::lock_guard<std::mutex> lock(mutex_);
    budget_bytes_ = budget_bytes;
    floor_bytes_ = floor_bytes;
    stress_ = stress_allocations;
    requested_.store(false, std::memory_order_relaxed);
    if (stress_ != 0) {
        budget_ = stress_;
    } else {
        budget_ = budget_bytes_ != 0 ? static_cast<int64_t>(budget_bytes_) : INT64_MAX;
    }
}

void ObjectSpace::ResetCollectionBudget() {
    std::lock_guard<std::mutex> lock(mutex_);
    requested_.store(false, std::memory_order_relaxed);
    if (stress_ != 0) {
        budget_ = stress_;
    } else if (budget_bytes_ != 0) {
        budget_ = static_cast<int64_t>(budget_bytes_);
    }
}

void ObjectSpace::DeferCollectionRequest(size_t amount) {
    std::lock_guard<std::mutex> lock(mutex_);
    requested_.store(false, std::memory_order_relaxed);
    budget_ = amount != 0 ? static_cast<int64_t>(amount) : 1;
}

void* ObjectSpace::AllocateSlowLocked(size_t index, Kind kind) {
    const auto k = static_cast<size_t>(kind);
    Page* page = current_[k][index];
    for (;;) {
        if (page != nullptr) {
            const uint32_t cell = FindFreeCell(page);
            if (cell < page->cell_count) return TakeCellLocked(page, cell);
            page->cursor = page->cell_count;
            page->queued = false;
        }
        auto& queue = available_[k][index];
        if (!queue.empty()) {
            page = queue.back();
            queue.pop_back();
        } else if (!free_pages_.empty()) {
            // An empty page swept earlier takes this class and kind.
            page = free_pages_.back();
            free_pages_.pop_back();
            page->cell_size = static_cast<uint32_t>(ClassSize(index));
            page->cell_count = static_cast<uint32_t>(kPageSize / page->cell_size);
            page->class_index = static_cast<uint16_t>(index);
            page->kind = kind;
            page->cursor = 0;
            page->starts.assign((page->cell_count + 63) / 64, 0);
            page->marks.assign(page->starts.size(), 0);
        } else {
            page = NewPageLocked(index, kind);
        }
        current_[k][index] = page;
        if (page == nullptr) return nullptr;
        page->queued = true;
    }
}

void* ObjectSpace::AllocateLarge(size_t bytes, Kind kind) {
    if (bytes == 0 || bytes > SIZE_MAX / 2) return nullptr;
    const size_t size = (bytes + 7) & ~static_cast<size_t>(7);
    void* p = std::calloc(1, size);
    if (p == nullptr) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    large_[reinterpret_cast<uintptr_t>(p)] = LargeBlock{size, kind, allocate_marked_};
    reserved_bytes_ += size;
    bytes_in_use_ += size;
    ++live_count_;
    g_process_bytes.fetch_add(size, std::memory_order_relaxed);
    SpendBudgetLocked(size);
    return p;
}

void* ObjectSpace::Allocate(size_t bytes, Kind kind) {
    if (bytes == 0 || bytes > kMaxSmall) return AllocateLarge(bytes, kind);
    const size_t index = ClassIndex(bytes);
    std::lock_guard<std::mutex> lock(mutex_);
    // Fast path: the cell at the cursor of the current page is free.
    if (Page* page = current_[static_cast<size_t>(kind)][index]) {
        const uint32_t cell = page->cursor;
        if (cell < page->cell_count &&
            (page->starts[cell / 64] & (uint64_t{1} << (cell % 64))) == 0) {
            return TakeCellLocked(page, cell);
        }
    }
    return AllocateSlowLocked(index, kind);
}

bool ObjectSpace::Lookup(const void* address, size_t* size, Kind* kind) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (const Page* page = PageFor(address)) {
        uint32_t cell = 0;
        if (!LiveCell(page, address, &cell)) return false;
        if (size != nullptr) *size = page->cell_size;
        if (kind != nullptr) *kind = page->kind;
        return true;
    }
    auto large = large_.find(reinterpret_cast<uintptr_t>(address));
    if (large == large_.end()) return false;
    if (size != nullptr) *size = large->second.size;
    if (kind != nullptr) *kind = large->second.kind;
    return true;
}

void* ObjectSpace::FindContaining(const void* address, size_t* size, Kind* kind) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto key = reinterpret_cast<uintptr_t>(address);
    if (const Page* page = PageFor(address)) {
        const size_t offset = key - reinterpret_cast<uintptr_t>(page->memory);
        const size_t cell = offset / page->cell_size;
        if (cell >= page->cell_count || ((page->starts[cell / 64] >> (cell % 64)) & 1) == 0) return nullptr;
        if (size != nullptr) *size = page->cell_size;
        if (kind != nullptr) *kind = page->kind;
        return page->memory + cell * page->cell_size;
    }
    auto it = large_.upper_bound(key);
    if (it == large_.begin()) return nullptr;
    --it;
    if (key - it->first >= it->second.size) return nullptr;
    if (size != nullptr) *size = it->second.size;
    if (kind != nullptr) *kind = it->second.kind;
    return reinterpret_cast<void*>(it->first);
}

bool ObjectSpace::IsObjectStart(const void* address) const {
    Kind kind = Kind::kRaw;
    return Lookup(address, nullptr, &kind) && kind == Kind::kObject;
}

void ObjectSpace::ForEach(const std::function<void(void* start, size_t size, Kind kind)>& visit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& entry : pages_) {
        const Page* page = entry.second;
        for (size_t word = 0; word < page->starts.size(); ++word) {
            uint64_t bits = page->starts[word];
            while (bits != 0) {
                const auto cell = static_cast<uint32_t>(word * 64 + CountTrailingZeros(bits));
                bits &= bits - 1;
                visit(page->memory + static_cast<size_t>(cell) * page->cell_size, page->cell_size, page->kind);
            }
        }
    }
    for (const auto& entry : large_) {
        visit(reinterpret_cast<void*>(entry.first), entry.second.size, entry.second.kind);
    }
}

void ObjectSpace::Free(void* start) {
    if (start == nullptr) return;
    void* large_block = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (Page* page = PageFor(start)) {
            uint32_t cell = 0;
            if (!LiveCell(page, start, &cell)) return;
            page->starts[cell / 64] &= ~(uint64_t{1} << (cell % 64));
            page->marks[cell / 64] &= ~(uint64_t{1} << (cell % 64));
            std::memset(start, 0, page->cell_size);
            if (cell < page->cursor) page->cursor = cell;
            if (!page->queued) {
                available_[static_cast<size_t>(page->kind)][page->class_index].push_back(page);
                page->queued = true;
            }
            bytes_in_use_ -= page->cell_size;
            --live_count_;
            return;
        }
        auto large = large_.find(reinterpret_cast<uintptr_t>(start));
        if (large == large_.end()) return;
        const size_t size = large->second.size;
        bytes_in_use_ -= size;
        reserved_bytes_ -= size;
        --live_count_;
        g_process_bytes.fetch_sub(size, std::memory_order_relaxed);
        large_.erase(large);
        large_block = start;
    }
    std::free(large_block);
}

ObjectSpace::MarkResult ObjectSpace::MarkStart(const void* address, size_t* size, Kind* kind) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (Page* page = PageFor(address)) {
        uint32_t cell = 0;
        if (!LiveCell(page, address, &cell)) return MarkResult::kNotAllocation;
        if (size != nullptr) *size = page->cell_size;
        if (kind != nullptr) *kind = page->kind;
        uint64_t& word = page->marks[cell / 64];
        const uint64_t bit = uint64_t{1} << (cell % 64);
        if ((word & bit) != 0) return MarkResult::kAlreadyMarked;
        word |= bit;
        return MarkResult::kNewlyMarked;
    }
    auto large = large_.find(reinterpret_cast<uintptr_t>(address));
    if (large == large_.end()) return MarkResult::kNotAllocation;
    if (size != nullptr) *size = large->second.size;
    if (kind != nullptr) *kind = large->second.kind;
    if (large->second.marked) return MarkResult::kAlreadyMarked;
    large->second.marked = true;
    return MarkResult::kNewlyMarked;
}

bool ObjectSpace::IsMarked(const void* address) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (const Page* page = PageFor(address)) {
        uint32_t cell = 0;
        return LiveCell(page, address, &cell) && ((page->marks[cell / 64] >> (cell % 64)) & 1) != 0;
    }
    auto large = large_.find(reinterpret_cast<uintptr_t>(address));
    return large != large_.end() && large->second.marked;
}

void ObjectSpace::ClearMarks() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& entry : pages_) std::fill(entry.second->marks.begin(), entry.second->marks.end(), 0);
    for (auto& entry : large_) entry.second.marked = false;
}

void ObjectSpace::SetAllocateMarked(bool on) {
    std::lock_guard<std::mutex> lock(mutex_);
    allocate_marked_ = on;
}

void ObjectSpace::BeginCycle() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& entry : pages_) std::fill(entry.second->marks.begin(), entry.second->marks.end(), 0);
    for (auto& entry : large_) entry.second.marked = false;
    allocate_marked_ = true;
}

void ObjectSpace::EndCycle() {
    std::lock_guard<std::mutex> lock(mutex_);
    allocate_marked_ = false;
}

void ObjectSpace::FindAllContaining(const uintptr_t* words, size_t count, std::vector<void*>* out) const {
    if (words == nullptr || out == nullptr) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const uintptr_t large_begin = large_.empty() ? UINTPTR_MAX : large_.begin()->first;
    for (size_t i = 0; i < count; ++i) {
        const uintptr_t key = words[i];
        if (key == 0) continue;
        if (const Page* page = PageFor(reinterpret_cast<const void*>(key))) {
            const size_t cell = (key - reinterpret_cast<uintptr_t>(page->memory)) / page->cell_size;
            if (cell < page->cell_count && ((page->starts[cell / 64] >> (cell % 64)) & 1) != 0) {
                out->push_back(page->memory + cell * page->cell_size);
            }
            continue;
        }
        if (key < large_begin) continue;
        auto it = large_.upper_bound(key);
        if (it == large_.begin()) continue;
        --it;
        if (key - it->first < it->second.size) out->push_back(reinterpret_cast<void*>(it->first));
    }
}

void ObjectSpace::ForEachWithMark(
    const std::function<void(void* start, size_t size, Kind kind, bool marked)>& visit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& entry : pages_) {
        const Page* page = entry.second;
        for (size_t word = 0; word < page->starts.size(); ++word) {
            uint64_t bits = page->starts[word];
            while (bits != 0) {
                const uint32_t bit = CountTrailingZeros(bits);
                bits &= bits - 1;
                const auto cell = static_cast<uint32_t>(word * 64 + bit);
                visit(page->memory + static_cast<size_t>(cell) * page->cell_size, page->cell_size, page->kind,
                      ((page->marks[word] >> bit) & 1) != 0);
            }
        }
    }
    for (const auto& entry : large_) {
        visit(reinterpret_cast<void*>(entry.first), entry.second.size, entry.second.kind, entry.second.marked);
    }
}

size_t ObjectSpace::PoisonUnmarked() {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t poisoned = 0;
    const auto poison_cell = [&](uint8_t* start, size_t size, Kind kind) {
        // Raw payloads are C strings, so their last byte stays zero.
        uint8_t pattern[sizeof(uintptr_t)];
        std::memset(pattern, kPoisonByte, sizeof(pattern));
        if (kind == Kind::kRaw && size <= sizeof(pattern)) pattern[size - 1] = 0;
        if (std::memcmp(start, pattern, sizeof(pattern)) == 0) return;
        std::memset(start, kPoisonByte, size);
        if (kind == Kind::kRaw) start[size - 1] = 0;
        ++poisoned;
    };
    for (auto& entry : pages_) {
        Page* page = entry.second;
        for (size_t word = 0; word < page->starts.size(); ++word) {
            uint64_t dead = page->starts[word] & ~page->marks[word];
            while (dead != 0) {
                const auto cell = static_cast<uint32_t>(word * 64 + CountTrailingZeros(dead));
                dead &= dead - 1;
                poison_cell(page->memory + static_cast<size_t>(cell) * page->cell_size, page->cell_size, page->kind);
            }
        }
    }
    for (auto& entry : large_) {
        if (!entry.second.marked) {
            poison_cell(reinterpret_cast<uint8_t*>(entry.first), entry.second.size, entry.second.kind);
        }
    }
    return poisoned;
}

ObjectSpace::SweepStats ObjectSpace::Sweep(bool poison) {
    SweepStats stats;
    std::vector<void*> released_blocks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // Grow the queues before reclaiming cells, so allocation failure leaves the heap intact.
        std::array<std::array<size_t, kClassCount>, kKinds> class_pages{};
        for (const auto& entry : pages_) {
            const Page* page = entry.second;
            ++class_pages[static_cast<size_t>(page->kind)][page->class_index];
        }
        for (size_t kind = 0; kind < kKinds; ++kind) {
            for (size_t index = 0; index < kClassCount; ++index) {
                available_[kind][index].reserve(class_pages[kind][index]);
            }
        }
        free_pages_.reserve(pages_.size());
        released_blocks.reserve(large_.size());

        for (auto& entry : pages_) {
            Page* page = entry.second;
            bool any_freed = false;
            for (size_t word = 0; word < page->starts.size(); ++word) {
                uint64_t dead = page->starts[word] & ~page->marks[word];
                page->marks[word] = 0;
                if (dead == 0) continue;
                page->starts[word] &= ~dead;
                any_freed = true;
                while (dead != 0) {
                    const auto cell = static_cast<uint32_t>(word * 64 + CountTrailingZeros(dead));
                    dead &= dead - 1;
                    std::memset(page->memory + static_cast<size_t>(cell) * page->cell_size,
                                poison ? kPoisonByte : 0, page->cell_size);
                    if (cell < page->cursor) page->cursor = cell;
                    bytes_in_use_ -= page->cell_size;
                    --live_count_;
                    ++stats.freed_count;
                    stats.freed_bytes += page->cell_size;
                }
            }
            if (any_freed && poison) page->poisoned = true;
        }
        // Rebuild the queues: each class keeps its current page, other pages with room wait
        // in their class queue, and pages left empty go to the shared pool.
        for (auto& per_kind : available_) {
            for (auto& queue : per_kind) queue.clear();
        }
        free_pages_.clear();
        for (auto& entry : pages_) {
            Page* page = entry.second;
            const auto k = static_cast<size_t>(page->kind);
            const bool current = current_[k][page->class_index] == page;
            bool empty = true;
            for (uint64_t word : page->starts) empty = empty && word == 0;
            if (current) {
                page->queued = true;
            } else if (empty) {
                free_pages_.push_back(page);
                page->queued = true;
                ++stats.empty_pages;
            } else if (FindFreeCell(page) < page->cell_count) {
                available_[k][page->class_index].push_back(page);
                page->queued = true;
            } else {
                page->queued = false;
            }
        }
        for (auto it = large_.begin(); it != large_.end();) {
            if (it->second.marked) {
                it->second.marked = false;
                ++it;
                continue;
            }
            const size_t size = it->second.size;
            if (poison) std::memset(reinterpret_cast<void*>(it->first), kPoisonByte, size);
            bytes_in_use_ -= size;
            reserved_bytes_ -= size;
            --live_count_;
            ++stats.freed_count;
            stats.freed_bytes += size;
            g_process_bytes.fetch_sub(size, std::memory_order_relaxed);
            released_blocks.push_back(reinterpret_cast<void*>(it->first));
            it = large_.erase(it);
        }
    }
    for (void* block : released_blocks) std::free(block);
    return stats;
}

size_t ObjectSpace::BytesInUse() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return bytes_in_use_;
}

size_t ObjectSpace::LiveCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return live_count_;
}

size_t ObjectSpace::PageCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pages_.size();
}

}  // namespace kuart
}  // namespace kudroid

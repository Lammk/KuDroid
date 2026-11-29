#pragma once

#include <cerrno>
#include <cstddef>
#include <sys/mman.h>

namespace kudroid {
struct MappingRecovery {
    void* address;
    std::size_t releasedBytes = 0;
    bool retried = false;
};

// Retry resource exhaustion once after releasing unused allocator caches.
template <class Map, class Relief, class Eligible>
MappingRecovery mapWithCacheRelief(Map map, Relief relief, Eligible eligible) {
    MappingRecovery result{map()};
    if (result.address != MAP_FAILED || errno != ENOMEM) return result;
    const int failure = errno;
    const bool allowed = eligible();
    errno = failure;
    if (!allowed) return result;
    result.releasedBytes = relief();
    errno = failure;
    result.retried = true;
    result.address = map();
    return result;
}

template <class Map, class Relief>
MappingRecovery mapWithCacheRelief(Map map, Relief relief, bool eligible) {
    return mapWithCacheRelief(map, relief, [eligible] { return eligible; });
}
}

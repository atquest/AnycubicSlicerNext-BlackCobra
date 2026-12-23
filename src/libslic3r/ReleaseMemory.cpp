#include "ReleaseMemory.hpp"

#include <oneapi/tbb/scalable_allocator.h>

#if defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(_WIN32)
#include <malloc.h>
#elif defined(__linux__)
#include <cstdlib> // defines __GLIBC__
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#endif

namespace Slic3r {

void release_freed_memory()
{
    // Points and polygons live in the allocator of TBB, see PointsAllocator.
    scalable_allocation_command(TBBMALLOC_CLEAN_ALL_BUFFERS, nullptr);
#if defined(__APPLE__)
    malloc_zone_pressure_relief(nullptr, 0);
#elif defined(_WIN32)
    _heapmin();
#elif defined(__GLIBC__)
    malloc_trim(0);
#endif
}

} // namespace Slic3r
